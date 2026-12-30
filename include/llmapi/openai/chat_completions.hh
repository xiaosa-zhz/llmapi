#ifndef LLM_API_OPENAI_CHAT_COMPLETIONS_HH
#define LLM_API_OPENAI_CHAT_COMPLETIONS_HH 1

#include <string>
#include <string_view>
#include <span>
#include <vector>

#include "llmapi/config.hh"

namespace llmapi::openai {

enum class role {
    system, developer, user, assistant, tool
};

struct prompt {
    openai::role role = openai::role::user;
    std::string content;
};

class completions
{
public:
    completions() = delete;
    completions(config cfg) : cfg(std::move(cfg)) {}

    void set_streaming(bool value) noexcept { streaming = value; }
    void send_prompts(std::vector<prompt> prompts, std::span<char> response);

private:
    config cfg;
    bool streaming = false;
};

} // namespace llmapi::openai

#endif // LLM_API_OPENAI_CHAT_COMPLETIONS_HH
