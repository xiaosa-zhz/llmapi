#include "llmapi/openai/chat_completions.hh"

#include <simdjson.h>

#include "curl.hh"

namespace llmapi::openai {

namespace {

std::string_view to_string(role r) noexcept {
    switch (r) {
        case role::system: return "system";
        case role::developer: return "developer";
        case role::user: return "user";
        case role::assistant: return "assistant";
        case role::tool: return "tool";
    }
    return "unknown";
}

}

void completions::send_prompts(std::vector<prompt> prompts, std::span<char> response) {
    if (prompts.empty()) return;
    net::http_request req(cfg.base_url + "/chat/completions");
    req.set_method(net::http_method::post);
    req.set_bearer(cfg.api_key);
    req.append_header("Content-Type: application/json");
    simdjson::builder::string_builder builder;
    builder.start_object();
    builder.append_key_value<"model">(cfg.model);
    builder.append_comma();
    builder.escape_and_append_with_quotes<"messages">();
    builder.append_colon();
    builder.start_array();
    auto it = prompts.begin();
    const auto st = prompts.end();
    while (true) {
        builder.start_object();
        builder.append_key_value<"role">(to_string(it->role));
        builder.append_comma();
        builder.append_key_value<"content">(it->content);
        builder.end_object();
        ++it;
        if (it == st) break;
        builder.append_comma();
    }
    builder.end_array();
    builder.end_object();
    req.set_payload(std::move(builder));
    req.perform(response);
}

} // namespace llmapi::openai
