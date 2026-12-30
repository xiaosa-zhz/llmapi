#ifndef LLM_API_CONFIGURATION_HH
#define LLM_API_CONFIGURATION_HH 1

#include <string>

namespace llmapi {

struct config {
    std::string base_url;
    std::string api_key;
    std::string model;
};

} // namespace llmapi

#endif // LLM_API_CONFIGURATION_HH
