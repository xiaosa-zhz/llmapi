#include "llmapi/openai/chat_completions.hh"

#include <print>

int main() {
    llmapi::openai::completions completions({
        .base_url = "https://someapi.com/v1",
        .api_key = "sk-*****************",
        .model = "deepseek/deepseek-v4.1-flash"
    });
    std::vector<llmapi::openai::prompt> prompts;
    prompts.push_back({ .role = llmapi::openai::role::developer, .content = "You are a helpful assistant." });
    prompts.push_back({ .role = llmapi::openai::role::user, .content = "Hello, world!" });
    std::string response(65536, '\0');
    completions.send_prompts(std::move(prompts), response);
    std::println("Response: {}", response);
}
