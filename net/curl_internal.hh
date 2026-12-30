#ifndef LLM_API_DETAILS_NET_CURL_INTERNAL_HH
#define LLM_API_DETAILS_NET_CURL_INTERNAL_HH

#include "curl.hh"
#include <curl/curl.h>

namespace llmapi::net::details {

class curl_context
{
public:
    curl_context(const curl_context&) = delete;
    curl_context(curl_context&& other) = delete;
    curl_context& operator=(const curl_context&) = delete;
    curl_context& operator=(curl_context&& other) = delete;

    static ::CURL* handle();

private:
    curl_context();
    ~curl_context();

    ::CURL* curl_handle = nullptr;
};

} // namespace llmapi::net::details

#endif // LLM_API_DETAILS_NET_CURL_INTERNAL_HH
