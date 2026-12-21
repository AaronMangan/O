#pragma once

// Embedded in generated programs that import Lib.Regex.
static constexpr const char* REGEX_HEADERS = R"OREGEX(
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#include <limits>
)OREGEX";

static constexpr const char* REGEX_RUNTIME = R"OREGEX(
struct ORegexMatchContextDeleter {
    void operator()(pcre2_match_context* value) const {
        if (value) pcre2_match_context_free(value);
    }
};

struct ORegexMatchDataDeleter {
    void operator()(pcre2_match_data* value) const {
        if (value) pcre2_match_data_free(value);
    }
};

struct ORegexCodeDeleter {
    void operator()(pcre2_code* value) const {
        if (value) pcre2_code_free(value);
    }
};

using ORegexCode = std::unique_ptr<pcre2_code, ORegexCodeDeleter>;
using ORegexMatchData = std::unique_ptr<pcre2_match_data, ORegexMatchDataDeleter>;
using ORegexMatchContext = std::unique_ptr<pcre2_match_context, ORegexMatchContextDeleter>;

inline std::string o_regex_error_message(int errorCode) {
    PCRE2_UCHAR buffer[256];
    int length = pcre2_get_error_message(errorCode, buffer, sizeof(buffer));
    if (length < 0) return "PCRE2 error " + std::to_string(errorCode);
    return std::string(reinterpret_cast<const char*>(buffer), static_cast<size_t>(length));
}

inline uint32_t o_regex_options(const std::string& flags) {
    uint32_t options = 0;
    for (char flag : flags) {
        switch (flag) {
        case 'i': options |= PCRE2_CASELESS; break;
        case 'm': options |= PCRE2_MULTILINE; break;
        case 's': options |= PCRE2_DOTALL; break;
        case 'x': options |= PCRE2_EXTENDED; break;
        case 'U': options |= PCRE2_UNGREEDY; break;
        case 'u': options |= PCRE2_UTF | PCRE2_UCP; break;
        case 'A': options |= PCRE2_ANCHORED; break;
        case 'D': options |= PCRE2_DOLLAR_ENDONLY; break;
        case 'J': options |= PCRE2_DUPNAMES; break;
        default:
            throw std::runtime_error(std::string("Unknown regex option: ") + flag);
        }
    }
    return options;
}

inline ORegexCode o_regex_compile(const std::string& pattern, uint32_t options) {
    int errorCode = 0;
    PCRE2_SIZE errorOffset = 0;
    pcre2_code* code = pcre2_compile(
        reinterpret_cast<PCRE2_SPTR>(pattern.data()), pattern.size(), options,
        &errorCode, &errorOffset, nullptr);
    if (!code) {
        throw std::runtime_error("Invalid regular expression at byte " +
                                 std::to_string(errorOffset) + ": " +
                                 o_regex_error_message(errorCode));
    }
    return ORegexCode(code);
}

inline ORegexMatchContext o_regex_make_context() {
    ORegexMatchContext context(pcre2_match_context_create(nullptr));
    if (!context) throw std::runtime_error("Could not allocate regex match context");
    pcre2_set_match_limit(context.get(), 1000000);
    pcre2_set_depth_limit(context.get(), 1000);
    return context;
}

inline ORegexMatchData o_regex_make_match_data(const pcre2_code* code) {
    ORegexMatchData data(pcre2_match_data_create_from_pattern(code, nullptr));
    if (!data) throw std::runtime_error("Could not allocate regex match data");
    return data;
}

inline int o_regex_match(const pcre2_code* code, const std::string& subject,
                         PCRE2_SIZE startOffset, uint32_t options,
                         pcre2_match_data* data, pcre2_match_context* context) {
    int result = pcre2_match(
        code, reinterpret_cast<PCRE2_SPTR>(subject.data()), subject.size(),
        startOffset, options, data, context);
    if (result == PCRE2_ERROR_NOMATCH) return result;
    if (result < 0) {
        throw std::runtime_error("Regular expression match failed: " +
                                 o_regex_error_message(result));
    }
    return result;
}

