#include "lexer.hpp"

#include <cctype>
#include <sstream>
#include <stdexcept>

namespace o {

Lexer::Lexer(std::string source, const LanguageConfig& config)
    : src_(std::move(source)), config_(config) {}

char Lexer::advance() {
    char c = src_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else {
        ++col_;
    }
    return c;
}

bool Lexer::startsWith(const std::string& prefix) const {
    if (prefix.empty() || pos_ + prefix.size() > src_.size()) return false;
    return src_.compare(pos_, prefix.size(), prefix) == 0;
}

void Lexer::skipWhitespaceAndComments() {
    while (!isAtEnd()) {
        char c = peek();
        if (std::isspace(static_cast<unsigned char>(c))) {
            advance();
            continue;
        }
        if (startsWith(config_.lineComment)) {
            while (!isAtEnd() && peek() != '\n') {
                advance();
            }
            continue;
        }
        if (startsWith(config_.blockCommentOpen)) {
            int startLine = line_;
            int startCol = col_;
            for (size_t i = 0; i < config_.blockCommentOpen.size(); ++i) advance();
            while (!isAtEnd() && !startsWith(config_.blockCommentClose)) {
                advance();
            }
            if (isAtEnd()) {
                std::ostringstream err;
                err << "Unterminated block comment starting at line " << startLine << ", column " << startCol;
                throw std::runtime_error(err.str());
            }
            for (size_t i = 0; i < config_.blockCommentClose.size(); ++i) advance();
            continue;
        }
        break;
    }
}

Token Lexer::readString(char quote) {
    int startLine = line_;
    int startCol = col_;
    advance(); // consume opening quote

    std::string value;
    bool hasInterpolation = false;
    bool allowInterpolation = (quote == '\'' || quote == '`');

    while (!isAtEnd() && peek() != quote) {
        char c = advance();
        if (c == '\\') {
            if (isAtEnd()) {
                throw std::runtime_error("Unterminated escape sequence in string");
            }
            char esc = advance();
            switch (esc) {
                case 'n': value.push_back('\n'); break;
                case 't': value.push_back('\t'); break;
                case 'r': value.push_back('\r'); break;
                case '\\': value.push_back('\\'); break;
                case '"': value.push_back('"'); break;
                case '\'': value.push_back('\''); break;
                case '`': value.push_back('`'); break;
                case '@':
                    // Escaped '@' should stay literal in interpolated strings
                    if (allowInterpolation) {
                        value.push_back('\x01'); // sentinel for literal '@'
                    } else {
                        value.push_back('@');
                    }
                    break;
                default:
                    value.push_back(esc);
                    break;
            }
        } else {
            if (allowInterpolation && c == '@') {
                char next = peek();
                if (next == '{' || std::isalpha(static_cast<unsigned char>(next)) || next == '_') {
                    hasInterpolation = true;
                }
            }
            value.push_back(c);
        }
    }

    if (isAtEnd()) {
        std::ostringstream err;
        err << "Unterminated string literal at line " << startLine << ", column " << startCol;
        throw std::runtime_error(err.str());
    }
    advance(); // consume closing quote

    Token tok;
    tok.type = hasInterpolation ? TokenType::INTERP_STRING : TokenType::STRING_LIT;
    if (!hasInterpolation && allowInterpolation) {
        // Restore escaped '@' sentinels if no interpolation was found
        for (char& ch : value) {
            if (ch == '\x01') ch = '@';
        }
    }
    tok.lexeme = std::move(value);
    tok.line = startLine;
    tok.column = startCol;
    return tok;
}

Token Lexer::readNumber() {
    int startLine = line_;
    int startCol = col_;
    std::string num;
    bool isFloat = false;

    while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
        num.push_back(advance());
    }
    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek(1)))) {
        isFloat = true;
        num.push_back(advance()); // '.'
        while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
            num.push_back(advance());
        }
    }

    return Token{isFloat ? TokenType::FLOAT_LIT : TokenType::INT_LIT, std::move(num), startLine, startCol};
}

Token Lexer::readWordOrAlias() {
    int startLine = line_;
    int startCol = col_;

    auto isIdentChar = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    };

    // Collect up to config_.maxAliasWords words with their end positions
    struct WordSpan {
        std::string phrase;
        size_t endPos;
        int endLine;
        int endCol;
    };

    std::vector<WordSpan> candidates;
    size_t savedPos = pos_;
    int savedLine = line_;
    int savedCol = col_;

    std::string accumulated;
    for (size_t w = 0; w < config_.maxAliasWords; ++w) {
        if (w > 0) {
            // Skip horizontal whitespace between words
            bool hadSpace = false;
            while (!isAtEnd() && (peek() == ' ' || peek() == '\t')) {
                advance();
                hadSpace = true;
            }
            if (!hadSpace || isAtEnd() || !(std::isalpha(static_cast<unsigned char>(peek())) || peek() == '_')) {
                break;
            }
            accumulated.push_back(' ');
        }

        std::string word;
        while (!isAtEnd() && isIdentChar(peek())) {
            word.push_back(advance());
        }
        if (word.empty()) break;
        accumulated += word;
        candidates.push_back({accumulated, pos_, line_, col_});
    }

    // Match longest phrase first
    for (auto it = candidates.rbegin(); it != candidates.rend(); ++it) {
        auto found = config_.wordAliases.find(it->phrase);
        if (found != config_.wordAliases.end()) {
            pos_ = it->endPos;
            line_ = it->endLine;
            col_ = it->endCol;
            return Token{found->second, it->phrase, startLine, startCol};
        }
    }

    // No alias matched: consume just the first word as IDENT
    pos_ = candidates[0].endPos;
    line_ = candidates[0].endLine;
    col_ = candidates[0].endCol;
    (void)savedPos;
    (void)savedLine;
    (void)savedCol;
    return Token{TokenType::IDENT, candidates[0].phrase, startLine, startCol};
}

