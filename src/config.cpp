#include "config.hpp"
#include "json.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace o {

namespace {

std::string normalizePhrase(const std::string& s) {
    std::string out;
    bool inSpace = true;
    for (char c : s) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!inSpace) {
                out.push_back(' ');
                inSpace = true;
            }
        } else {
            out.push_back(c);
            inSpace = false;
        }
    }
    if (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

bool isWordPhrase(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != ' ') {
            return false;
        }
    }
    return std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_';
}

size_t countWords(const std::string& s) {
    if (s.empty()) return 0;
    size_t count = 1;
    for (char c : s) {
        if (c == ' ') ++count;
    }
    return count;
}

} // namespace

void LanguageConfig::registerAlias(const std::string& rawAlias, TokenType type) {
    std::string alias = normalizePhrase(rawAlias);
    if (alias.empty()) return;

    if (isWordPhrase(alias)) {
        wordAliases[alias] = type;
        maxAliasWords = std::max(maxAliasWords, countWords(alias));
    } else {
        symbolAliases[alias] = type;
    }
}

LanguageConfig LanguageConfig::defaults() {
    LanguageConfig cfg;

    // Base keywords
    cfg.registerAlias("set", TokenType::KW_SET);
    cfg.registerAlias("function", TokenType::KW_FUNCTION);
    cfg.registerAlias("while", TokenType::KW_WHILE);
    cfg.registerAlias("for", TokenType::KW_FOR);
    cfg.registerAlias("print", TokenType::KW_PRINT);
    cfg.registerAlias("input", TokenType::KW_INPUT);
    cfg.registerAlias("wait", TokenType::KW_WAIT);
    cfg.registerAlias("include", TokenType::KW_INCLUDE);
    cfg.registerAlias("namespace", TokenType::KW_NAMESPACE);
    cfg.registerAlias("use", TokenType::KW_USE);
    cfg.registerAlias("type", TokenType::KW_TYPE);
    cfg.registerAlias("return", TokenType::KW_RETURN);
    cfg.registerAlias("if", TokenType::KW_IF);
    cfg.registerAlias("else", TokenType::KW_ELSE);
    cfg.registerAlias("match", TokenType::KW_MATCH);
    cfg.registerAlias("default", TokenType::KW_DEFAULT);
    cfg.registerAlias("class", TokenType::KW_CLASS);
    cfg.registerAlias("singleton", TokenType::KW_SINGLETON);
    cfg.registerAlias("new", TokenType::KW_NEW);
    cfg.registerAlias("this", TokenType::KW_THIS);
    cfg.registerAlias("true", TokenType::KW_TRUE);
    cfg.registerAlias("false", TokenType::KW_FALSE);
    cfg.registerAlias("null", TokenType::KW_NULL);
    cfg.registerAlias("public", TokenType::KW_PUBLIC);
    cfg.registerAlias("protected", TokenType::KW_PROTECTED);
    cfg.registerAlias("private", TokenType::KW_PRIVATE);
    cfg.registerAlias("extends", TokenType::KW_EXTENDS);
    cfg.registerAlias("try", TokenType::KW_TRY);
    cfg.registerAlias("catch", TokenType::KW_CATCH);
    cfg.registerAlias("finally", TokenType::KW_FINALLY);
    cfg.registerAlias("throw", TokenType::KW_THROW);

    // Base types
    cfg.registerAlias("integer", TokenType::TYPE_INTEGER);
    cfg.registerAlias("float", TokenType::TYPE_FLOAT);
    cfg.registerAlias("string", TokenType::TYPE_STRING);
    cfg.registerAlias("boolean", TokenType::TYPE_BOOLEAN);
    cfg.registerAlias("array", TokenType::TYPE_ARRAY);
    cfg.registerAlias("object", TokenType::TYPE_OBJECT);

    // Base symbol operators
    cfg.registerAlias("+", TokenType::OP_PLUS);
    cfg.registerAlias("-", TokenType::OP_MINUS);
    cfg.registerAlias("*", TokenType::OP_STAR);
    cfg.registerAlias("/", TokenType::OP_SLASH);
    cfg.registerAlias("++", TokenType::OP_PLUS_PLUS);
    cfg.registerAlias("--", TokenType::OP_MINUS_MINUS);
    cfg.registerAlias("+=", TokenType::OP_PLUS_ASSIGN);
    cfg.registerAlias("-=", TokenType::OP_MINUS_ASSIGN);
    cfg.registerAlias("increase by", TokenType::OP_PLUS_ASSIGN);
    cfg.registerAlias("decrease by", TokenType::OP_MINUS_ASSIGN);
    cfg.registerAlias("=", TokenType::OP_ASSIGN);
    cfg.registerAlias("==", TokenType::OP_EQ);
    cfg.registerAlias("!=", TokenType::OP_NEQ);
    cfg.registerAlias("===", TokenType::OP_STRICT_EQ);
    cfg.registerAlias("!==", TokenType::OP_STRICT_NEQ);
    cfg.registerAlias("<", TokenType::OP_LT);
    cfg.registerAlias(">", TokenType::OP_GT);
    cfg.registerAlias("<=", TokenType::OP_LTE);
    cfg.registerAlias(">=", TokenType::OP_GTE);
    cfg.registerAlias("!", TokenType::OP_NOT);
    cfg.registerAlias("&&", TokenType::OP_AND);
    cfg.registerAlias("||", TokenType::OP_OR);
    cfg.registerAlias("??", TokenType::OP_NULL_COALESCE);
    cfg.registerAlias("=>", TokenType::OP_ARROW);
    cfg.registerAlias("is null", TokenType::OP_IS_NULL);
    cfg.registerAlias("is not null", TokenType::OP_IS_NOT_NULL);
    cfg.registerAlias(".", TokenType::DOT);

    return cfg;
}

