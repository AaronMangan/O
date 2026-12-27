#pragma once

static constexpr const char* ARRAY_RUNTIME = R"OARRAY(
inline OArrayPtr o_array_require(const OArrayPtr& array) {
    if (!array) throw std::runtime_error("Array argument cannot be null");
    return array;
}

inline OArrayPtr o_array_require(const OValue& value) {
    const auto* array = std::get_if<OArrayPtr>(&value);
    if (!array) throw std::runtime_error("Value is not an array");
    return o_array_require(*array);
}

inline OArrayPtr o_array_require(const OVal& value) {
    return o_array_require(value.v);
}

inline OValue o_array_value(const OVal& value) { return value.v; }
inline OValue o_array_value(const OValue& value) { return value; }
template <typename T>
inline OValue o_array_value(const std::optional<T>& value) {
    return value ? OValue(*value) : OValue(nullptr);
}
template <typename T>
inline OValue o_array_value(const T& value) { return OValue(value); }

inline OValue o_compound_number(const OValue& left, const OValue& right, bool add) {
    const auto* li = std::get_if<long long>(&left);
    const auto* lf = std::get_if<double>(&left);
    const auto* ri = std::get_if<long long>(&right);
    const auto* rf = std::get_if<double>(&right);
    if ((!li && !lf) || (!ri && !rf))
        throw std::runtime_error("Compound assignment requires numeric operands");
    if (li && ri) return add ? *li + *ri : *li - *ri;
    double l = li ? static_cast<double>(*li) : *lf;
    double r = ri ? static_cast<double>(*ri) : *rf;
    return add ? l + r : l - r;
}

template <typename T, typename U>
inline T& o_compound_assign(T& target, const U& value, bool add) {
    if constexpr (std::is_same_v<T, std::string>) {
        if (!add) throw std::runtime_error("Compound subtraction requires numeric operands");
        target = o_add(target, value);
    } else if constexpr (std::is_same_v<T, long long> || std::is_same_v<T, double>) {
        OValue result = o_compound_number(OValue(target), o_array_value(value), add);
        if constexpr (std::is_same_v<T, long long>) {
            const auto* integer = std::get_if<long long>(&result);
            if (!integer) throw std::runtime_error("Cannot assign float to integer");
            target = *integer;
        } else {
            target = std::holds_alternative<long long>(result)
                         ? static_cast<double>(std::get<long long>(result))
                         : std::get<double>(result);
        }
    } else if constexpr (std::is_same_v<T, OValue>) {
        target = o_compound_number(target, o_array_value(value), add);
    } else if constexpr (std::is_same_v<T, OVal>) {
        target.v = o_compound_number(target.v, o_array_value(value), add);
    } else {
        throw std::runtime_error("Compound assignment requires numeric operands");
    }
    return target;
}

template <typename K, typename V>
inline OValue o_compound_index(const OArrayPtr& array, const K& key, const V& value, bool add) {
    OValue result = o_compound_number(o_index(array, key).v, o_array_value(value), add);
    return array->set(key, std::move(result));
}

template <typename A>
inline long long o_array_count(const A& source) {
    return o_array_require(o_array_value(source))->count();
}

inline std::string o_array_json_value(const OValue& value,
                                      std::unordered_set<const OArray*>& active,
                                      size_t depth);

template <typename T>
inline std::string o_json_encode(const T& value) {
    std::unordered_set<const OArray*> active;
    return o_array_json_value(o_array_value(value), active, 0);
}

