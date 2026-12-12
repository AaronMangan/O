#pragma once

#include "config.hpp"
#include "token.hpp"

#include <string>
#include <vector>

namespace o {

class Lexer {
public:
    Lexer(std::string source, const LanguageConfig& config);

    std::vector<Token> tokenize();

private:
    std::string src_;
    const LanguageConfig& config_;
    size_t pos_ = 0;
    int line_ = 1;
    int col_ = 1;

    bool isAtEnd() const { return pos_ >= src_.size(); }
    char peek(size_t offset = 0) const {
        return (pos_ + offset < src_.size()) ? src_[pos_ + offset] : '\0';
    }
    char advance();
    bool startsWith(const std::string& prefix) const;
    void skipWhitespaceAndComments();

    Token readString(char quote);
    Token readNumber();
    Token readWordOrAlias();
    Token readSymbol();
};

} // namespace o
