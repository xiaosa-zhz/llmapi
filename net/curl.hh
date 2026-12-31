#ifndef LLM_API_DETAILS_NET_CURL_HH
#define LLM_API_DETAILS_NET_CURL_HH 1

#include <concepts>
#include <type_traits>
#include <cstdint>
#include <utility>
#include <string>
#include <string_view>
#include <span>
#include <system_error>
#include <vector>

#include "cstring.hh"

namespace llmapi::net {

const std::error_category& curl_category() noexcept;
std::size_t curl_thread_local_buffer_size() noexcept;

enum class http_method {
    unknown, get, post, del,
};

enum class http_status : long {
    unknown = 0,
    ok = 200,
    created = 201,
    accepted = 202,
    no_content = 204,
    bad_request = 400,
    unauthorized = 401,
    forbidden = 403,
    not_found = 404,
    i_am_a_teapot = 418,
    internal_server_error = 500,
    not_implemented = 501,
    bad_gateway = 502,
    service_unavailable = 503,
};

struct http_result {
    http_status code;
    std::string_view data;
};

enum class http_header_type {
    custom,
    accept_encoding,
    user_agent,
    referer,
    referer_auto,
    cookie,
    transfer_encoding,
    range,
};

struct http_header {
    cstring_view value;
    http_header_type type = http_header_type::custom;
};

class http_request
{
public:
    http_request() noexcept = default;
    explicit http_request(cstring_view url) noexcept : url(url) {}
    http_request(const http_request&) = delete;
    http_request& operator=(const http_request&) = delete;
    http_request(http_request&&) = delete;
    http_request& operator=(http_request&&) = delete;
    ~http_request() = default;

    void swap(http_request& other) noexcept {
        if (this != &other) {
            std::swap(url, other.url);
            std::swap(bearer, other.bearer);
            std::swap(payload_callback_userdata, other.payload_callback_userdata);
            std::swap(payload_callback, other.payload_callback);
            std::swap(headers, other.headers);
            std::swap(method, other.method);
        }
    }

    friend void swap(http_request& lhs, http_request& rhs) noexcept {
        lhs.swap(rhs);
    }

    http_request& set_url(cstring_view url) noexcept {
        this->url = url;
        return *this;
    }

    template<typename F>
        requires std::is_invocable_r_v<std::size_t, F&, std::span<char>>
    http_request& set_payload_callback(F& func) noexcept {
        this->payload_callback_userdata = std::addressof(func);
        this->payload_callback = +[](char* ptr, std::size_t size, std::size_t nitems, void* userdata) -> std::size_t {
            F* func = static_cast<F*>(userdata);
            return (*func)({ ptr, size * nitems });
        };
        return *this;
    }

    http_request& set_method(http_method method) noexcept {
        this->method = method;
        return *this;
    }

    http_request& set_bearer(cstring_view token) {
        bearer = token;
        return *this;
    }

    http_request& append_header(http_header_type type, cstring_view value) {
        return append_header({ value, type });
    }

    http_request& append_header(cstring_view raw_header) {
        return append_header({ .value = raw_header });
    }

    http_request& append_header(http_header header) {
        headers.push_back(std::move(header));
        return *this;
    }

    http_request& reset() noexcept {
        http_request().swap(*this);
        return *this;
    }

    http_result perform();

private:
    cstring_view url;
    cstring_view bearer;
    std::vector<http_header> headers;
    void* payload_callback_userdata = nullptr;
    std::size_t(*payload_callback)(char*, std::size_t, std::size_t, void*) = nullptr;
    http_method method = http_method::unknown;
};

} // namespace llmapi::net

#endif // LLM_API_DETAILS_NET_CURL_HH
