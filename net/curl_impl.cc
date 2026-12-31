#include "curl_internal.hh"

#include <cstddef>
#include <cstring>
#include <array>
#include <numeric>
#include <memory>

namespace llmapi::net {

namespace {

thread_local std::array<char, CURL_ERROR_SIZE> curl_error_buffer = {};
thread_local std::array<char, CURL_MAX_WRITE_SIZE> curl_write_buffer = {};
thread_local std::size_t curl_write_size = 0;

::curl_slist* to_curl_slist(void* headers) noexcept {
    return static_cast<::curl_slist*>(headers);
}

#define LLMAPI_CURL_TRY(...) do { \
    curl_error_buffer[0] = '\0'; \
    ::CURLcode curl_try_result_code = (__VA_ARGS__); \
    if (curl_try_result_code != CURLE_OK) { \
        throw std::system_error(std::to_underlying(curl_try_result_code), \
                                llmapi::net::curl_category(), \
                                curl_error_buffer.data()); \
    } \
} while(false)

void set_curl_method(::CURL* ctx, http_method method) {
    static thread_local http_method last_method = method;
    if (last_method == method) return;
    ::curl_easy_reset(ctx);
    switch (method) {
    case http_method::get:
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_HTTPGET, 1L));
        break;
    case http_method::post:
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_POST, 1L));
        break;
    case http_method::del:
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_CUSTOMREQUEST, "DELETE"));
        break;
    default:
        throw std::runtime_error("Unsupported HTTP method");
    }
    last_method = method;
}

std::size_t write_callback(char* ptr, std::size_t, std::size_t nmemb, void*) noexcept {
    std::span<char> buffer = curl_write_buffer;
    const auto remain = buffer.size() - curl_write_size;
    auto to_copy = std::min(remain, nmemb);
    std::memcpy(buffer.data() + curl_write_size, ptr, to_copy);
    curl_write_size += to_copy;
    buffer = buffer.subspan(0, curl_write_size);
    return to_copy;
}

auto add_headers(::CURL* ctx, std::span<http_header> headers)
    -> std::unique_ptr<::curl_slist, void(*)(::curl_slist*)>
{
    std::unique_ptr<::curl_slist, void(*)(::curl_slist*)> rt(nullptr, &::curl_slist_free_all);
    for (const auto& [value, type] : headers) {
        switch (type) {
        case http_header_type::custom: {
            ::curl_slist* new_slist = ::curl_slist_append(rt.get(), value.c_str());
            if (!new_slist) {
                throw std::runtime_error("Failed to append header");
            }
            std::ignore = rt.release();
            rt.reset(new_slist);
        } break;
        case http_header_type::accept_encoding:
            LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_ACCEPT_ENCODING, value.c_str()));
            break;
        case http_header_type::user_agent:
            LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_USERAGENT, value.c_str()));
            break;
        case http_header_type::referer:
            LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_REFERER, value.c_str()));
            break;
        case http_header_type::referer_auto:
            LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_AUTOREFERER, value.c_str()));
            break;
        case http_header_type::cookie:
            LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_COOKIE, value.c_str()));
            break;
        case http_header_type::transfer_encoding:
            LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_TRANSFER_ENCODING, value.c_str()));
            break;
        case http_header_type::range:
            LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_RANGE, value.c_str()));
            break;
        default:
            throw std::runtime_error("Unsupported HTTP header type");
            break;
        }
    }
    LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_HTTPHEADER, rt.get()));
    // This need to outlive the request so we return it to the caller.
    return rt;
}

}

namespace details { 

::CURL* curl_context::handle() {
    static thread_local curl_context instance;
    return instance.curl_handle;
}

curl_context::curl_context() {
    LLMAPI_CURL_TRY(::curl_global_init(CURL_GLOBAL_ALL));
    curl_handle = ::curl_easy_init();
    if (!curl_handle) {
        throw std::runtime_error("Failed to initialize CURL handle");
    }
    
}

curl_context::~curl_context() {
    if (curl_handle) {
        ::curl_easy_cleanup(curl_handle);
    }
}

} // namespace llmapi::net::details

http_result http_request::perform() {
    ::CURL* ctx = details::curl_context::handle();
    set_curl_method(ctx, method);
    LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_ERRORBUFFER, curl_error_buffer.data()));
    LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_URL, url.c_str()));
    auto _ = add_headers(ctx, headers);
    LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_WRITEFUNCTION, write_callback));
    if (payload_callback != nullptr && method == http_method::post) {
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_READFUNCTION, payload_callback));
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_READDATA, payload_callback_userdata));
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_POSTFIELDS, nullptr));
    }
    if (!bearer.empty()) {
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_HTTPAUTH, CURLAUTH_BEARER));
        LLMAPI_CURL_TRY(curl_easy_setopt(ctx, CURLOPT_XOAUTH2_BEARER, bearer.c_str()));
    }

    // LLMAPI_CURL_TRY(::curl_easy_setopt(ctx, CURLOPT_VERBOSE, 1L));

    LLMAPI_CURL_TRY(::curl_easy_perform(ctx));
    long code;
    LLMAPI_CURL_TRY(curl_easy_getinfo(ctx, CURLINFO_RESPONSE_CODE, &code));
    std::string_view data(curl_write_buffer.data(), curl_write_size);
    curl_write_size = 0;
    reset();
    return { static_cast<http_status>(code), data };
}

std::size_t curl_thread_local_buffer_size() noexcept { return CURL_MAX_WRITE_SIZE; }

} // namespace llmapi::net
