#include "llmapi/openai/chat_completions.hh"
#include "curl.hh"

#include <simdjson.h>

#include <format>
#include <coroutine>

namespace llmapi::openai {

namespace {

role from_string(std::string_view s) noexcept {
    if (s == "user") return role::user;
    if (s == "assistant") return role::assistant;
    if (s == "tool") return role::tool;
    if (s == "system") return role::system;
    if (s == "developer") return role::developer;
    return role::unknown;
}

struct suspend_maybe {
    constexpr bool await_ready() const noexcept { return is_ready; }
    void await_suspend(std::coroutine_handle<>) const noexcept {}
    constexpr void await_resume() const noexcept {}
    bool is_ready = false;
};

template<typename CharT>
constexpr bool is_char_type =
    std::is_same_v<CharT, char>
    || std::is_same_v<CharT, wchar_t>
    || std::is_same_v<CharT, char8_t>
    || std::is_same_v<CharT, char16_t>
    || std::is_same_v<CharT, char32_t>;

template<typename T>
    requires std::is_trivially_copyable_v<T>
          && std::is_trivially_copy_assignable_v<T>
          && std::is_trivially_destructible_v<T>
class buffer_fill
{
public:
    buffer_fill() = delete;
    buffer_fill(const buffer_fill&) = delete;
    buffer_fill& operator=(const buffer_fill&) = delete;

    buffer_fill(buffer_fill&& other) noexcept
        : handle(std::exchange(other.handle, {}))
    {}

    buffer_fill& operator=(buffer_fill&& other) noexcept {
        buffer_fill(std::move(other)).swap(*this);
        return *this;
    }

    ~buffer_fill() { if (handle) handle.destroy(); }

    void swap(buffer_fill& other) noexcept {
        std::swap(handle, other.handle);
    }

    friend void swap(buffer_fill& lhs, buffer_fill& rhs) noexcept {
        lhs.swap(rhs);
    }

    class promise_type
    {
    public:
        constexpr std::suspend_always initial_suspend() noexcept { return {}; }
        constexpr std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() noexcept {}
        void unhandled_exception() noexcept(false) { throw; }

        buffer_fill get_return_object() noexcept {
            return buffer_fill(std::coroutine_handle<promise_type>::from_promise(*this));
        }

        suspend_maybe yield_value(std::span<const T> data) noexcept {
            const auto bsz = buffer.size();
            const auto dsz = data.size();
            if (dsz == 0) {
                return { true };
            }
            if (bsz >= dsz) {
                std::memcpy(buffer.data(), data.data(), dsz * sizeof(T));
                buffer = buffer.subspan(dsz);
                count += dsz;
                return { true };
            }
            // try partial write
            if (bsz > 0) {
                std::memcpy(buffer.data(), data.data(), bsz * sizeof(T));
                buffer = {};
                count += bsz;
                backlog = data.subspan(bsz);
            } else {
                backlog = data;
            }
            return { false };
        }

        suspend_maybe yield_value(const T& value) noexcept {
            return yield_value(std::span<const T>(std::addressof(value), 1));
        }

        template<typename S>
            requires is_char_type<T>
                  && std::is_convertible_v<S, std::basic_string_view<T>>
        suspend_maybe yield_value(S&& s) noexcept {
            std::basic_string_view<T> str = std::forward<S>(s);
            return yield_value(std::span<const T>(str));
        }

    private:
        friend buffer_fill;
        std::span<T> buffer;
        std::span<const T> backlog;
        std::size_t count = 0;
    };

    bool done() const noexcept { return !handle || handle.done(); }

    std::size_t write(std::span<T> buffer) {
        if (done() || buffer.empty()) {
            return 0;
        }
        promise_type& promise = handle.promise();
        if (!promise.backlog.empty()) {
            const auto bsz = buffer.size();
            const auto dsz = promise.backlog.size();
            if (bsz >= dsz) {
                std::memcpy(buffer.data(), promise.backlog.data(), dsz * sizeof(T));
                buffer = buffer.subspan(dsz);
                promise.count += dsz;
                promise.backlog = {};
            } else {
                std::memcpy(buffer.data(), promise.backlog.data(), bsz * sizeof(T));
                promise.backlog = promise.backlog.subspan(bsz);
                return bsz;
            }
        }
        promise.buffer = buffer;
        handle.resume();
        return std::exchange(promise.count, 0);
    }

    std::size_t operator()(std::span<T> buffer) { return write(buffer); }

private:
    explicit buffer_fill(std::coroutine_handle<promise_type> h) noexcept : handle(h) {}

    std::coroutine_handle<promise_type> handle;
};

buffer_fill<char> write_payload(const config& cfg, std::span<const prompt> history) {
    co_yield R"({"model":")";
    co_yield cfg.model;
    co_yield R"(","messages":[)";
    const prompt* begin = history.data();
    const prompt* end = begin + history.size();
    while (begin != end) {
        const auto& [role, content, reasoning_content] = *begin++;
        co_yield R"({"role":")";
        co_yield to_string(role);
        co_yield R"(","content":")";
        co_yield content;
        co_yield "\"";
        if (!reasoning_content.empty()) {
            co_yield R"(,"reasoning_content":")";
            co_yield reasoning_content;
            co_yield "\"";
        }
        co_yield begin != end ? "}," : "}";
    }
    co_yield "]}";
}

}

std::string_view to_string(role r) noexcept {
    switch (r) {
        case role::system: return "system";
        case role::developer: return "developer";
        case role::user: return "user";
        case role::assistant: return "assistant";
        case role::tool: return "tool";
        default: return "unknown";
    }
}

std::string_view completions::send_new_prompt(prompt prompt) {
    history.push_back(std::move(prompt));
    net::http_request req(cfg.base_url);
    req.set_method(net::http_method::post);
    req.set_bearer(cfg.api_key);
    req.append_header("Content-Type: application/json");
    auto wp = write_payload(cfg, history);
    req.set_payload_callback(wp);
    auto [code, data] = req.perform();
    if (code != net::http_status::ok) {
        throw std::runtime_error(
            std::format("Request failed with code {}", std::to_underlying(code))
        );
    }
    const auto cap = net::curl_thread_local_buffer_size();
    simdjson::ondemand::parser parser;
    simdjson::ondemand::document doc = parser.iterate(data, cap).value();
    simdjson::ondemand::object msg = doc
        .find_field("choices")
        .get_array()
        .at(0)
        .get_object()
        .find_field("message")
        .get_object()
        .value();

    openai::prompt response;
    response.role = from_string(msg["role"].get_string().value());
    response.content = msg["content"].get_string().value();
    auto reasoning_field = msg["reasoning_content"].get_string();
    if (reasoning_field.error() == simdjson::error_code::SUCCESS) {
        response.reasoning_content = reasoning_field.value_unsafe();
    }
    history.reserve(history.size() + 2);
    history.push_back(std::move(response));
    return history.back().content;
}

} // namespace llmapi::openai
