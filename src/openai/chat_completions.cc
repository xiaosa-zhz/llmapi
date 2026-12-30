#include "llmapi/openai/chat_completions.hh"
#include "curl.hh"

#include <simdjson.h>

#include <format>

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
    net::http_request req(cfg.base_url + "/chat/completions");
    req.set_method(net::http_method::post);
    req.set_bearer(cfg.api_key);
    req.append_header("Content-Type: application/json");
    {
        simdjson::builder::string_builder builder;
        builder.start_object();
        builder.append_key_value<"model">(cfg.model);
        builder.append_comma();
        builder.escape_and_append_with_quotes<"messages">();
        builder.append_colon();
        builder.start_array();
        for (const auto& [role, content, reasoning_content] : history) {
            builder.start_object();
            builder.append_key_value<"role">(to_string(role));
            builder.append_comma();
            builder.append_key_value<"content">(content);
            if (!reasoning_content.empty()) {
                builder.append_comma();
                builder.append_key_value<"reasoning_content">(reasoning_content);
            }
            builder.end_object();
            builder.append_comma();
        }
        builder.start_object();
        builder.append_key_value<"role">(to_string(prompt.role));
        builder.append_comma();
        builder.append_key_value<"content">(prompt.content);
        builder.end_object();
        builder.end_array();
        builder.end_object();
        req.set_payload(std::move(builder));
    }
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
    history.push_back(std::move(prompt));
    history.push_back(std::move(response));
    return history.back().content;
}

} // namespace llmapi::openai
