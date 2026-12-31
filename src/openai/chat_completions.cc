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

class write_payload_task
{
public:
    struct promise_type {
        write_payload_task get_return_object() {
            return write_payload_task(std::coroutine_handle<promise_type>::from_promise(*this));
        }

        constexpr std::suspend_always initial_suspend() { return {}; }
        constexpr std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() noexcept {}
        void unhandled_exception() { std::terminate(); }

        struct try_write_awaiter {
            constexpr bool await_ready() const noexcept { return success; }
            void await_suspend(std::coroutine_handle<>) const noexcept {}
            constexpr void await_resume() const noexcept {}
            bool success;
        };

        try_write_awaiter yield_value(std::string_view data) noexcept {
            const auto bsz = buffer.size();
            const auto dsz = data.size();
            if (bsz >= dsz) {
                std::memcpy(buffer.data(), data.data(), dsz);
                buffer = buffer.subspan(dsz);
                write_count += dsz;
                return { true };
            }
            // try partial write
            if (bsz > 0) {
                std::memcpy(buffer.data(), data.data(), bsz);
                buffer = {};
                write_count += bsz;
                backlog = data.substr(bsz);
            } else {
                backlog = data;
            }
            return { false };
        }

        std::span<char> buffer;
        std::string_view backlog;
        std::size_t write_count = 0;
    };

    write_payload_task() = delete;
    write_payload_task(const write_payload_task&) = delete;
    write_payload_task& operator=(const write_payload_task&) = delete;

    ~write_payload_task() {
        if (handle) handle.destroy();
    }

    std::size_t operator()(std::span<char> buffer) {
        if (handle.done() || buffer.empty()) {
            return 0;
        }
        promise_type& promise = handle.promise();
        if (!promise.backlog.empty()) {
            const auto bsz = buffer.size();
            const auto dsz = promise.backlog.size();
            if (bsz >= dsz) {
                std::memcpy(buffer.data(), promise.backlog.data(), dsz);
                buffer = buffer.subspan(dsz);
                promise.write_count += dsz;
                promise.backlog = {};
            } else {
                std::memcpy(buffer.data(), promise.backlog.data(), bsz);
                promise.backlog = promise.backlog.substr(bsz);
                return bsz;
            }
        }
        promise.buffer = buffer;
        handle.resume();
        return std::exchange(promise.write_count, 0);
    }

    std::size_t write(std::span<char> data) { return (*this)(data); }

private:
    friend promise_type;
    explicit write_payload_task(std::coroutine_handle<promise_type> h) noexcept : handle(h) {}

    std::coroutine_handle<promise_type> handle;
};

write_payload_task write_payload(const config& cfg, std::span<const prompt> history) {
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
    // simdjson::builder::string_builder builder;
    // builder.start_object();
    // builder.append_key_value<"model">(cfg.model);
    // builder.append_comma();
    // builder.escape_and_append_with_quotes<"messages">();
    // builder.append_colon();
    // builder.start_array();
    // for (const auto& [role, content, reasoning_content] : history) {
    //     builder.start_object();
    //     builder.append_key_value<"role">(to_string(role));
    //     builder.append_comma();
    //     builder.append_key_value<"content">(content);
    //     if (!reasoning_content.empty()) {
    //         builder.append_comma();
    //         builder.append_key_value<"reasoning_content">(reasoning_content);
    //     }
    //     builder.end_object();
    //     builder.append_comma();
    // }
    // builder.start_object();
    // builder.append_key_value<"role">(to_string(history.back().role));
    // builder.append_comma();
    // builder.append_key_value<"content">(history.back().content);
    // builder.end_object();
    // builder.end_array();
    // builder.end_object();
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
