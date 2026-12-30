#include "llmapi/openai/chat_completions.hh"

#include <cstdio>
#include <iostream>
#include <print>

int main(int argc, const char** argv) {
    if (argc < 3) {
        std::println(stderr, "Usage: {} <base_url> <api_key>", argv[0]);
        return 1;
    }
    llmapi::openai::completions completions({
        .base_url = argv[1],
        .api_key = argv[2],
        .model = "deepseek/deepseek-v4.1-flash"
    });
    completions.add_to_history({
        .role = llmapi::openai::role::developer,
        .content = "You are a helpful assistant."
    });
    std::print(std::cout, "> ");
    std::string input;
    while (std::getline(std::cin, input)) {
        if (input.starts_with("/")) {
            if (input == "/exit") {
                return 0;
            } else if (input == "/history") {
                // Print the conversation history
                for (const auto& [role, content, reasoning_content] : completions.get_history()) {
                    if (!reasoning_content.empty()) {
                        std::println(std::cout, "[{} reasoning] {}", to_string(role), reasoning_content);
                    }
                    std::println(std::cout, "[{}] {}", to_string(role), content);
                }
            } else {
                std::println(std::cout, "Unknown command: {}", input);
            }
            std::print(std::cout, "> ");
            continue;
        }
        std::string_view res = completions.send_new_prompt({
            .role = llmapi::openai::role::user,
            .content = std::move(input),
        });
        std::println(std::cout, "Response: {}", res);
        std::print(std::cout, "> ");
    }
}