inline OArrayPtr o_regex_match_record(const pcre2_code* code,
                                      const std::string& subject,
                                      pcre2_match_data* data) {
    PCRE2_SIZE* offsets = pcre2_get_ovector_pointer(data);
    uint32_t captureCount = 0;
    if (pcre2_pattern_info(code, PCRE2_INFO_CAPTURECOUNT, &captureCount) != 0) {
        throw std::runtime_error("Could not read regex capture count");
    }

    auto captures = std::make_shared<OArray>();
    for (uint32_t group = 1; group <= captureCount; ++group) {
        PCRE2_SIZE start = offsets[group * 2];
        PCRE2_SIZE end = offsets[group * 2 + 1];
        if (start == PCRE2_UNSET || end == PCRE2_UNSET) {
            captures->items.emplace_back(nullptr);
        } else {
            captures->items.emplace_back(subject.substr(
                static_cast<size_t>(start), static_cast<size_t>(end - start)));
        }
    }

    uint32_t nameCount = 0;
    uint32_t entrySize = 0;
    PCRE2_SPTR nameTable = nullptr;
    if (pcre2_pattern_info(code, PCRE2_INFO_NAMECOUNT, &nameCount) != 0 ||
        pcre2_pattern_info(code, PCRE2_INFO_NAMEENTRYSIZE, &entrySize) != 0 ||
        pcre2_pattern_info(code, PCRE2_INFO_NAMETABLE, &nameTable) != 0) {
        throw std::runtime_error("Could not read regex capture names");
    }
    for (uint32_t i = 0; i < nameCount; ++i) {
        PCRE2_SPTR entry = nameTable + i * entrySize;
        uint32_t group = (static_cast<uint32_t>(entry[0]) << 8) | entry[1];
        if (group > 0 && group <= captureCount) {
            captures->colIndex[reinterpret_cast<const char*>(entry + 2)] = group - 1;
        }
    }

    auto record = std::make_shared<OArray>();
    record->items.emplace_back(subject.substr(
        static_cast<size_t>(offsets[0]),
        static_cast<size_t>(offsets[1] - offsets[0])));
    record->items.emplace_back(static_cast<long long>(offsets[0]));
    record->items.emplace_back(static_cast<long long>(offsets[1]));
    record->items.emplace_back(captures);
    record->colIndex["text"] = 0;
    record->colIndex["start"] = 1;
    record->colIndex["end"] = 2;
    record->colIndex["captures"] = 3;
    return record;
}

template <typename Callback>
inline void o_regex_each_match(const pcre2_code* code, const std::string& subject,
                               uint32_t options, pcre2_match_data* data,
                               pcre2_match_context* context, Callback callback) {
    PCRE2_SIZE offset = 0;
    uint32_t matchOptions = 0;
    for (;;) {
        int result = o_regex_match(code, subject, offset, matchOptions, data, context);
        if (result == PCRE2_ERROR_NOMATCH) {
            if (matchOptions == 0 || offset >= subject.size()) return;
            ++offset;
            if ((options & PCRE2_UTF) != 0) {
                while (offset < subject.size() &&
                       (static_cast<unsigned char>(subject[static_cast<size_t>(offset)]) & 0xc0) == 0x80) {
                    ++offset;
                }
            }
            matchOptions = 0;
            continue;
        }

        PCRE2_SIZE* offsets = pcre2_get_ovector_pointer(data);
        callback(offsets[0], offsets[1], data);
        if (offsets[1] > offsets[0]) {
            offset = offsets[1];
            matchOptions = 0;
        } else if (offsets[1] < subject.size()) {
            offset = offsets[1];
            matchOptions = PCRE2_NOTEMPTY_ATSTART | PCRE2_ANCHORED;
        } else {
            return;
        }
    }
}

inline bool o_regex_test(const std::string& pattern, const std::string& subject,
                         const std::string& flags) {
    uint32_t options = o_regex_options(flags);
    ORegexCode code = o_regex_compile(pattern, options);
    ORegexMatchData data = o_regex_make_match_data(code.get());
    ORegexMatchContext context = o_regex_make_context();
    int result = o_regex_match(code.get(), subject, 0, PCRE2_ANCHORED,
                               data.get(), context.get());
    if (result == PCRE2_ERROR_NOMATCH) return false;
    PCRE2_SIZE* offsets = pcre2_get_ovector_pointer(data.get());
    return offsets[0] == 0 && offsets[1] == subject.size();
}

