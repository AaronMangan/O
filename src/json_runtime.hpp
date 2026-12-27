#pragma once

// Generated programs use OValue rather than the compiler configuration's JsonValue.
static constexpr const char* JSON_RUNTIME = R"OJSON(
class OJsonParser {
public:
    explicit OJsonParser(const std::string& input, size_t arrayDepth = 0)
        : input_(input), arrayDepth_(arrayDepth) {}

    OVal parse() {
        OValue value = parseValue(0);
        whitespace();
        if (pos_ != input_.size()) fail("unexpected trailing characters");
        return OVal(std::move(value));
    }

private:
    const std::string& input_;
    size_t arrayDepth_;
    size_t pos_ = 0;

    [[noreturn]] void fail(const std::string& message) const {
        throw std::runtime_error("Invalid JSON at byte " + std::to_string(pos_) + ": " + message);
    }

    void whitespace() {
        while (pos_ < input_.size() && (input_[pos_] == ' ' || input_[pos_] == '\t' ||
               input_[pos_] == '\r' || input_[pos_] == '\n')) ++pos_;
    }

    bool take(char c) {
        if (pos_ < input_.size() && input_[pos_] == c) { ++pos_; return true; }
        return false;
    }

    void expect(char c) {
        if (!take(c)) fail(std::string("expected '") + c + "'");
    }

    static bool digit(char c) { return c >= '0' && c <= '9'; }

