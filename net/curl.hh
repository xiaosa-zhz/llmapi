#ifndef LLM_API_DETAILS_NET_CURL_HH
#define LLM_API_DETAILS_NET_CURL_HH 1

#include <concepts>
#include <cstdint>
#include <utility>
#include <string>
#include <string_view>
#include <span>
#include <system_error>
#include <vector>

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
    std::string value;
    http_header_type type = http_header_type::custom;
};

class http_request
{
public:
    http_request() noexcept = default;
    explicit http_request(std::string url) noexcept : url(std::move(url)) {}
    http_request(const http_request&) = delete;
    http_request& operator=(const http_request&) = delete;
    http_request(http_request&&) noexcept = default;
    http_request& operator=(http_request&&) noexcept = default;
    ~http_request() = default;

    void swap(http_request& other) noexcept {
        if (this != &other) {
            std::swap(url, other.url);
            std::swap(payload, other.payload);
            std::swap(headers, other.headers);
            std::swap(method, other.method);
        }
    }

    friend void swap(http_request& lhs, http_request& rhs) noexcept {
        lhs.swap(rhs);
    }

    template<typename T>
        requires std::assignable_from<std::string&, T>
    http_request& set_url(T&& url) noexcept(std::is_nothrow_assignable_v<std::string&, T>) {
        this->url = std::forward<T>(url);
        return *this;
    }

    template<typename T>
        requires std::assignable_from<std::string&, T>
    http_request& set_payload(T&& payload) noexcept(std::is_nothrow_assignable_v<std::string&, T>) {
        this->payload = std::forward<T>(payload);
        return *this;
    }

    http_request& clear_payload() noexcept {
        payload.clear();
        return *this;
    }

    http_request& set_method(http_method method) noexcept {
        this->method = method;
        return *this;
    }

    http_request& set_bearer(std::string token) {
        bearer = std::move(token);
        return *this;
    }

    http_request& append_header(http_header_type type, std::string value) {
        return append_header({ std::move(value), type });
    }

    http_request& append_header(std::string raw_header) {
        return append_header({ .value = std::move(raw_header) });
    }

    http_request& append_header(http_header header) {
        headers.push_back(std::move(header));
        return *this;
    }

    http_request& clear_headers() noexcept {
        headers.clear();
        return *this;
    }

    http_request& reset() noexcept {
        http_request().swap(*this);
        return *this;
    }

    http_result perform();

private:
    std::string url;
    std::string payload;
    std::string bearer;
    std::vector<http_header> headers;
    http_method method = http_method::unknown;
};

} // namespace llmapi::net

#endif // LLM_API_DETAILS_NET_CURL_HH