inline OArrayPtr o_regex_search(const std::string& pattern,
                                const std::string& subject,
                                const std::string& flags) {
    uint32_t options = o_regex_options(flags);
    ORegexCode code = o_regex_compile(pattern, options);
    ORegexMatchData data = o_regex_make_match_data(code.get());
    ORegexMatchContext context = o_regex_make_context();
    int result = o_regex_match(code.get(), subject, 0, 0, data.get(), context.get());
    if (result == PCRE2_ERROR_NOMATCH) return std::make_shared<OArray>();
    return o_regex_match_record(code.get(), subject, data.get());
}

inline OArrayPtr o_regex_find_all(const std::string& pattern,
                                  const std::string& subject,
                                  const std::string& flags) {
    uint32_t options = o_regex_options(flags);
    ORegexCode code = o_regex_compile(pattern, options);
    ORegexMatchData data = o_regex_make_match_data(code.get());
    ORegexMatchContext context = o_regex_make_context();
    auto matches = std::make_shared<OArray>();
    o_regex_each_match(code.get(), subject, options, data.get(), context.get(),
        [&matches, &code, &subject](PCRE2_SIZE, PCRE2_SIZE, pcre2_match_data* matchData) {
            matches->items.emplace_back(o_regex_match_record(code.get(), subject, matchData));
        });
    return matches;
}

inline std::string o_regex_replace(const std::string& pattern,
                                   const std::string& subject,
                                   const std::string& replacement,
                                   const std::string& flags, bool global) {
    uint32_t options = o_regex_options(flags);
    ORegexCode code = o_regex_compile(pattern, options);
    ORegexMatchData data = o_regex_make_match_data(code.get());
    ORegexMatchContext context = o_regex_make_context();
    uint32_t replaceOptions = PCRE2_SUBSTITUTE_OVERFLOW_LENGTH |
                              PCRE2_SUBSTITUTE_UNSET_EMPTY;
    if (global) replaceOptions |= PCRE2_SUBSTITUTE_GLOBAL;

    PCRE2_SIZE outputLength = subject.size() + 1;
    std::vector<PCRE2_UCHAR> output(static_cast<size_t>(outputLength));
    int result = pcre2_substitute(
        code.get(), reinterpret_cast<PCRE2_SPTR>(subject.data()), subject.size(),
        0, replaceOptions, data.get(), context.get(),
        reinterpret_cast<PCRE2_SPTR>(replacement.data()), replacement.size(),
        output.data(), &outputLength);
    if (result == PCRE2_ERROR_NOMEMORY) {
        if (outputLength == std::numeric_limits<PCRE2_SIZE>::max()) {
            throw std::runtime_error("Regex replacement output is too large");
        }
        output.resize(static_cast<size_t>(outputLength + 1));
        ++outputLength;
        result = pcre2_substitute(
            code.get(), reinterpret_cast<PCRE2_SPTR>(subject.data()), subject.size(),
            0, replaceOptions, data.get(), context.get(),
            reinterpret_cast<PCRE2_SPTR>(replacement.data()), replacement.size(),
            output.data(), &outputLength);
    }
    if (result < 0) {
        throw std::runtime_error("Regular expression replacement failed: " +
                                 o_regex_error_message(result));
    }
    return std::string(reinterpret_cast<const char*>(output.data()),
                       static_cast<size_t>(outputLength));
}

inline OArrayPtr o_regex_split(const std::string& pattern,
                               const std::string& subject,
                               const std::string& flags) {
    uint32_t options = o_regex_options(flags);
    ORegexCode code = o_regex_compile(pattern, options);
    ORegexMatchData data = o_regex_make_match_data(code.get());
    ORegexMatchContext context = o_regex_make_context();
    auto parts = std::make_shared<OArray>();
    size_t previousEnd = 0;
    o_regex_each_match(code.get(), subject, options, data.get(), context.get(),
        [&parts, &subject, &previousEnd](PCRE2_SIZE start, PCRE2_SIZE end,
                                         pcre2_match_data*) {
            parts->items.emplace_back(subject.substr(
                previousEnd, static_cast<size_t>(start) - previousEnd));
            previousEnd = static_cast<size_t>(end);
        });
    parts->items.emplace_back(subject.substr(previousEnd));
    return parts;
}

inline std::string o_regex_escape(const std::string& literal) {
    std::string escaped = "\\Q";
    for (size_t i = 0; i < literal.size();) {
        if (literal.compare(i, 2, "\\E") == 0) {
            escaped += "\\E\\\\E\\Q";
            i += 2;
        } else {
            escaped.push_back(literal[i++]);
        }
    }
    escaped += "\\E";
    return escaped;
}
)OREGEX";
