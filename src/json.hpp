#pragma once

#include <map>
#include <string>
#include <variant>
#include <vector>

namespace o {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

struct JsonValue {
    using Variant = std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject>;
    Variant data;

    JsonValue() : data(nullptr) {}
    JsonValue(std::nullptr_t) : data(nullptr) {}
    JsonValue(bool b) : data(b) {}
    JsonValue(double d) : data(d) {}
    JsonValue(std::string s) : data(std::move(s)) {}
    JsonValue(JsonArray a) : data(std::move(a)) {}
    JsonValue(JsonObject o) : data(std::move(o)) {}

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(data); }
    bool isBool() const { return std::holds_alternative<bool>(data); }
    bool isNumber() const { return std::holds_alternative<double>(data); }
    bool isString() const { return std::holds_alternative<std::string>(data); }
    bool isArray() const { return std::holds_alternative<JsonArray>(data); }
    bool isObject() const { return std::holds_alternative<JsonObject>(data); }

    const std::string& asString() const { return std::get<std::string>(data); }
    const JsonArray& asArray() const { return std::get<JsonArray>(data); }
    const JsonObject& asObject() const { return std::get<JsonObject>(data); }
    double asNumber() const { return std::get<double>(data); }
    bool asBool() const { return std::get<bool>(data); }

    const JsonValue* get(const std::string& key) const {
        if (!isObject()) return nullptr;
        const auto& obj = asObject();
        auto it = obj.find(key);
        return it != obj.end() ? &it->second : nullptr;
    }
};

JsonValue parseJson(const std::string& input);

} // namespace o
