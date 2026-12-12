#pragma once

#include "token.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace o {

struct LanguageConfig {
    std::string lineComment = "//";
    std::string blockCommentOpen = "/*";
    std::string blockCommentClose = "*/";

    // Maps single-word or multi-word (normalized single-space separated) aliases to TokenType
    std::unordered_map<std::string, TokenType> wordAliases;
    // Maximum number of words in any multi-word alias
    size_t maxAliasWords = 1;

    // Symbol aliases if user defines custom symbol operators (e.g. non-word operators)
    std::unordered_map<std::string, TokenType> symbolAliases;

    static LanguageConfig defaults();
    static LanguageConfig fromFile(const std::string& path);
    void loadFromJsonString(const std::string& jsonStr);

    void registerAlias(const std::string& alias, TokenType type);
};

} // namespace o