void LanguageConfig::loadFromJsonString(const std::string& jsonStr) {
    JsonValue root = parseJson(jsonStr);
    if (!root.isObject()) {
        throw std::runtime_error("config.json root must be a JSON object");
    }

    static const std::unordered_map<std::string, TokenType> canonicalMap = {
        {"set", TokenType::KW_SET},
        {"function", TokenType::KW_FUNCTION},
        {"while", TokenType::KW_WHILE},
        {"for", TokenType::KW_FOR},
        {"print", TokenType::KW_PRINT},
        {"input", TokenType::KW_INPUT},
        {"wait", TokenType::KW_WAIT},
        {"include", TokenType::KW_INCLUDE},
        {"namespace", TokenType::KW_NAMESPACE},
        {"use", TokenType::KW_USE},
        {"type", TokenType::KW_TYPE},
        {"return", TokenType::KW_RETURN},
        {"if", TokenType::KW_IF},
        {"else", TokenType::KW_ELSE},
        {"match", TokenType::KW_MATCH},
        {"default", TokenType::KW_DEFAULT},
        {"class", TokenType::KW_CLASS},
        {"singleton", TokenType::KW_SINGLETON},
        {"new", TokenType::KW_NEW},
        {"this", TokenType::KW_THIS},
        {"true", TokenType::KW_TRUE},
        {"false", TokenType::KW_FALSE},
        {"null", TokenType::KW_NULL},
        {"public", TokenType::KW_PUBLIC},
        {"protected", TokenType::KW_PROTECTED},
        {"private", TokenType::KW_PRIVATE},
        {"extends", TokenType::KW_EXTENDS},
        {"try", TokenType::KW_TRY},
        {"catch", TokenType::KW_CATCH},
        {"finally", TokenType::KW_FINALLY},
        {"throw", TokenType::KW_THROW},
        {"integer", TokenType::TYPE_INTEGER},
        {"float", TokenType::TYPE_FLOAT},
        {"string", TokenType::TYPE_STRING},
        {"boolean", TokenType::TYPE_BOOLEAN},
        {"array", TokenType::TYPE_ARRAY},
        {"object", TokenType::TYPE_OBJECT},
        {"+", TokenType::OP_PLUS},
        {"-", TokenType::OP_MINUS},
        {"*", TokenType::OP_STAR},
        {"/", TokenType::OP_SLASH},
        {"++", TokenType::OP_PLUS_PLUS},
        {"--", TokenType::OP_MINUS_MINUS},
        {"+=", TokenType::OP_PLUS_ASSIGN},
        {"-=", TokenType::OP_MINUS_ASSIGN},
        {"=", TokenType::OP_ASSIGN},
        {"==", TokenType::OP_EQ},
        {"!=", TokenType::OP_NEQ},
        {"===", TokenType::OP_STRICT_EQ},
        {"!==", TokenType::OP_STRICT_NEQ},
        {"<", TokenType::OP_LT},
        {">", TokenType::OP_GT},
        {"<=", TokenType::OP_LTE},
        {">=", TokenType::OP_GTE},
        {"!", TokenType::OP_NOT},
        {"&&", TokenType::OP_AND},
        {"||", TokenType::OP_OR},
        {"??", TokenType::OP_NULL_COALESCE},
        {"=>", TokenType::OP_ARROW},
        {"is null", TokenType::OP_IS_NULL},
        {"is not null", TokenType::OP_IS_NOT_NULL},
        {".", TokenType::DOT},
    };

    auto loadSection = [&](const char* sectionName) {
        const JsonValue* sec = root.get(sectionName);
        if (!sec || !sec->isObject()) return;
        for (const auto& [canonical, aliasesVal] : sec->asObject()) {
            auto it = canonicalMap.find(canonical);
            if (it == canonicalMap.end()) continue;
            if (!aliasesVal.isArray()) continue;
            for (const auto& item : aliasesVal.asArray()) {
                if (item.isString()) {
                    registerAlias(item.asString(), it->second);
                }
            }
        }
    };

    loadSection("keywords");
    loadSection("operators");
    loadSection("comparison");
    loadSection("conditionals");

    if (const JsonValue* vars = root.get("variables")) {
        if (vars->isObject()) {
            if (const JsonValue* types = vars->get("types")) {
                if (types->isObject()) {
                    for (const auto& [canonical, aliasesVal] : types->asObject()) {
                        auto it = canonicalMap.find(canonical);
                        if (it == canonicalMap.end() || !aliasesVal.isArray()) continue;
                        for (const auto& item : aliasesVal.asArray()) {
                            if (item.isString()) {
                                registerAlias(item.asString(), it->second);
                            }
                        }
                    }
                }
            }
        }
    }

    if (const JsonValue* comments = root.get("comments")) {
        if (comments->isObject()) {
            if (const JsonValue* line = comments->get("line")) {
                if (line->isString() && !line->asString().empty()) {
                    lineComment = line->asString();
                }
            }
            if (const JsonValue* block = comments->get("block")) {
                if (block->isObject()) {
                    if (const JsonValue* open = block->get("open")) {
                        if (open->isString() && !open->asString().empty()) {
                            blockCommentOpen = open->asString();
                        }
                    }
                    if (const JsonValue* close = block->get("close")) {
                        if (close->isString() && !close->asString().empty()) {
                            blockCommentClose = close->asString();
                        }
                    }
                }
            }
        }
    }
}

LanguageConfig LanguageConfig::fromFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("Could not open config file: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    LanguageConfig cfg = defaults();
    cfg.loadFromJsonString(ss.str());
    return cfg;
}

} // namespace o
