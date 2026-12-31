#pragma once

#include <string>
#include <vector>

namespace o {

enum class TokenType {
    // Keywords
    KW_SET,
    KW_FUNCTION,
    KW_WHILE,
    KW_FOR,
    KW_PRINT,
    KW_INPUT,
    KW_WAIT,
    KW_INCLUDE,
    KW_NAMESPACE,
    KW_USE,
    KW_TYPE,
    KW_RETURN,
    KW_IF,
    KW_ELSE,
    KW_MATCH,
    KW_DEFAULT,
    KW_CLASS,
    KW_SINGLETON,
    KW_NEW,
    KW_THIS,
    KW_TRUE,
    KW_FALSE,
    KW_NULL,
    KW_PUBLIC,
    KW_PROTECTED,
    KW_PRIVATE,
    KW_EXTENDS,
    KW_TRY,
    KW_CATCH,
    KW_FINALLY,
    KW_THROW,

    // Types
    TYPE_INTEGER,
    TYPE_FLOAT,
    TYPE_STRING,
    TYPE_BOOLEAN,
    TYPE_ARRAY,
    TYPE_OBJECT,

    // Operators & Comparisons
    OP_PLUS,
    OP_MINUS,
    OP_STAR,
    OP_SLASH,
    OP_PLUS_PLUS,
    OP_MINUS_MINUS,
    OP_PLUS_ASSIGN,
    OP_MINUS_ASSIGN,
    OP_STAR_ASSIGN,
    OP_SLASH_ASSIGN,
    OP_ASSIGN,
    OP_EQ,
    OP_NEQ,
    OP_STRICT_EQ,
    OP_STRICT_NEQ,
    OP_LT,
    OP_GT,
    OP_LTE,
    OP_GTE,
    OP_NOT,
    OP_AND,
    OP_OR,
    OP_NULL_COALESCE,
    OP_IS_NULL,
    OP_IS_NOT_NULL,
    OP_QUESTION,
    OP_COLON,
    OP_ARROW,

    // Punctuation
    LPAREN,
    RPAREN,
    LBRACE,
    RBRACE,
    LBRACKET,
    RBRACKET,
    COMMA,
    DOT,
    SEMICOLON,

    // Identifiers & Literals
    IDENT,
    INT_LIT,
    FLOAT_LIT,
    STRING_LIT,
    INTERP_STRING,

    END_OF_FILE
};

struct Token {
    TokenType type = TokenType::END_OF_FILE;
    std::string lexeme;
    int line = 1;
    int column = 1;
};

inline std::string tokenTypeName(TokenType t) {
    switch (t) {
        case TokenType::KW_SET: return "set";
        case TokenType::KW_FUNCTION: return "function";
        case TokenType::KW_WHILE: return "while";
        case TokenType::KW_FOR: return "for";
        case TokenType::KW_PRINT: return "print";
        case TokenType::KW_INPUT: return "input";
        case TokenType::KW_WAIT: return "wait";
        case TokenType::KW_INCLUDE: return "include";
        case TokenType::KW_NAMESPACE: return "namespace";
        case TokenType::KW_USE: return "use";
        case TokenType::KW_TYPE: return "type";
        case TokenType::KW_RETURN: return "return";
        case TokenType::KW_IF: return "if";
        case TokenType::KW_ELSE: return "else";
        case TokenType::KW_MATCH: return "match";
        case TokenType::KW_DEFAULT: return "default";
        case TokenType::KW_CLASS: return "class";
        case TokenType::KW_SINGLETON: return "singleton";
        case TokenType::KW_NEW: return "new";
        case TokenType::KW_THIS: return "this";
        case TokenType::KW_TRUE: return "true";
        case TokenType::KW_FALSE: return "false";
        case TokenType::KW_NULL: return "null";
        case TokenType::KW_PUBLIC: return "public";
        case TokenType::KW_PROTECTED: return "protected";
        case TokenType::KW_PRIVATE: return "private";
        case TokenType::KW_EXTENDS: return "extends";
        case TokenType::KW_TRY: return "try";
        case TokenType::KW_CATCH: return "catch";
        case TokenType::KW_FINALLY: return "finally";
        case TokenType::KW_THROW: return "throw";
        case TokenType::TYPE_INTEGER: return "integer";
        case TokenType::TYPE_FLOAT: return "float";
        case TokenType::TYPE_STRING: return "string";
        case TokenType::TYPE_BOOLEAN: return "boolean";
        case TokenType::TYPE_ARRAY: return "array";
        case TokenType::TYPE_OBJECT: return "object";
        case TokenType::OP_PLUS: return "+";
        case TokenType::OP_MINUS: return "-";
        case TokenType::OP_STAR: return "*";
        case TokenType::OP_SLASH: return "/";
        case TokenType::OP_PLUS_PLUS: return "++";
        case TokenType::OP_MINUS_MINUS: return "--";
        case TokenType::OP_PLUS_ASSIGN: return "+=";
        case TokenType::OP_MINUS_ASSIGN: return "-=";
        case TokenType::OP_STAR_ASSIGN: return "*=";
        case TokenType::OP_SLASH_ASSIGN: return "/=";
        case TokenType::OP_ASSIGN: return "=";
        case TokenType::OP_EQ: return "==";
        case TokenType::OP_NEQ: return "!=";
        case TokenType::OP_STRICT_EQ: return "===";
        case TokenType::OP_STRICT_NEQ: return "!==";
        case TokenType::OP_LT: return "<";
        case TokenType::OP_GT: return ">";
        case TokenType::OP_LTE: return "<=";
        case TokenType::OP_GTE: return ">=";
        case TokenType::OP_NOT: return "!";
        case TokenType::OP_AND: return "&&";
        case TokenType::OP_OR: return "||";
        case TokenType::OP_NULL_COALESCE: return "??";
        case TokenType::OP_IS_NULL: return "is null";
        case TokenType::OP_IS_NOT_NULL: return "is not null";
        case TokenType::OP_QUESTION: return "?";
        case TokenType::OP_COLON: return ":";
        case TokenType::OP_ARROW: return "=>";
        case TokenType::LPAREN: return "(";
        case TokenType::RPAREN: return ")";
        case TokenType::LBRACE: return "{";
        case TokenType::RBRACE: return "}";
        case TokenType::LBRACKET: return "[";
        case TokenType::RBRACKET: return "]";
        case TokenType::COMMA: return ",";
        case TokenType::DOT: return ".";
        case TokenType::SEMICOLON: return ";";
        case TokenType::IDENT: return "identifier";
        case TokenType::INT_LIT: return "integer";
        case TokenType::FLOAT_LIT: return "float";
        case TokenType::STRING_LIT: return "string";
        case TokenType::INTERP_STRING: return "interpolated string";
        case TokenType::END_OF_FILE: return "EOF";
    }
    return "unknown";
}

} // namespace o