Token Lexer::readSymbol() {
    int startLine = line_;
    int startCol = col_;

    // Check custom symbol aliases longest-first
    std::string bestCustom;
    TokenType bestCustomType = TokenType::END_OF_FILE;
    for (const auto& [sym, type] : config_.symbolAliases) {
        if (sym.size() > bestCustom.size() && startsWith(sym)) {
            bestCustom = sym;
            bestCustomType = type;
        }
    }

    // Built-in multi-char operators
    struct OpEntry {
        const char* text;
        TokenType type;
    };
    static const OpEntry builtInOps[] = {
        {"===", TokenType::OP_STRICT_EQ},
        {"!==", TokenType::OP_STRICT_NEQ},
        {"=>", TokenType::OP_ARROW},
        {"==", TokenType::OP_EQ},
        {"!=", TokenType::OP_NEQ},
        {"<=", TokenType::OP_LTE},
        {">=", TokenType::OP_GTE},
        {"++", TokenType::OP_PLUS_PLUS},
        {"--", TokenType::OP_MINUS_MINUS},
        {"+=", TokenType::OP_PLUS_ASSIGN},
        {"-=", TokenType::OP_MINUS_ASSIGN},
        {"*=", TokenType::OP_STAR_ASSIGN},
        {"/=", TokenType::OP_SLASH_ASSIGN},
        {"&&", TokenType::OP_AND},
        {"||", TokenType::OP_OR},
        {"??", TokenType::OP_NULL_COALESCE},
    };

    for (const auto& op : builtInOps) {
        std::string s(op.text);
        if (startsWith(s) && s.size() >= bestCustom.size()) {
            for (size_t i = 0; i < s.size(); ++i) advance();
            return Token{op.type, s, startLine, startCol};
        }
    }

    if (bestCustom.size() > 1) {
        for (size_t i = 0; i < bestCustom.size(); ++i) advance();
        return Token{bestCustomType, bestCustom, startLine, startCol};
    }

    char c = advance();
    if (!bestCustom.empty() && bestCustom.size() == 1) {
        return Token{bestCustomType, bestCustom, startLine, startCol};
    }

    switch (c) {
        case '+': return Token{TokenType::OP_PLUS, "+", startLine, startCol};
        case '-': return Token{TokenType::OP_MINUS, "-", startLine, startCol};
        case '*': return Token{TokenType::OP_STAR, "*", startLine, startCol};
        case '/': return Token{TokenType::OP_SLASH, "/", startLine, startCol};
        case '=': return Token{TokenType::OP_ASSIGN, "=", startLine, startCol};
        case '<': return Token{TokenType::OP_LT, "<", startLine, startCol};
        case '>': return Token{TokenType::OP_GT, ">", startLine, startCol};
        case '!': return Token{TokenType::OP_NOT, "!", startLine, startCol};
        case '?': return Token{TokenType::OP_QUESTION, "?", startLine, startCol};
        case ':': return Token{TokenType::OP_COLON, ":", startLine, startCol};
        case '(': return Token{TokenType::LPAREN, "(", startLine, startCol};
        case ')': return Token{TokenType::RPAREN, ")", startLine, startCol};
        case '{': return Token{TokenType::LBRACE, "{", startLine, startCol};
        case '}': return Token{TokenType::RBRACE, "}", startLine, startCol};
        case '[': return Token{TokenType::LBRACKET, "[", startLine, startCol};
        case ']': return Token{TokenType::RBRACKET, "]", startLine, startCol};
        case ',': return Token{TokenType::COMMA, ",", startLine, startCol};
        case '.': return Token{TokenType::DOT, ".", startLine, startCol};
        case ';': return Token{TokenType::SEMICOLON, ";", startLine, startCol};
        default: {
            std::ostringstream err;
            err << "Unexpected character '" << c << "' at line " << startLine << ", column " << startCol;
            throw std::runtime_error(err.str());
        }
    }
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    while (true) {
        skipWhitespaceAndComments();
        if (isAtEnd()) {
            tokens.push_back(Token{TokenType::END_OF_FILE, "", line_, col_});
            break;
        }

        char c = peek();
        if (c == '"' || c == '\'' || c == '`') {
            tokens.push_back(readString(c));
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            tokens.push_back(readNumber());
        } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            tokens.push_back(readWordOrAlias());
        } else {
            tokens.push_back(readSymbol());
        }
    }
    return tokens;
}

} // namespace o
