#ifndef LLM_API_OPENAI_CHAT_COMPLETIONS_HH
#define LLM_API_OPENAI_CHAT_COMPLETIONS_HH 1

#include <string>
#include <string_view>
#include <span>
#include <vector>

#include "llmapi/config.hh"

namespace llmapi::openai {

enum class role {
    unknown,
    system,
    developer,
    user,
    assistant,
    tool
};

std::string_view to_string(role r) noexcept;

struct prompt {
    openai::role role = openai::role::user;
    std::string content;
    std::string reasoning_content;
};

class completions
{
public:
    completions() = delete;
    completions(config cfg) : cfg(std::move(cfg)) {
        this->cfg.base_url.append("/chat/completions");
        history.reserve(16);
    }

    std::string_view send_new_prompt(prompt prompt);
    void save_reasoning_content(bool save) noexcept { is_save_reasoning_content = save; }
    std::span<const prompt> get_history() noexcept { return history; }
    void add_to_history(prompt prompt) { history.push_back(std::move(prompt)); }

    void rollback_to(std::size_t index) {
        if (index >= history.size()) return;
        history.resize(index);
    }

private:
    config cfg;
    std::vector<prompt> history;
    bool is_save_reasoning_content = false;
};

} // namespace llmapi::openai

#endif // LLM_API_OPENAI_CHAT_COMPLETIONS_HH