inline OValue o_associated_array_path(const OValue& source, const std::string& path) {
    OValue current = source;
    size_t start = 0;
    while (start <= path.size()) {
        size_t dot = path.find('.', start);
        std::string key = path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (key.empty()) throw std::runtime_error("Associative array key path cannot contain empty segments");
        const auto* array = std::get_if<OArrayPtr>(&current);
        if (!array || !*array) return OValue(nullptr);
        current = (*array)->operator[](key);
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return current;
}

template <typename A>
inline OArrayPtr o_associate_array(const A& source, const std::string& keyPath) {
    auto input = o_array_require(o_array_value(source));
    if (input->jsonObject || !input->colIndex.empty()) {
        throw std::runtime_error("associateArray requires a positional array");
    }
    if (keyPath.empty()) throw std::runtime_error("Associative array key path cannot be empty");
    auto result = std::make_shared<OArray>();
    result->jsonObject = true;
    for (const OValue& item : input->items) {
        OValue keyValue = o_associated_array_path(item, keyPath);
        if (std::holds_alternative<std::nullptr_t>(keyValue)) {
            throw std::runtime_error("Associative array key '" + keyPath + "' is missing or null");
        }
        std::string key;
        if (const auto* text = std::get_if<std::string>(&keyValue)) key = *text;
        else if (const auto* integer = std::get_if<long long>(&keyValue)) key = std::to_string(*integer);
        else if (const auto* floating = std::get_if<double>(&keyValue)) {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << *floating;
            key = stream.str();
        } else if (const auto* boolean = std::get_if<bool>(&keyValue)) key = *boolean ? "true" : "false";
        else throw std::runtime_error("Associative array key '" + keyPath + "' must be a primitive value");
        if (result->colIndex.count(key)) {
            throw std::runtime_error("Duplicate associative array key '" + key + "'");
        }
        result->set(key, item);
    }
    return result;
}

template <typename V, typename A>
inline bool o_array_contains(const V& value, const A& source) {
    OValue needle = o_array_value(value);
    auto array = o_array_require(source);
    for (const auto& item : array->items) {
        if (o_eq(needle, item)) return true;
    }
    return false;
}

inline void o_array_append_range(const OArrayPtr& target, const OArrayPtr& source,
                                 size_t begin, size_t end) {
    auto keys = source->keys();
    for (size_t i = begin; i < end; ++i) {
        if (const auto* key = std::get_if<std::string>(&keys[i])) {
            target->set(*key, source->items[i]);
        } else {
            target->push(source->items[i]);
        }
    }
}

template <typename A, typename B>
inline OArrayPtr o_array_merge(const A& first, const B& second) {
    auto left = o_array_require(first);
    auto right = o_array_require(second);
    auto result = std::make_shared<OArray>();
    o_array_append_range(result, left, 0, left->items.size());
    o_array_append_range(result, right, 0, right->items.size());
    if (result->items.empty()) result->jsonObject = left->jsonObject || right->jsonObject;
    return result;
}

template <typename A>
inline OArrayPtr o_array_split(const A& source, long long index) {
    auto array = o_array_require(source);
    if (index < 0 || static_cast<unsigned long long>(index) > array->items.size())
        throw std::out_of_range("splitArray index out of bounds");
    auto left = std::make_shared<OArray>();
    auto right = std::make_shared<OArray>();
    size_t split = static_cast<size_t>(index);
    o_array_append_range(left, array, 0, split);
    o_array_append_range(right, array, split, array->items.size());
    if (array->jsonObject || !array->colIndex.empty()) {
        if (left->items.empty()) left->jsonObject = true;
        if (right->items.empty()) right->jsonObject = true;
    }
    return o_make_array(left, right);
}

inline std::string o_array_json_value(const OValue& value,
                                      std::unordered_set<const OArray*>& active,
                                      size_t depth) {
    if (std::holds_alternative<std::nullptr_t>(value)) return "null";
    if (const auto* item = std::get_if<long long>(&value)) return std::to_string(*item);
    if (const auto* item = std::get_if<double>(&value)) {
        if (!std::isfinite(*item)) throw std::runtime_error("Cannot encode non-finite number as JSON");
        std::ostringstream stream;
        stream.imbue(std::locale::classic());
        stream << std::setprecision(std::numeric_limits<double>::max_digits10) << *item;
        std::string number = stream.str();
        if (number.find_first_of(".eE") == std::string::npos) number += ".0";
        return number;
    }
    if (const auto* item = std::get_if<bool>(&value)) return *item ? "true" : "false";
    if (const auto* item = std::get_if<std::string>(&value)) return o_json_escape(*item);
    const auto& array = std::get<OArrayPtr>(value);
    if (!array) return "null";
    if (depth >= 128) throw std::runtime_error("JSON nesting exceeds 128 containers");
    if (!active.insert(array.get()).second) throw std::runtime_error("Cannot encode cyclic array as JSON");
    bool object = array->jsonObject || !array->colIndex.empty();
    auto keys = object ? array->keys() : std::vector<OValue>();
    std::unordered_set<std::string> objectKeys;
    std::string result = object ? "{" : "[";
    for (size_t i = 0; i < array->items.size(); ++i) {
        if (i) result += ",";
        if (object) {
            std::string key = o_to_string(keys[i]);
            if (!objectKeys.insert(key).second)
                throw std::runtime_error("Duplicate JSON object key: " + key);
            result += o_json_escape(key) + ":";
        }
        result += o_array_json_value(array->items[i], active, depth + 1);
    }
    active.erase(array.get());
    return result + (object ? "}" : "]");
}

template <typename T>
inline std::string o_array_to_json(const T& value) {
    std::unordered_set<const OArray*> active;
    return o_array_json_value(o_array_value(value), active, 0);
}
)OARRAY";