    unsigned int hex4() {
        unsigned int value = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos_ >= input_.size()) fail("incomplete Unicode escape");
            char c = input_[pos_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value += c - '0';
            else if (c >= 'a' && c <= 'f') value += c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') value += c - 'A' + 10;
            else fail("invalid Unicode escape");
        }
        return value;
    }

    static void appendCodepoint(std::string& out, unsigned int cp) {
        if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
        else if (cp <= 0x7ff) {
            out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else if (cp <= 0xffff) {
            out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        }
    }

    void appendUtf8(std::string& out, unsigned char first) {
        unsigned int cp;
        int extra;
        unsigned int minimum;
        if (first >= 0xc2 && first <= 0xdf) { cp = first & 0x1f; extra = 1; minimum = 0x80; }
        else if (first >= 0xe0 && first <= 0xef) { cp = first & 0x0f; extra = 2; minimum = 0x800; }
        else if (first >= 0xf0 && first <= 0xf4) { cp = first & 0x07; extra = 3; minimum = 0x10000; }
        else fail("invalid UTF-8");
        for (int i = 0; i < extra; ++i) {
            if (pos_ >= input_.size()) fail("incomplete UTF-8");
            unsigned char c = static_cast<unsigned char>(input_[pos_++]);
            if ((c & 0xc0) != 0x80) fail("invalid UTF-8");
            cp = (cp << 6) | (c & 0x3f);
        }
        if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))
            fail("invalid UTF-8 code point");
        appendCodepoint(out, cp);
    }

    std::string string() {
        expect('"');
        std::string out;
        while (pos_ < input_.size()) {
            unsigned char c = static_cast<unsigned char>(input_[pos_++]);
            if (c == '"') return out;
            if (c < 0x20) fail("unescaped control character");
            if (c >= 0x80) { appendUtf8(out, c); continue; }
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (pos_ == input_.size()) fail("incomplete escape");
            switch (input_[pos_++]) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned int cp = hex4();
                    if (cp >= 0xd800 && cp <= 0xdbff) {
                        if (!take('\\') || !take('u')) fail("missing low surrogate");
                        unsigned int low = hex4();
                        if (low < 0xdc00 || low > 0xdfff) fail("invalid low surrogate");
                        cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                    } else if (cp >= 0xdc00 && cp <= 0xdfff) {
                        fail("unexpected low surrogate");
                    }
                    appendCodepoint(out, cp);
                    break;
                }
                default: fail("invalid escape");
            }
        }
        fail("unterminated string");
    }

    OValue number() {
        size_t start = pos_;
        take('-');
        if (take('0')) {
            if (pos_ < input_.size() && digit(input_[pos_])) fail("leading zero");
        } else {
            if (pos_ >= input_.size() || input_[pos_] < '1' || input_[pos_] > '9') fail("expected digit");
            while (pos_ < input_.size() && digit(input_[pos_])) ++pos_;
        }
        bool floating = false;
        if (take('.')) {
            floating = true;
            if (pos_ >= input_.size() || !digit(input_[pos_])) fail("expected fractional digit");
            while (pos_ < input_.size() && digit(input_[pos_])) ++pos_;
        }
        if (take('e') || take('E')) {
            floating = true;
            if (!take('+')) take('-');
            if (pos_ >= input_.size() || !digit(input_[pos_])) fail("expected exponent digit");
            while (pos_ < input_.size() && digit(input_[pos_])) ++pos_;
        }
        std::string text = input_.substr(start, pos_ - start);
        try {
            if (floating) {
                double value = std::stod(text);
                if (!std::isfinite(value)) fail("number out of range");
                return value;
            }
            return std::stoll(text);
        } catch (const std::out_of_range&) {
            fail("number out of range");
        }
    }

    void skipContainer() {
        struct Frame {
            bool object;
            bool first = true;
            std::unordered_set<std::string> keys;
        };
        std::vector<Frame> stack;
        auto open = [&]() {
            bool object = input_[pos_++] == '{';
            stack.push_back(Frame{object, true, {}});
        };
        open();
        while (!stack.empty()) {
            whitespace();
            Frame& frame = stack.back();
            char close = frame.object ? '}' : ']';
            if (frame.first) {
                if (take(close)) { stack.pop_back(); continue; }
                frame.first = false;
            } else {
                if (take(close)) { stack.pop_back(); continue; }
                expect(',');
                whitespace();
            }
            if (frame.object) {
                std::string key = string();
                if (!frame.keys.insert(key).second) fail("duplicate object key");
                whitespace();
                expect(':');
                whitespace();
            }
            if (pos_ == input_.size()) fail("expected value");
            if (input_[pos_] == '[' || input_[pos_] == '{') {
                open();
            } else {
                parseValue(0);
            }
        }
    }

    OValue parseValue(size_t depth) {
        whitespace();
        if (pos_ == input_.size()) fail("expected value");
        char c = input_[pos_];
        if ((c == '[' || c == '{') && arrayDepth_ && depth >= arrayDepth_) {
            size_t start = pos_;
            skipContainer();
            return input_.substr(start, pos_ - start);
        }
        if ((c == '[' || c == '{') && depth >= 128) fail("nesting limit exceeded");
        if (c == '"') return string();
        if (c == '-' || digit(c)) return number();
        if (input_.compare(pos_, 4, "true") == 0) { pos_ += 4; return true; }
        if (input_.compare(pos_, 5, "false") == 0) { pos_ += 5; return false; }
        if (input_.compare(pos_, 4, "null") == 0) { pos_ += 4; return nullptr; }
        if (take('[')) {
            auto array = std::make_shared<OArray>();
            whitespace();
            if (take(']')) return array;
            while (true) {
                array->push(parseValue(depth + 1));
                whitespace();
                if (take(']')) return array;
                expect(',');
            }
        }
        if (take('{')) {
            auto object = std::make_shared<OArray>();
            object->jsonObject = true;
            whitespace();
            if (take('}')) return object;
            while (true) {
                whitespace();
                std::string key = string();
                whitespace();
                expect(':');
                OValue value = parseValue(depth + 1);
                if (object->colIndex.count(key)) fail("duplicate object key");
                object->set(key, std::move(value));
                whitespace();
                if (take('}')) return object;
                expect(',');
            }
        }
        fail("expected value");
    }
};

inline OVal o_json_parse(const std::string& input) {
    return OJsonParser(input).parse();
}

inline OVal o_json_decode(const std::string& input, bool associative = true) {
    (void)associative;
    return OJsonParser(input).parse();
}

inline OArrayPtr o_json_to_array(const std::string& input) {
    OVal value = OJsonParser(input, 52).parse();
    if (auto* array = std::get_if<OArrayPtr>(&value.v)) return *array;
    throw std::runtime_error("JSON to array requires a top-level object or array");
}
)OJSON";
