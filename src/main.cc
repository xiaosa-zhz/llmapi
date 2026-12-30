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
    std::print(std::cout, "Prompt: ");
    std::string input;
    while (std::getline(std::cin, input)) {
        std::string_view res = completions.send_new_prompt({
            .role = llmapi::openai::role::user,
            .content = input
        });
        std::println(std::cout, "Response: {}", res);
        std::print(std::cout, "Prompt: ");
    }
}
