#pragma once

// Embedded in generated programs that import Lib.Env.
static constexpr const char* ENV_RUNTIME = R"OENV(
inline std::string o_env_trim_left(const std::string& value) {
    size_t start = 0;
    while (start < value.size() &&
           std::isspace(static_cast<unsigned char>(value[start]))) {
        ++start;
    }
    return value.substr(start);
}

inline std::string o_env_trim_right(const std::string& value) {
    size_t end = value.size();
    while (end > 0 &&
           std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(0, end);
}

inline std::string o_env_trim(const std::string& value) {
    return o_env_trim_right(o_env_trim_left(value));
}

[[noreturn]] inline void o_env_parse_error(size_t line, const std::string& message) {
    throw std::runtime_error(".env line " + std::to_string(line) + ": " + message);
}

inline bool o_env_valid_key(const std::string& key) {
    if (key.empty()) return false;
    auto isStart = [](unsigned char ch) {
        return std::isalpha(ch) || ch == '_';
    };
    auto isPart = [](unsigned char ch) {
        return std::isalnum(ch) || ch == '_';
    };
    if (!isStart(static_cast<unsigned char>(key[0]))) return false;
    for (size_t i = 1; i < key.size(); ++i) {
        if (!isPart(static_cast<unsigned char>(key[i]))) return false;
    }
    return true;
}

inline void o_env_validate_process_key(const std::string& key) {
    if (key.empty() || key.find('=') != std::string::npos ||
        key.find('\0') != std::string::npos) {
        throw std::runtime_error("Invalid environment variable name");
    }
}

inline std::string o_env_get(const std::string& key) {
    o_env_validate_process_key(key);
    const char* value = std::getenv(key.c_str());
    if (!value) throw std::runtime_error("Environment variable not found: " + key);
    return value;
}

inline bool o_env_has(const std::string& key) {
    o_env_validate_process_key(key);
    return std::getenv(key.c_str()) != nullptr;
}

inline void o_env_overwrite(const std::string& key, const std::string& value) {
    o_env_validate_process_key(key);
    if (value.find('\0') != std::string::npos) {
        throw std::runtime_error("Environment variable value cannot contain a NUL character");
    }
    if (!std::getenv(key.c_str())) {
        throw std::runtime_error("Environment variable not found: " + key);
    }
    if (::setenv(key.c_str(), value.c_str(), 1) != 0) {
        throw std::runtime_error("Could not overwrite environment variable " + key +
                                 ": " + std::strerror(errno));
    }
}

inline std::string o_env_parse_value(const std::string& source, size_t line) {
    std::string value = o_env_trim_left(source);
    if (value.empty()) return "";

    char quote = value[0];
    if (quote == '"' || quote == '\'') {
        std::string result;
        size_t i = 1;
        bool closed = false;
        for (; i < value.size(); ++i) {
            char ch = value[i];
            if (quote == '"' && ch == '\\') {
                if (i + 1 >= value.size()) {
                    o_env_parse_error(line, "incomplete escape in quoted value");
                }
                char escaped = value[++i];
                switch (escaped) {
                case 'n': result.push_back('\n'); break;
                case 'r': result.push_back('\r'); break;
                case 't': result.push_back('\t'); break;
                case '\\': result.push_back('\\'); break;
                case '"': result.push_back('"'); break;
                case '$': result.push_back('$'); break;
                default:
                    result.push_back('\\');
                    result.push_back(escaped);
                    break;
                }
            } else if (ch == quote) {
                closed = true;
                ++i;
                break;
            } else {
                result.push_back(ch);
            }
        }
        if (!closed) o_env_parse_error(line, "unterminated quoted value");
        std::string trailing = o_env_trim_left(value.substr(i));
        if (!trailing.empty() && trailing[0] != '#') {
            o_env_parse_error(line, "unexpected text after quoted value");
        }
        return result;
    }

    size_t comment = value.find('#');
    while (comment != std::string::npos) {
        if (comment == 0 ||
            std::isspace(static_cast<unsigned char>(value[comment - 1]))) {
            value.resize(comment);
            break;
        }
        comment = value.find('#', comment + 1);
    }
    return o_env_trim_right(value);
}

inline OArrayPtr o_env_load(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Could not open .env file: " + path);

    auto values = std::make_shared<OArray>();
    std::string line;
    size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (lineNumber == 1 && line.compare(0, 3, "\xef\xbb\xbf") == 0) {
            line.erase(0, 3);
        }
        line = o_env_trim(line);
        if (line.empty() || line[0] == '#') continue;

        if (line.compare(0, 6, "export") == 0 && line.size() > 6 &&
            std::isspace(static_cast<unsigned char>(line[6]))) {
            line = o_env_trim_left(line.substr(6));
        }

        size_t equals = line.find('=');
        if (equals == std::string::npos) {
            o_env_parse_error(lineNumber, "expected KEY=VALUE");
        }
        std::string key = o_env_trim(line.substr(0, equals));
        if (!o_env_valid_key(key)) {
            o_env_parse_error(lineNumber, "invalid environment variable name");
        }
        std::string value = o_env_parse_value(line.substr(equals + 1), lineNumber);

        auto existing = values->colIndex.find(key);
        if (existing == values->colIndex.end()) {
            values->colIndex[key] = values->items.size();
            values->items.emplace_back(std::move(value));
        } else {
            values->items[existing->second] = std::move(value);
        }
    }
    if (input.bad()) throw std::runtime_error("Could not read .env file: " + path);
    return values;
}
)OENV";
