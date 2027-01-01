#include "codegen.hpp"
#include "array_runtime.hpp"
#include "dates_runtime.hpp"
#include "env_runtime.hpp"
#include "http_runtime.hpp"
#include "json_runtime.hpp"
#include "regex_runtime.hpp"

#include <sstream>
#include <iomanip>
#include <stdexcept>

namespace o {

std::string CodeGenerator::indentStr(int indent) {
    return std::string(static_cast<size_t>(indent) * 4, ' ');
}

std::string CodeGenerator::escapeCppString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string CodeGenerator::mangleNs(const std::string& ns) {
    std::string out;
    for (char c : ns) {
        if (c == '.') out += "__";
        else out.push_back(c);
    }
    return out;
}

std::string CodeGenerator::expandNsAlias(const std::string& name) const {
    auto dot = name.find('.');
    if (dot != std::string::npos) {
        std::string head = name.substr(0, dot);
        auto it = nsAliases_.find(head);
        if (it != nsAliases_.end()) {
            return it->second + name.substr(dot);
        }
    } else {
        auto it = nsAliases_.find(name);
        if (it != nsAliases_.end()) {
            return it->second;
        }
    }
    return name;
}

std::string CodeGenerator::resolveType(const std::string& oType) const {
    bool isNullable = !oType.empty() && oType.back() == '?';
    std::string base = isNullable ? oType.substr(0, oType.size() - 1) : oType;
    std::string cur = expandNsAlias(base);
    std::unordered_set<std::string> seen;
    while (!cur.empty()) {
        auto it = typeAliases_.find(cur);
        if (it == typeAliases_.end()) break;
        if (!seen.insert(cur).second) {
            throw std::runtime_error("Cyclic type alias detected involving '" + cur + "'");
        }
        std::string target = it->second;
        if (!target.empty() && target.back() == '?') {
            isNullable = true;
            target = target.substr(0, target.size() - 1);
        }
        cur = expandNsAlias(target);
    }
    return isNullable ? (cur + "?") : cur;
}

std::string CodeGenerator::mapType(const std::string& rawType) const {
    std::string oType = resolveType(rawType);
    if (oType.empty()) return "auto";
    bool isNullable = oType.back() == '?';
    std::string base = isNullable ? oType.substr(0, oType.size() - 1) : oType;

    if (isNullable) {
        if (base == "array" || base == "object" || classCppNames_.count(base) ||
            ((base == "self" || base == "this") && !currentClass_.empty())) {
            return mapType(base);
        }
        return "std::optional<" + mapType(base) + ">";
    }

    if (base == "int" || base == "integer") return "long long";
    if (base == "float" || base == "double") return "double";
    if (base == "string") return "std::string";
    if (base == "bool" || base == "boolean") return "bool";
    if (base == "array") return "OArrayPtr";
    if ((base == "self" || base == "this") && !currentClass_.empty()) {
        return "std::shared_ptr<" + classCppNames_.at(currentClass_) + ">";
    }
    if (base == "object") return "auto";
    if (base == "void") return "void";
    auto cit = classCppNames_.find(base);
    if (cit != classCppNames_.end()) return "std::shared_ptr<" + cit->second + ">";
    return base;
}

std::string CodeGenerator::mapTypeChecked(const std::string& rawType, int line) const {
    if (rawType.empty()) return "auto";
    std::string oType = resolveType(rawType);
    std::string base = (!oType.empty() && oType.back() == '?') ? oType.substr(0, oType.size() - 1) : oType;
    if (base == "int" || base == "integer" || base == "float" || base == "double" ||
        base == "string" || base == "bool" || base == "boolean" || base == "array" ||
        base == "object" || base == "void" ||
        ((base == "self" || base == "this") && !currentClass_.empty()) ||
        classes_.count(base) || classCppNames_.count(base)) {
        return mapType(oType);
    }
    std::ostringstream err;
    err << "Type error at line " << line << ": unknown type '" << rawType << "'";
    throw std::runtime_error(err.str());
}

std::string CodeGenerator::cppToOType(const std::string& cppType) const {
    if (cppType == "long long" || cppType == "int") return "integer";
    if (cppType == "double" || cppType == "float") return "float";
    if (cppType == "std::string") return "string";
    if (cppType == "bool") return "boolean";
    if (cppType == "OArrayPtr") return "array";
    if (cppType == "void") return "void";
    if (cppType == "std::nullptr_t") return "null";
    if (cppType == "OValue" || cppType == "OVal" || cppType == "auto") return "any";
    const std::string optPrefix = "std::optional<";
    if (cppType.rfind(optPrefix, 0) == 0 && cppType.back() == '>') {
        std::string inner = cppType.substr(optPrefix.size(), cppType.size() - optPrefix.size() - 1);
        return cppToOType(inner) + "?";
    }
    const std::string prefix = "std::shared_ptr<o_cls_";
    if (cppType.rfind(prefix, 0) == 0 && cppType.back() == '>') {
        std::string mangled = cppType.substr(prefix.size(), cppType.size() - prefix.size() - 1);
        std::string dotted;
        for (size_t i = 0; i < mangled.size(); ++i) {
            if (i + 1 < mangled.size() && mangled[i] == '_' && mangled[i + 1] == '_') {
                dotted += ".";
                ++i;
            } else {
                dotted.push_back(mangled[i]);
            }
        }
        return dotted;
    }
    return cppType;
}

std::string CodeGenerator::inferOType(
    const Expr* expr, const std::unordered_map<std::string, std::string>& env) const {
    if (dynamic_cast<const ArrayLitExpr*>(expr)) return "array";
    if (dynamic_cast<const IndexExpr*>(expr)) return "any";
    return cppToOType(inferExprType(expr, env));
}

void CodeGenerator::checkAssignable(const std::string& rawExpected, const std::string& rawActual,
                                    int line, const std::string& context) const {
    std::string expected = resolveType(rawExpected);
    std::string actual = resolveType(rawActual);
    if (expected.empty() || expected == "any" || actual.empty() || actual == "any") return;

    bool expNullable = expected.back() == '?';
    bool actNullable = actual.back() == '?';
    std::string expBase = expNullable ? expected.substr(0, expected.size() - 1) : expected;
    std::string actBase = actNullable ? actual.substr(0, actual.size() - 1) : actual;

    if (!expNullable && actNullable) {
        std::ostringstream err;
        err << "Type error at line " << line << " in " << context
            << ": cannot assign nullable '" << actual
            << "' to non-nullable '" << expected << "'";
        throw std::runtime_error(err.str());
    }

    if (expBase == actBase) return;
    if (classCppNames_.count(expBase) && classCppNames_.count(actBase) &&
        classCppNames_.at(expBase) == classCppNames_.at(actBase)) {
        return;
    }
    if (expBase == "float" && actBase == "integer") return;
    if ((expBase == "self" || expBase == "this") &&
        (actBase == currentClass_ || actBase == "self" || actBase == "this")) {
        return;
    }
    if (expBase == "object" && (classes_.count(actBase) || classCppNames_.count(actBase) || actBase == "null")) return;
    // Allow assigning derived class to base class (polymorphism)
    if (classes_.count(actBase) && classes_.count(expBase)) {
        std::string cur = actBase;
        std::unordered_set<std::string> seen;
        while (!cur.empty() && seen.insert(cur).second) {
            auto cit = classes_.find(cur);
            if (cit == classes_.end() || cit->second->baseClass.empty()) break;
            std::string parent = resolveType(cit->second->baseClass);
            if (parent == expBase ||
                (classCppNames_.count(parent) && classCppNames_.count(expBase) &&
                 classCppNames_.at(parent) == classCppNames_.at(expBase))) {
                return;
            }
            cur = parent;
        }
    }
    if (actual == "null" || expected == "null") return;

    std::ostringstream err;
    err << "Type error at line " << line << " in " << context
        << ": cannot assign value of type '" << actual
        << "' to '" << expected << "'";
    throw std::runtime_error(err.str());
}

std::string CodeGenerator::inferExprType(
    const Expr* expr, const std::unordered_map<std::string, std::string>& env) const {
    if (!expr) return "void";
    if (dynamic_cast<const IntLitExpr*>(expr)) return "long long";
    if (dynamic_cast<const FloatLitExpr*>(expr)) return "double";
    if (dynamic_cast<const BoolLitExpr*>(expr)) return "bool";
    if (dynamic_cast<const StringLitExpr*>(expr)) return "std::string";
    if (dynamic_cast<const InterpStringExpr*>(expr)) return "std::string";
    if (dynamic_cast<const InputExpr*>(expr)) return "std::string";
    if (dynamic_cast<const ArrayLitExpr*>(expr)) return "OArrayPtr";
    if (dynamic_cast<const IndexExpr*>(expr)) return "OValue";
    if (dynamic_cast<const NullLitExpr*>(expr)) return "std::nullptr_t";
    if (auto* match = dynamic_cast<const MatchExpr*>(expr)) return inferMatchType(match, env);
    if (auto* assign = dynamic_cast<const AssignExpr*>(expr)) return inferExprType(assign->target.get(), env);
    if (dynamic_cast<const ThisExpr*>(expr)) {
        return currentClass_.empty() ? "void" : ("std::shared_ptr<" + classCppNames_.at(currentClass_) + ">");
    }
    if (auto* v = dynamic_cast<const VarExpr*>(expr)) {
        auto it = env.find(v->name);
        if (it != env.end()) return it->second;
        return "auto";
    }
    if (auto* m = dynamic_cast<const MemberExpr*>(expr)) {
        if (dynamic_cast<const ThisExpr*>(m->object.get())) {
            auto it = env.find(m->member);
            if (it != env.end()) return it->second;
        }
        return "auto";
    }
    if (auto* n = dynamic_cast<const NewExpr*>(expr)) {
        return "std::shared_ptr<" +
               (classCppNames_.count(resolveType(n->className))
                    ? classCppNames_.at(resolveType(n->className))
                    : ("o_cls_" + n->className)) +
               ">";
    }
    if (auto* c = dynamic_cast<const CallExpr*>(expr)) {
        if (auto* member = dynamic_cast<const MemberExpr*>(c->callee.get())) {
            if ((member->member == "count" || member->member == "length") &&
                inferExprType(member->object.get(), env) == "OArrayPtr") {
                return "long long";
            }
        }
        if (auto* fnVar = dynamic_cast<const VarExpr*>(c->callee.get())) {
            if (fnVar->name == "o_db_connect" || fnVar->name == "o_db_execute" ||
                fnVar->name == "o_db_last_insert_id" ||
                fnVar->name == "o_math_floor" || fnVar->name == "o_math_ceil" ||
                fnVar->name == "o_math_round" || fnVar->name == "o_math_mod" ||
                fnVar->name == "o_math_random" ||
                fnVar->name == "o_file_size" || fnVar->name == "o_http_listen" ||
                fnVar->name == "o_http_port") {
                return "long long";
            }
            if (fnVar->name == "o_file_write" || fnVar->name == "o_file_append" ||
                fnVar->name == "o_file_write_lines" || fnVar->name == "o_file_exists" ||
                fnVar->name == "o_file_delete") {
                return "bool";
            }
            if (fnVar->name == "o_file_read_lines") return "OArrayPtr";
            if (fnVar->name == "o_http_accept" || fnVar->name == "o_http_request") return "OArrayPtr";
            if (fnVar->name == "o_http_close" || fnVar->name == "o_http_respond") return "void";
            if (fnVar->name == "o_json_parse") return "OVal";
            if (fnVar->name == "o_json_decode") return "OVal";
            if (fnVar->name == "o_json_encode") return "std::string";
            if (fnVar->name == "o_associate_array" ||
                fnVar->name == "o_json_to_associated_array") return "OArrayPtr";
            if (fnVar->name == "o_regex_test") return "bool";
            if (fnVar->name == "o_regex_search" || fnVar->name == "o_regex_find_all" ||
                fnVar->name == "o_regex_split") return "OArrayPtr";
            if (fnVar->name == "o_regex_replace" || fnVar->name == "o_regex_escape")
                return "std::string";
            if (fnVar->name == "o_dates_parse" || fnVar->name == "o_dates_validate" ||
                fnVar->name == "o_dates_now" || fnVar->name == "o_dates_component" ||
                fnVar->name == "o_dates_add") return "long long";
            if (fnVar->name == "o_dates_leap") return "bool";
            if (fnVar->name == "o_dates_format") return "std::string";
            if (fnVar->name == "o_env_load") return "OArrayPtr";
            if (fnVar->name == "o_env_get") return "std::string";
            if (fnVar->name == "o_env_has") return "bool";
            if (fnVar->name == "o_env_overwrite") return "void";
            if (fnVar->name == "o_file_read") return "std::string";
            if (fnVar->name == "o_math_sqrt" || fnVar->name == "o_math_pow" ||
                fnVar->name == "o_math_sin" || fnVar->name == "o_math_cos" ||
                fnVar->name == "o_math_tan" || fnVar->name == "o_math_log" ||
                fnVar->name == "o_math_exp") {
                return "double";
            }
            if (fnVar->name == "o_db_close") return "void";
            if (fnVar->name == "o_db_query") return "OArrayPtr";
            if (fnVar->name == "o_db_last_error" || fnVar->name == "o_db_bind") return "std::string";
            auto it = fnReturnTypes_.find(fnVar->name);
            if (it != fnReturnTypes_.end()) return it->second;
        }
        return "auto";
    }
    if (auto* b = dynamic_cast<const BinaryExpr*>(expr)) {
        if (b->op == TokenType::OP_EQ || b->op == TokenType::OP_NEQ ||
            b->op == TokenType::OP_STRICT_EQ || b->op == TokenType::OP_STRICT_NEQ ||
            b->op == TokenType::OP_LT || b->op == TokenType::OP_GT ||
            b->op == TokenType::OP_LTE || b->op == TokenType::OP_GTE ||
            b->op == TokenType::OP_AND || b->op == TokenType::OP_OR) {
            return "bool";
        }
        std::string lt = inferExprType(b->left.get(), env);
        std::string rt = inferExprType(b->right.get(), env);
        if (b->op == TokenType::OP_PLUS && (lt == "std::string" || rt == "std::string")) {
            return "std::string";
        }
        if (lt == "double" || rt == "double") return "double";
        if (lt == "long long" && rt == "long long") return "long long";
        return lt != "auto" ? lt : rt;
    }
    if (auto* t = dynamic_cast<const TernaryExpr*>(expr)) {
        return inferExprType(t->thenExpr.get(), env);
    }
    if (auto* nc = dynamic_cast<const NullCoalesceExpr*>(expr)) {
        return inferExprType(nc->right.get(), env);
    }
    if (dynamic_cast<const NullCheckExpr*>(expr)) {
        return "bool";
    }
    if (auto* cast = dynamic_cast<const CastExpr*>(expr)) {
        if (cast->targetType == "integer") return "long long";
        if (cast->targetType == "float") return "double";
        if (cast->targetType == "string") return "std::string";
        if (cast->targetType == "boolean") return "bool";
        std::ostringstream err;
        err << "Type error at line " << cast->line << ": cannot cast to '"
            << cast->targetType << "' (supported cast types: integer, float, string, boolean)";
        throw std::runtime_error(err.str());
    }
    if (auto* u = dynamic_cast<const UnaryExpr*>(expr)) {
        if (u->op == TokenType::OP_NOT) return "bool";
        return inferExprType(u->operand.get(), env);
    }
    return "auto";
}

std::string CodeGenerator::inferMatchType(
    const MatchExpr* expr, const std::unordered_map<std::string, std::string>& env) const {
    if (expr->isStatement) return "void";
    std::string result;
    auto addType = [&](std::string type) {
        if (type == "void") {
            throw std::runtime_error("Match expression arm must return a value at line " +
                                     std::to_string(expr->line));
        }
        if (type == "auto" || type == "OValue") type = "OVal";
        if (result.empty()) result = type;
        else if (result == type) return;
        else if ((result == "long long" && type == "double") ||
                 (result == "double" && type == "long long")) result = "double";
        else result = "OVal";
    };
    auto visit = [&](auto&& self, const Stmt* stmt,
                     const std::unordered_map<std::string, std::string>& scope) -> void {
        if (auto* block = dynamic_cast<const BlockStmt*>(stmt)) {
            auto local = scope;
            for (const auto& child : block->statements) {
                if (auto* vd = dynamic_cast<const VarDeclStmt*>(child.get())) {
                    local[vd->name] = vd->typeName.empty()
                                          ? inferExprType(vd->initializer.get(), local)
                                          : mapType(vd->typeName);
                } else {
                    self(self, child.get(), local);
                }
            }
        } else if (auto* ret = dynamic_cast<const ReturnStmt*>(stmt)) {
            addType(inferExprType(ret->value.get(), scope));
        } else if (auto* branch = dynamic_cast<const IfStmt*>(stmt)) {
            self(self, branch->thenBranch.get(), scope);
            if (branch->elseBranch) self(self, branch->elseBranch.get(), scope);
        } else if (auto* loop = dynamic_cast<const WhileStmt*>(stmt)) {
            self(self, loop->body.get(), scope);
        } else if (auto* loop = dynamic_cast<const ForEachStmt*>(stmt)) {
            auto local = scope;
            if (!loop->keyName.empty()) local[loop->keyName] = "OValue";
            local[loop->itemName] = loop->itemType.empty() ? "OValue" : mapType(loop->itemType);
            self(self, loop->body.get(), local);
        } else if (auto* tryStmt = dynamic_cast<const TryStmt*>(stmt)) {
            self(self, tryStmt->tryBody.get(), scope);
            if (tryStmt->catchClause) {
                auto local = scope;
                if (!tryStmt->catchClause->name.empty()) {
                    local[tryStmt->catchClause->name] = "std::string";
                }
                self(self, tryStmt->catchClause->body.get(), local);
            }
            if (tryStmt->finallyBody) self(self, tryStmt->finallyBody.get(), scope);
        }
    };
    for (const auto& arm : expr->arms) {
        if (arm.block) {
            std::string prior = result;
            result.clear();
            visit(visit, arm.block.get(), env);
            if (result.empty()) addType("void");
            std::string blockType = result;
            result = prior;
            addType(blockType);
        } else {
            addType(inferExprType(arm.value.get(), env));
        }
    }
    return result;
}

std::string CodeGenerator::inferBlockReturnType(
    const BlockStmt* block, const std::unordered_map<std::string, std::string>& env) const {
    if (!block) return "void";
    std::unordered_map<std::string, std::string> localEnv = env;
    for (const auto& s : block->statements) {
        if (auto* vd = dynamic_cast<const VarDeclStmt*>(s.get())) {
            std::string t = vd->typeName.empty()
                                ? inferExprType(vd->initializer.get(), localEnv)
                                : mapType(vd->typeName);
            localEnv[vd->name] = t;
        } else if (auto* ret = dynamic_cast<const ReturnStmt*>(s.get())) {
            if (ret->value) {
                return inferExprType(ret->value.get(), localEnv);
            }
            return "void";
        } else if (auto* ifs = dynamic_cast<const IfStmt*>(s.get())) {
            if (auto* tb = dynamic_cast<const BlockStmt*>(ifs->thenBranch.get())) {
                std::string t = inferBlockReturnType(tb, localEnv);
                if (t != "void") return t;
            } else if (auto* ret = dynamic_cast<const ReturnStmt*>(ifs->thenBranch.get())) {
                if (ret->value) return inferExprType(ret->value.get(), localEnv);
            }
            if (auto* eb = dynamic_cast<const BlockStmt*>(ifs->elseBranch.get())) {
                std::string t = inferBlockReturnType(eb, localEnv);
                if (t != "void") return t;
            } else if (auto* ret = dynamic_cast<const ReturnStmt*>(ifs->elseBranch.get())) {
                if (ret->value) return inferExprType(ret->value.get(), localEnv);
            }
        } else if (auto* ws = dynamic_cast<const WhileStmt*>(s.get())) {
            if (auto* wb = dynamic_cast<const BlockStmt*>(ws->body.get())) {
                std::string t = inferBlockReturnType(wb, localEnv);
                if (t != "void") return t;
            }
        } else if (auto* blk = dynamic_cast<const BlockStmt*>(s.get())) {
            std::string t = inferBlockReturnType(blk, localEnv);
            if (t != "void") return t;
        } else if (auto* tryStmt = dynamic_cast<const TryStmt*>(s.get())) {
            std::string t = inferBlockReturnType(tryStmt->tryBody.get(), localEnv);
            if (t != "void") return t;
            if (tryStmt->catchClause) {
                auto catchEnv = localEnv;
                if (!tryStmt->catchClause->name.empty()) {
                    catchEnv[tryStmt->catchClause->name] = "std::string";
                }
                t = inferBlockReturnType(tryStmt->catchClause->body.get(), catchEnv);
                if (t != "void") return t;
            }
            if (tryStmt->finallyBody) {
                std::string t = inferBlockReturnType(tryStmt->finallyBody.get(), localEnv);
                if (t != "void") return t;
            }
        }
    }
    return "void";
}

void CodeGenerator::emitPreamble(std::ostringstream& out, bool withDb, bool withHttp,
                                 bool withJson, bool withRegex, bool withEnv, bool withDates) const {
    out << "#include <algorithm>\n"
        << "#include <cerrno>\n"
        << "#include <cctype>\n"
        << "#include <chrono>\n"
        << "#include <cmath>\n"
        << "#include <cstdio>\n"
        << "#include <cstdlib>\n"
        << "#include <cstring>\n"
        << "#include <ctime>\n"
        << "#include <exception>\n"
        << "#include <filesystem>\n"
        << "#include <fstream>\n"
        << "#include <iomanip>\n"
        << "#include <iostream>\n"
        << "#include <limits>\n"
        << "#include <locale>\n"
        << "#include <memory>\n"
        << "#include <optional>\n"
        << "#include <random>\n"
        << "#include <regex>\n"
        << "#include <sstream>\n"
        << "#include <stdexcept>\n"
        << "#include <string>\n"
        << "#include <thread>\n"
        << "#include <type_traits>\n"
        << "#include <unordered_map>\n"
        << "#include <unordered_set>\n"
        << "#include <variant>\n"
        << "#include <vector>\n\n";

    if (withHttp) out << HTTP_HEADERS;
    if (withRegex) out << REGEX_HEADERS;
    if (withDates) out << DATES_HEADERS;
    if (withDb) {
        out << "#ifdef O_HAS_SQLITE\n"
            << "#include <sqlite3.h>\n"
            << "#endif\n"
            << "#ifdef O_HAS_MYSQL\n"
            << "#include <mysql.h>\n"
            << "#endif\n"
            << "#ifdef O_HAS_POSTGRES\n"
            << "#include <libpq-fe.h>\n"
            << "#endif\n\n";
    }

    out << "namespace {\n\n"
        << "struct OArray;\n"
        << "using OArrayPtr = std::shared_ptr<OArray>;\n"
        << "using OValue = std::variant<std::nullptr_t, long long, double, bool, std::string, OArrayPtr>;\n\n"
        << "struct OArray {\n"
        << "    std::vector<OValue> items;\n"
        << "    std::unordered_map<std::string, size_t> colIndex;\n"
        << "    bool jsonObject = false;\n"
        << "    void push(OValue v) { items.push_back(std::move(v)); }\n"
        << "    long long length() const { return static_cast<long long>(items.size()); }\n"
        << "    long long count() const { return length(); }\n"
        << "    OValue& operator[](long long idx) {\n"
        << "        if (idx < 0 || static_cast<size_t>(idx) >= items.size()) {\n"
        << "            throw std::out_of_range(\"Array index out of bounds\");\n"
        << "        }\n"
        << "        return items[static_cast<size_t>(idx)];\n"
        << "    }\n"
        << "    OValue operator[](const std::string& key) const {\n"
        << "        auto it = colIndex.find(key);\n"
        << "        if (it == colIndex.end() || it->second >= items.size()) {\n"
        << "            return OValue(nullptr);\n"
        << "        }\n"
        << "        return items[it->second];\n"
        << "    }\n"
        << "    std::vector<OValue> keys() const {\n"
        << "        std::vector<OValue> result;\n"
        << "        result.reserve(items.size());\n"
        << "        for (size_t i = 0; i < items.size(); ++i) {\n"
        << "            result.emplace_back(static_cast<long long>(i));\n"
        << "        }\n"
        << "        for (const auto& entry : colIndex) {\n"
        << "            if (entry.second < result.size()) result[entry.second] = entry.first;\n"
        << "        }\n"
        << "        return result;\n"
        << "    }\n"
        << "    OValue& set(long long idx, OValue v) {\n"
        << "        if (idx < 0) {\n"
        << "            throw std::out_of_range(\"Array index out of bounds\");\n"
        << "        }\n"
        << "        if (static_cast<size_t>(idx) >= items.size()) {\n"
        << "            items.resize(static_cast<size_t>(idx) + 1, OValue(nullptr));\n"
        << "        }\n"
        << "        items[static_cast<size_t>(idx)] = std::move(v);\n"
        << "        return items[static_cast<size_t>(idx)];\n"
        << "    }\n"
        << "    OValue& set(const std::string& key, OValue v) {\n"
        << "        jsonObject = true;\n"
        << "        auto it = colIndex.find(key);\n"
        << "        if (it != colIndex.end() && it->second < items.size()) {\n"
        << "            items[it->second] = std::move(v);\n"
        << "            return items[it->second];\n"
        << "        }\n"
        << "        colIndex[key] = items.size();\n"
        << "        items.push_back(std::move(v));\n"
        << "        return items.back();\n"
        << "    }\n"
        << "};\n\n"
        << "template <typename T> inline std::string o_array_to_json(const T& value);\n"
        << "inline std::string o_to_string(const std::string& v) { return v; }\n"
        << "inline std::string o_to_string(const char* v) { return v ? std::string(v) : std::string(\"null\"); }\n"
        << "inline std::string o_to_string(bool v) { return v ? \"true\" : \"false\"; }\n"
        << "inline std::string o_to_string(std::nullptr_t) { return \"null\"; }\n"
        << "inline std::string o_to_string(const OValue& v);\n"
        << "inline std::string o_to_string(const OArrayPtr& arr) {\n"
        << "    if (!arr) return \"null\";\n"
        << "    if (arr->jsonObject || !arr->colIndex.empty()) return o_array_to_json(arr);\n"
        << "    std::string out = \"[\";\n"
        << "    for (size_t i = 0; i < arr->items.size(); ++i) {\n"
        << "        if (i > 0) out += \", \";\n"
        << "        out += o_to_string(arr->items[i]);\n"
        << "    }\n"
        << "    out += \"]\";\n"
        << "    return out;\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline std::string o_to_string(const std::optional<T>& v) {\n"
        << "    return v.has_value() ? o_to_string(*v) : \"null\";\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline std::string o_to_string(const std::shared_ptr<T>& v) {\n"
        << "    if (!v) return \"null\";\n"
        << "    std::ostringstream ss; ss << v.get(); return ss.str();\n"
        << "}\n"
        << "template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T> && !std::is_same_v<T, bool>>>\n"
        << "inline std::string o_to_string(T v) {\n"
        << "    std::ostringstream ss; ss << v; return ss.str();\n"
        << "}\n"
        << "inline std::string o_to_string(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) { return o_to_string(val); }, v);\n"
        << "}\n\n"
        << "inline std::string o_json_escape(const std::string& s) {\n"
        << "    std::string out = \"\\\"\";\n"
        << "    for (unsigned char c : s) {\n"
        << "        switch (c) {\n"
        << "            case '\"': out += \"\\\\\\\"\"; break;\n"
        << "            case '\\\\': out += \"\\\\\\\\\"; break;\n"
        << "            case '\\b': out += \"\\\\b\"; break;\n"
        << "            case '\\f': out += \"\\\\f\"; break;\n"
        << "            case '\\n': out += \"\\\\n\"; break;\n"
        << "            case '\\r': out += \"\\\\r\"; break;\n"
        << "            case '\\t': out += \"\\\\t\"; break;\n"
        << "            default:\n"
        << "                if (c < 0x20) {\n"
        << "                    char buf[7];\n"
        << "                    std::snprintf(buf, sizeof(buf), \"\\\\u%04x\", c);\n"
        << "                    out += buf;\n"
        << "                } else {\n"
        << "                    out.push_back(static_cast<char>(c));\n"
        << "                }\n"
        << "                break;\n"
        << "        }\n"
        << "    }\n"
        << "    out.push_back('\"');\n"
        << "    return out;\n"
        << "}\n"
        << "inline std::string o_to_json(const std::string& v) { return o_json_escape(v); }\n"
        << "inline std::string o_to_json(const char* v) { return v ? o_json_escape(std::string(v)) : std::string(\"null\"); }\n"
        << "inline std::string o_to_json(bool v) { return v ? \"true\" : \"false\"; }\n"
        << "inline std::string o_to_json(std::nullptr_t) { return \"null\"; }\n"
        << "inline std::string o_to_json(const OValue& v);\n"
        << "inline std::string o_to_json(const OArrayPtr& arr) {\n"
        << "    if (!arr) return \"null\";\n"
        << "    if (arr->jsonObject || !arr->colIndex.empty()) return o_array_to_json(arr);\n"
        << "    std::string out = \"[\";\n"
        << "    for (size_t i = 0; i < arr->items.size(); ++i) {\n"
        << "        if (i > 0) out += \",\";\n"
        << "        out += o_to_json(arr->items[i]);\n"
        << "    }\n"
        << "    out += \"]\";\n"
        << "    return out;\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline std::string o_to_json(const std::optional<T>& v) {\n"
        << "    return v.has_value() ? o_to_json(*v) : \"null\";\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline std::string o_to_json(const std::shared_ptr<T>& v) {\n"
        << "    return v ? v->o_to_json() : \"null\";\n"
        << "}\n"
        << "template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T> && !std::is_same_v<T, bool>>>\n"
        << "inline std::string o_to_json(T v) {\n"
        << "    std::ostringstream ss; ss << v; return ss.str();\n"
        << "}\n"
        << "inline std::string o_to_json(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) { return o_to_json(val); }, v);\n"
        << "}\n\n"
        << "template <typename... Args>\n"
        << "inline OArrayPtr o_make_array(Args&&... args) {\n"
        << "    auto arr = std::make_shared<OArray>();\n"
        << "    (arr->items.emplace_back(OValue(std::forward<Args>(args))), ...);\n"
        << "    return arr;\n"
        << "}\n\n"
        << "template <typename T>\n"
        << "inline void o_print(const T& v) {\n"
        << "    std::cout << o_to_string(v) << \"\\n\";\n"
        << "}\n\n"
        << "template <typename T>\n"
        << "inline void o_wait(T ms) {\n"
        << "    if (ms > 0) {\n"
        << "        std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(ms)));\n"
        << "    }\n"
        << "}\n\n"
        << "inline std::string o_input() {\n"
        << "    std::string line;\n"
        << "    std::getline(std::cin, line);\n"
        << "    return line;\n"
        << "}\n\n"
        << "template <typename T>\n"
        << "inline std::string o_input(const T& prompt) {\n"
        << "    std::cout << o_to_string(prompt) << std::flush;\n"
        << "    std::string line;\n"
        << "    std::getline(std::cin, line);\n"
        << "    return line;\n"
        << "}\n\n"
        << "template <typename A, typename B>\n"
        << "inline auto o_add(const A& a, const B& b) {\n"
        << "    if constexpr (std::is_same_v<std::decay_t<A>, std::string> || std::is_same_v<std::decay_t<B>, std::string>) {\n"
        << "        return o_to_string(a) + o_to_string(b);\n"
        << "    } else {\n"
        << "        return a + b;\n"
        << "    }\n"
        << "}\n\n"
        << "inline bool o_is_null(std::nullptr_t) { return true; }\n"
        << "template <typename T>\n"
        << "inline bool o_is_null(const std::optional<T>& v) { return !v.has_value(); }\n"
        << "template <typename T>\n"
        << "inline bool o_is_null(const std::shared_ptr<T>& v) { return !v; }\n"
        << "inline bool o_is_null(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) -> bool {\n"
        << "        using V = std::decay_t<decltype(val)>;\n"
        << "        if constexpr (std::is_same_v<V, std::nullptr_t>) return true;\n"
        << "        else if constexpr (std::is_same_v<V, OArrayPtr>) return !val;\n"
        << "        else return false;\n"
        << "    }, v);\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline bool o_is_null(const T&) { return false; }\n\n"
        << "inline bool o_not(std::nullptr_t) { return true; }\n"
        << "template <typename T>\n"
        << "inline bool o_not(const std::optional<T>& v) { return !v.has_value(); }\n"
        << "template <typename T>\n"
        << "inline bool o_not(const std::shared_ptr<T>& v) { return !v; }\n"
        << "inline bool o_not(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) -> bool {\n"
        << "        using V = std::decay_t<decltype(val)>;\n"
        << "        if constexpr (std::is_same_v<V, std::nullptr_t>) return true;\n"
        << "        else if constexpr (std::is_same_v<V, bool>) return !val;\n"
        << "        else if constexpr (std::is_same_v<V, OArrayPtr>) return !val;\n"
        << "        else if constexpr (std::is_same_v<V, std::string>) return val.empty();\n"
        << "        else return !val;\n"
        << "    }, v);\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline bool o_not(const T& v) { return !v; }\n\n"
        << "template <typename A, typename B>\n"
        << "inline bool o_eq(const A& a, const B& b) {\n"
        << "    if constexpr (std::is_same_v<std::decay_t<A>, OValue>) {\n"
        << "        return std::visit([&](const auto& val) { return o_eq(val, b); }, a);\n"
        << "    } else if constexpr (std::is_same_v<std::decay_t<B>, OValue>) {\n"
        << "        return std::visit([&](const auto& val) { return o_eq(a, val); }, b);\n"
        << "    } else if constexpr (std::is_same_v<std::decay_t<A>, std::nullptr_t>) {\n"
        << "        return o_is_null(b);\n"
        << "    } else if constexpr (std::is_same_v<std::decay_t<B>, std::nullptr_t>) {\n"
        << "        return o_is_null(a);\n"
        << "    } else if constexpr (std::is_same_v<std::decay_t<A>, std::decay_t<B>>) {\n"
        << "        return a == b;\n"
        << "    } else if constexpr (std::is_arithmetic_v<std::decay_t<A>> && std::is_arithmetic_v<std::decay_t<B>> &&\n"
        << "                         !std::is_same_v<std::decay_t<A>, bool> && !std::is_same_v<std::decay_t<B>, bool>) {\n"
        << "        return a == b;\n"
        << "    } else {\n"
        << "        return false;\n"
        << "    }\n"
        << "}\n\n"
        << "template <typename A, typename B>\n"
        << "inline bool o_strict_eq(const A& a, const B& b) {\n"
        << "    if constexpr (std::is_same_v<std::decay_t<A>, std::nullptr_t>) {\n"
        << "        return o_is_null(b);\n"
        << "    } else if constexpr (std::is_same_v<std::decay_t<B>, std::nullptr_t>) {\n"
        << "        return o_is_null(a);\n"
        << "    } else if constexpr (std::is_same_v<std::decay_t<A>, std::decay_t<B>>) {\n"
        << "        return a == b;\n"
        << "    } else {\n"
        << "        return false;\n"
        << "    }\n"
        << "}\n\n"
        << "template <typename B>\n"
        << "inline auto o_coalesce(std::nullptr_t, const B& b) { return b; }\n"
        << "template <typename T, typename B>\n"
        << "inline auto o_coalesce(const std::optional<T>& a, const B& b) {\n"
        << "    return a.has_value() ? *a : static_cast<T>(b);\n"
        << "}\n"
        << "template <typename T, typename B>\n"
        << "inline std::shared_ptr<T> o_coalesce(const std::shared_ptr<T>& a, const B& b) {\n"
        << "    return a ? a : b;\n"
        << "}\n"
        << "template <typename A, typename B>\n"
        << "inline A o_coalesce(const A& a, const B&) { return a; }\n\n"
        << "inline long long o_cast_int(long long v) { return v; }\n"
        << "inline long long o_cast_int(double v) { return static_cast<long long>(v); }\n"
        << "inline long long o_cast_int(bool v) { return v ? 1LL : 0LL; }\n"
        << "inline long long o_cast_int(std::nullptr_t) {\n"
        << "    throw std::runtime_error(\"Cannot cast null to integer\");\n"
        << "}\n"
        << "inline long long o_cast_int(const std::string& s) {\n"
        << "    static const std::regex intRe(\"^[+-]?[0-9]+$\");\n"
        << "    if (!std::regex_match(s, intRe)) {\n"
        << "        throw std::runtime_error(\"Cannot cast string '\" + s + \"' to integer: invalid numeric format\");\n"
        << "    }\n"
        << "    return std::stoll(s);\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline long long o_cast_int(const std::optional<T>& v) {\n"
        << "    if (!v.has_value()) throw std::runtime_error(\"Cannot cast null to integer\");\n"
        << "    return o_cast_int(*v);\n"
        << "}\n"
        << "inline long long o_cast_int(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) -> long long {\n"
        << "        using V = std::decay_t<decltype(val)>;\n"
        << "        if constexpr (std::is_same_v<V, long long> || std::is_same_v<V, double> ||\n"
        << "                      std::is_same_v<V, bool> || std::is_same_v<V, std::string> ||\n"
        << "                      std::is_same_v<V, std::nullptr_t>) {\n"
        << "            return o_cast_int(val);\n"
        << "        } else {\n"
        << "            throw std::runtime_error(\"Cannot cast array to integer\");\n"
        << "        }\n"
        << "    }, v);\n"
        << "}\n\n"
        << "inline double o_cast_float(double v) { return v; }\n"
        << "inline double o_cast_float(long long v) { return static_cast<double>(v); }\n"
        << "inline double o_cast_float(bool v) { return v ? 1.0 : 0.0; }\n"
        << "inline double o_cast_float(std::nullptr_t) {\n"
        << "    throw std::runtime_error(\"Cannot cast null to float\");\n"
        << "}\n"
        << "inline double o_cast_float(const std::string& s) {\n"
        << "    static const std::regex floatRe(\"^[+-]?([0-9]+(\\\\.[0-9]+)?|\\\\.[0-9]+)$\");\n"
        << "    if (!std::regex_match(s, floatRe)) {\n"
        << "        throw std::runtime_error(\"Cannot cast string '\" + s + \"' to float: invalid numeric format\");\n"
        << "    }\n"
        << "    return std::stod(s);\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline double o_cast_float(const std::optional<T>& v) {\n"
        << "    if (!v.has_value()) throw std::runtime_error(\"Cannot cast null to float\");\n"
        << "    return o_cast_float(*v);\n"
        << "}\n"
        << "inline double o_cast_float(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) -> double {\n"
        << "        using V = std::decay_t<decltype(val)>;\n"
        << "        if constexpr (std::is_same_v<V, long long> || std::is_same_v<V, double> ||\n"
        << "                      std::is_same_v<V, bool> || std::is_same_v<V, std::string> ||\n"
        << "                      std::is_same_v<V, std::nullptr_t>) {\n"
        << "            return o_cast_float(val);\n"
        << "        } else {\n"
        << "            throw std::runtime_error(\"Cannot cast array to float\");\n"
        << "        }\n"
        << "    }, v);\n"
        << "}\n\n"
        << "template <typename T>\n"
        << "inline std::string o_cast_string(const T& v) { return o_to_string(v); }\n\n"
        << "template <typename T>\n"
        << "inline std::string o_interp_to_string(const T& v);\n"
        << "inline std::string o_interp_to_string(const OArrayPtr& arr) { return o_to_json(arr); }\n"
        << "template <typename T>\n"
        << "inline std::string o_interp_to_string(const std::shared_ptr<T>& v) { return o_to_json(v); }\n"
        << "template <typename T>\n"
        << "inline std::string o_interp_to_string(const std::optional<T>& v) {\n"
        << "    return v.has_value() ? o_interp_to_string(*v) : \"null\";\n"
        << "}\n"
        << "inline std::string o_interp_to_string(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) -> std::string {\n"
        << "        using V = std::decay_t<decltype(val)>;\n"
        << "        if constexpr (std::is_same_v<V, OArrayPtr>) {\n"
        << "            return o_to_json(val);\n"
        << "        } else {\n"
        << "            return o_cast_string(val);\n"
        << "        }\n"
        << "    }, v);\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline std::string o_interp_to_string(const T& v) { return o_cast_string(v); }\n\n"
        << "inline bool o_cast_bool(bool v) { return v; }\n"
        << "inline bool o_cast_bool(long long v) { return v != 0; }\n"
        << "inline bool o_cast_bool(double v) { return v != 0.0; }\n"
        << "inline bool o_cast_bool(std::nullptr_t) { return false; }\n"
        << "inline bool o_cast_bool(const std::string& s) {\n"
        << "    return !s.empty() && s != \"false\" && s != \"0\";\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline bool o_cast_bool(const std::optional<T>& v) {\n"
        << "    return v.has_value() ? o_cast_bool(*v) : false;\n"
        << "}\n"
        << "template <typename T>\n"
        << "inline bool o_cast_bool(const std::shared_ptr<T>& v) {\n"
        << "    return static_cast<bool>(v);\n"
        << "}\n"
        << "inline bool o_cast_bool(const OValue& v) {\n"
        << "    return std::visit([](const auto& val) -> bool { return o_cast_bool(val); }, v);\n"
        << "}\n\n"
        << "inline double o_math_sqrt(double x) { return std::sqrt(x); }\n"
        << "inline double o_math_pow(double a, double b) { return std::pow(a, b); }\n"
        << "inline long long o_math_floor(double x) { return static_cast<long long>(std::floor(x)); }\n"
        << "inline long long o_math_ceil(double x) { return static_cast<long long>(std::ceil(x)); }\n"
        << "inline long long o_math_round(double x) { return static_cast<long long>(std::llround(x)); }\n"
        << "inline double o_math_sin(double x) { return std::sin(x); }\n"
        << "inline double o_math_cos(double x) { return std::cos(x); }\n"
        << "inline double o_math_tan(double x) { return std::tan(x); }\n"
        << "inline double o_math_log(double x) { return std::log(x); }\n"
        << "inline double o_math_exp(double x) { return std::exp(x); }\n"
        << "inline long long o_math_mod(long long a, long long b) { return b == 0 ? 0LL : (a % b); }\n\n"
        << "inline long long o_math_random(long long min, long long max) {\n"
        << "    if (min > max) throw std::invalid_argument(\"random: min must not exceed max\");\n"
        << "    static thread_local std::mt19937_64 engine(std::random_device{}());\n"
        << "    return std::uniform_int_distribution<long long>(min, max)(engine);\n"
        << "}\n\n"
        << "struct OVal {\n"
        << "    OValue v;\n"
        << "    OVal(OValue val) : v(std::move(val)) {}\n"
        << "    operator OValue() const { return v; }\n"
        << "    operator long long() const { return std::holds_alternative<std::nullptr_t>(v) ? 0LL : o_cast_int(v); }\n"
        << "    operator double() const { return std::holds_alternative<std::nullptr_t>(v) ? 0.0 : o_cast_float(v); }\n"
        << "    operator std::string() const { return std::holds_alternative<std::nullptr_t>(v) ? std::string(\"\") : o_cast_string(v); }\n"
        << "    operator bool() const { return o_cast_bool(v); }\n"
        << "    operator OArrayPtr() const {\n"
        << "        if (std::holds_alternative<OArrayPtr>(v)) return std::get<OArrayPtr>(v);\n"
        << "        return std::make_shared<OArray>();\n"
        << "    }\n"
        << "    operator std::optional<long long>() const {\n"
        << "        if (std::holds_alternative<std::nullptr_t>(v)) return std::nullopt;\n"
        << "        return o_cast_int(v);\n"
        << "    }\n"
        << "    operator std::optional<double>() const {\n"
        << "        if (std::holds_alternative<std::nullptr_t>(v)) return std::nullopt;\n"
        << "        return o_cast_float(v);\n"
        << "    }\n"
        << "    operator std::optional<std::string>() const {\n"
        << "        if (std::holds_alternative<std::nullptr_t>(v)) return std::nullopt;\n"
        << "        return o_cast_string(v);\n"
        << "    }\n"
        << "    operator std::optional<bool>() const {\n"
        << "        if (std::holds_alternative<std::nullptr_t>(v)) return std::nullopt;\n"
        << "        return o_cast_bool(v);\n"
        << "    }\n"
        << "};\n"
        << "inline std::string o_to_string(const OVal& x) { return o_to_string(x.v); }\n"
        << "inline std::string o_to_json(const OVal& x) { return o_to_json(x.v); }\n"
        << "inline std::string o_interp_to_string(const OVal& x) { return o_interp_to_string(x.v); }\n"
        << "inline long long o_cast_int(const OVal& x) { return o_cast_int(x.v); }\n"
        << "inline double o_cast_float(const OVal& x) { return o_cast_float(x.v); }\n"
        << "inline std::string o_cast_string(const OVal& x) { return o_cast_string(x.v); }\n"
        << "inline bool o_cast_bool(const OVal& x) { return o_cast_bool(x.v); }\n"
        << "inline bool o_is_null(const OVal& x) { return o_is_null(x.v); }\n"
        << "inline bool o_not(const OVal& x) { return o_not(x.v); }\n"
        << "template <typename A, typename B>\n"
        << "inline bool o_match_eq(const A& a, const B& b) {\n"
        << "    if constexpr (std::is_same_v<std::decay_t<A>, OVal>) return o_match_eq(a.v, b);\n"
        << "    else if constexpr (std::is_same_v<std::decay_t<B>, OVal>) return o_match_eq(a, b.v);\n"
        << "    else return o_eq(a, b);\n"
        << "}\n"
        << "inline OVal o_index(const OArrayPtr& arr, long long idx) {\n"
        << "    if (!arr) throw std::runtime_error(\"Cannot index null array\");\n"
        << "    return OVal((*arr)[idx]);\n"
        << "}\n"
        << "inline OVal o_index(const OArrayPtr& arr, const std::string& key) {\n"
        << "    if (!arr) throw std::runtime_error(\"Cannot index null array\");\n"
        << "    return OVal((*arr)[key]);\n"
        << "}\n"
        << "inline OVal o_index(const OValue& val, long long idx) {\n"
        << "    if (!std::holds_alternative<OArrayPtr>(val)) throw std::runtime_error(\"Value is not an array\");\n"
        << "    return o_index(std::get<OArrayPtr>(val), idx);\n"
        << "}\n"
        << "inline OVal o_index(const OValue& val, const std::string& key) {\n"
        << "    if (!std::holds_alternative<OArrayPtr>(val)) throw std::runtime_error(\"Value is not an array\");\n"
        << "    return o_index(std::get<OArrayPtr>(val), key);\n"
        << "}\n"
        << "inline OVal o_index(const OVal& x, long long idx) { return o_index(x.v, idx); }\n"
        << "inline OVal o_index(const OVal& x, const std::string& key) { return o_index(x.v, key); }\n"
        << ARRAY_RUNTIME
        << "template <typename T>\n"
        << "inline std::optional<T> o_to_optional(std::nullptr_t) { return std::nullopt; }\n"
        << "template <typename T>\n"
        << "inline std::optional<T> o_to_optional(const std::optional<T>& v) { return v; }\n"
        << "template <typename T>\n"
        << "inline std::optional<T> o_to_optional(const OVal& x) {\n"
        << "    if (std::holds_alternative<std::nullptr_t>(x.v)) return std::nullopt;\n"
        << "    if constexpr (std::is_same_v<T, long long>) return o_cast_int(x.v);\n"
        << "    else if constexpr (std::is_same_v<T, double>) return o_cast_float(x.v);\n"
        << "    else if constexpr (std::is_same_v<T, std::string>) return o_cast_string(x.v);\n"
        << "    else if constexpr (std::is_same_v<T, bool>) return o_cast_bool(x.v);\n"
        << "    else return std::nullopt;\n"
        << "}\n"
        << "template <typename T, typename U>\n"
        << "inline std::optional<T> o_to_optional(const U& v) { return std::optional<T>(static_cast<T>(v)); }\n\n"
        << "inline std::string o_file_read(const std::string& path) {\n"
        << "    std::ifstream in(path, std::ios::binary);\n"
        << "    if (!in) throw std::runtime_error(\"Could not open file for reading: \" + path);\n"
        << "    std::ostringstream ss;\n"
        << "    ss << in.rdbuf();\n"
        << "    return ss.str();\n"
        << "}\n"
        << "inline bool o_file_write(const std::string& path, const std::string& content) {\n"
        << "    std::ofstream out(path, std::ios::binary | std::ios::trunc);\n"
        << "    if (!out) return false;\n"
        << "    out << content;\n"
        << "    out.close();\n"
        << "    return out.good();\n"
        << "}\n"
        << "inline bool o_file_append(const std::string& path, const std::string& content) {\n"
        << "    std::ofstream out(path, std::ios::binary | std::ios::app);\n"
        << "    if (!out) return false;\n"
        << "    out << content;\n"
        << "    out.close();\n"
        << "    return out.good();\n"
        << "}\n"
        << "inline OArrayPtr o_file_read_lines(const std::string& path) {\n"
        << "    std::ifstream in(path);\n"
        << "    if (!in) throw std::runtime_error(\"Could not open file for reading: \" + path);\n"
        << "    auto lines = std::make_shared<OArray>();\n"
        << "    std::string line;\n"
        << "    while (std::getline(in, line)) {\n"
        << "        if (!line.empty() && line.back() == '\\r') line.pop_back();\n"
        << "        lines->items.emplace_back(line);\n"
        << "    }\n"
        << "    return lines;\n"
        << "}\n"
        << "inline bool o_file_write_lines(const std::string& path, const OArrayPtr& lines) {\n"
        << "    std::ofstream out(path, std::ios::binary | std::ios::trunc);\n"
        << "    if (!out) return false;\n"
        << "    if (lines) {\n"
        << "        for (size_t i = 0; i < lines->items.size(); ++i) {\n"
        << "            out << o_to_string(lines->items[i]) << \"\\n\";\n"
        << "        }\n"
        << "    }\n"
        << "    out.close();\n"
        << "    return out.good();\n"
        << "}\n"
        << "inline bool o_file_exists(const std::string& path) {\n"
        << "    std::error_code ec;\n"
        << "    return std::filesystem::exists(path, ec);\n"
        << "}\n"
        << "inline bool o_file_delete(const std::string& path) {\n"
        << "    std::error_code ec;\n"
        << "    return std::filesystem::remove(path, ec);\n"
        << "}\n"
        << "inline long long o_file_size(const std::string& path) {\n"
        << "    std::error_code ec;\n"
        << "    auto sz = std::filesystem::file_size(path, ec);\n"
        << "    return ec ? -1LL : static_cast<long long>(sz);\n"
        << "}\n\n"
        << "struct o_cls_Date {\n"
        << "    long long epoch = 0;\n"
        << "    o_cls_Date() {\n"
        << "        epoch = static_cast<long long>(std::time(nullptr));\n"
        << "    }\n"
        << "    explicit o_cls_Date(const std::string& s) {\n"
        << "        if (s.empty()) { epoch = 0; return; }\n"
        << "        std::tm tm{};\n"
        << "        tm.tm_isdst = -1;\n"
        << "        int y = 0, m = 1, d = 1, H = 0, M = 0, S = 0;\n"
        << "        if (std::sscanf(s.c_str(), \"%d-%d-%d %d:%d:%d\", &y, &m, &d, &H, &M, &S) >= 3 ||\n"
        << "            std::sscanf(s.c_str(), \"%d-%d-%dT%d:%d:%d\", &y, &m, &d, &H, &M, &S) >= 3) {\n"
        << "            tm.tm_year = y - 1900; tm.tm_mon = m - 1; tm.tm_mday = d;\n"
        << "            tm.tm_hour = H; tm.tm_min = M; tm.tm_sec = S;\n"
        << "            epoch = static_cast<long long>(std::mktime(&tm));\n"
        << "        } else {\n"
        << "            epoch = 0;\n"
        << "        }\n"
        << "    }\n"
        << "    long long timestamp() const { return epoch; }\n"
        << "    std::string toString() const {\n"
        << "        std::time_t t = static_cast<std::time_t>(epoch);\n"
        << "        std::tm* lt = std::localtime(&t);\n"
        << "        char buf[32];\n"
        << "        if (!lt) return \"\";\n"
        << "        std::snprintf(buf, sizeof(buf), \"%04d-%02d-%02d %02d:%02d:%02d\",\n"
        << "                      lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday,\n"
        << "                      lt->tm_hour, lt->tm_min, lt->tm_sec);\n"
        << "        return std::string(buf);\n"
        << "    }\n"
        << "    std::string o_to_json() const { return o_json_escape(toString()); }\n"
        << "};\n"
        << "inline bool operator<(const std::shared_ptr<o_cls_Date>& a, const std::shared_ptr<o_cls_Date>& b) {\n"
        << "    return (a ? a->epoch : 0LL) < (b ? b->epoch : 0LL);\n"
        << "}\n"
        << "inline bool operator>(const std::shared_ptr<o_cls_Date>& a, const std::shared_ptr<o_cls_Date>& b) {\n"
        << "    return (a ? a->epoch : 0LL) > (b ? b->epoch : 0LL);\n"
        << "}\n"
        << "inline bool operator<=(const std::shared_ptr<o_cls_Date>& a, const std::shared_ptr<o_cls_Date>& b) {\n"
        << "    return (a ? a->epoch : 0LL) <= (b ? b->epoch : 0LL);\n"
        << "}\n"
        << "inline bool operator>=(const std::shared_ptr<o_cls_Date>& a, const std::shared_ptr<o_cls_Date>& b) {\n"
        << "    return (a ? a->epoch : 0LL) >= (b ? b->epoch : 0LL);\n"
        << "}\n\n";

    if (withDb) {
        out << "struct ODbConn {\n"
            << "    std::string driver;\n"
            << "    std::string lastError;\n"
            << "    long long lastInsertId = 0;\n"
            << "#ifdef O_HAS_SQLITE\n"
            << "    sqlite3* sqlite = nullptr;\n"
            << "#endif\n"
            << "#ifdef O_HAS_MYSQL\n"
            << "    MYSQL* mysql = nullptr;\n"
            << "#endif\n"
            << "#ifdef O_HAS_POSTGRES\n"
            << "    PGconn* pg = nullptr;\n"
            << "#endif\n"
            << "};\n\n"
            << "inline std::unordered_map<long long, ODbConn>& o_db_registry() {\n"
            << "    static std::unordered_map<long long, ODbConn> reg;\n"
            << "    return reg;\n"
            << "}\n"
            << "inline std::string& o_db_global_error() {\n"
            << "    static std::string err;\n"
            << "    return err;\n"
            << "}\n"
            << "inline long long& o_db_next_id() {\n"
            << "    static long long nextId = 1;\n"
            << "    return nextId;\n"
            << "}\n\n"
            << "inline std::string o_sql_escape_val(const OValue& v) {\n"
            << "    return std::visit([](const auto& val) -> std::string {\n"
            << "        using V = std::decay_t<decltype(val)>;\n"
            << "        if constexpr (std::is_same_v<V, std::nullptr_t>) return \"NULL\";\n"
            << "        else if constexpr (std::is_same_v<V, bool>) return val ? \"1\" : \"0\";\n"
            << "        else if constexpr (std::is_same_v<V, long long>) return std::to_string(val);\n"
            << "        else if constexpr (std::is_same_v<V, double>) { std::ostringstream ss; ss << val; return ss.str(); }\n"
            << "        else if constexpr (std::is_same_v<V, std::string>) {\n"
            << "            std::string out = \"'\";\n"
            << "            for (char c : val) {\n"
            << "                if (c == '\\'') out += \"''\";\n"
            << "                else if (c == '\\\\') out += \"\\\\\\\\\";\n"
            << "                else if (c == '\\0') out += \"\\\\0\";\n"
            << "                else out.push_back(c);\n"
            << "            }\n"
            << "            out.push_back('\\'');\n"
            << "            return out;\n"
            << "        } else {\n"
            << "            return \"NULL\";\n"
            << "        }\n"
            << "    }, v);\n"
            << "}\n\n"
            << "inline std::string o_db_bind(const std::string& sql, const OArrayPtr& params) {\n"
            << "    if (!params) return sql;\n"
            << "    std::string out;\n"
            << "    size_t pIdx = 0;\n"
            << "    bool inSingle = false, inDouble = false;\n"
            << "    for (size_t i = 0; i < sql.size(); ++i) {\n"
            << "        char c = sql[i];\n"
            << "        if (c == '\\'' && !inDouble) { inSingle = !inSingle; out.push_back(c); }\n"
            << "        else if (c == '\"' && !inSingle) { inDouble = !inDouble; out.push_back(c); }\n"
            << "        else if (c == '?' && !inSingle && !inDouble && pIdx < params->items.size()) {\n"
            << "            out += o_sql_escape_val(params->items[pIdx++]);\n"
            << "        } else { out.push_back(c); }\n"
            << "    }\n"
            << "    return out;\n"
            << "}\n\n"
            << "inline long long o_db_connect(const std::string& driver, const std::string& host,\n"
            << "                              long long port, const std::string& database,\n"
            << "                              const std::string& user, const std::string& password) {\n"
            << "    ODbConn conn;\n"
            << "    conn.driver = driver;\n"
            << "    if (driver == \"sqlite\" || driver == \"sqlite3\") {\n"
            << "#ifdef O_HAS_SQLITE\n"
            << "        if (sqlite3_open(database.c_str(), &conn.sqlite) != SQLITE_OK) {\n"
            << "            o_db_global_error() = conn.sqlite ? sqlite3_errmsg(conn.sqlite) : \"Failed to open SQLite\";\n"
            << "            if (conn.sqlite) sqlite3_close(conn.sqlite);\n"
            << "            return -1;\n"
            << "        }\n"
            << "#else\n"
            << "        (void)host; (void)port; (void)database; (void)user; (void)password;\n"
            << "        o_db_global_error() = \"SQLite support not linked (compile with -lsqlite3)\";\n"
            << "        return -1;\n"
            << "#endif\n"
            << "    } else if (driver == \"mysql\") {\n"
            << "#ifdef O_HAS_MYSQL\n"
            << "        conn.mysql = mysql_init(nullptr);\n"
            << "        if (!conn.mysql) { o_db_global_error() = \"mysql_init failed\"; return -1; }\n"
            << "        unsigned int p = port > 0 ? static_cast<unsigned int>(port) : 3306U;\n"
            << "        if (!mysql_real_connect(conn.mysql, host.c_str(), user.c_str(), password.c_str(),\n"
            << "                                database.empty() ? nullptr : database.c_str(), p, nullptr, 0)) {\n"
            << "            o_db_global_error() = mysql_error(conn.mysql);\n"
            << "            mysql_close(conn.mysql);\n"
            << "            return -1;\n"
            << "        }\n"
            << "#else\n"
            << "        (void)host; (void)port; (void)database; (void)user; (void)password;\n"
            << "        o_db_global_error() = \"MySQL client library not found (install mysql-client: brew install mysql-client)\";\n"
            << "        return -1;\n"
            << "#endif\n"
            << "    } else if (driver == \"postgres\" || driver == \"postgresql\") {\n"
            << "#ifdef O_HAS_POSTGRES\n"
            << "        std::ostringstream cs;\n"
            << "        cs << \"host=\" << host << \" port=\" << (port > 0 ? port : 5432)\n"
            << "           << \" dbname=\" << database << \" user=\" << user << \" password=\" << password;\n"
            << "        conn.pg = PQconnectdb(cs.str().c_str());\n"
            << "        if (PQstatus(conn.pg) != CONNECTION_OK) {\n"
            << "            o_db_global_error() = PQerrorMessage(conn.pg);\n"
            << "            PQfinish(conn.pg);\n"
            << "            return -1;\n"
            << "        }\n"
            << "#else\n"
            << "        (void)host; (void)port; (void)database; (void)user; (void)password;\n"
            << "        o_db_global_error() = \"PostgreSQL client library not found (install libpq: brew install libpq)\";\n"
            << "        return -1;\n"
            << "#endif\n"
            << "    } else {\n"
            << "        o_db_global_error() = \"Unsupported SQL driver: \" + driver;\n"
            << "        return -1;\n"
            << "    }\n"
            << "    long long id = o_db_next_id()++;\n"
            << "    o_db_registry()[id] = std::move(conn);\n"
            << "    return id;\n"
            << "}\n\n"
            << "inline void o_db_close(long long handle) {\n"
            << "    auto it = o_db_registry().find(handle);\n"
            << "    if (it == o_db_registry().end()) return;\n"
            << "#ifdef O_HAS_SQLITE\n"
            << "    if (it->second.sqlite) { sqlite3_close(it->second.sqlite); it->second.sqlite = nullptr; }\n"
            << "#endif\n"
            << "#ifdef O_HAS_MYSQL\n"
            << "    if (it->second.mysql) { mysql_close(it->second.mysql); it->second.mysql = nullptr; }\n"
            << "#endif\n"
            << "#ifdef O_HAS_POSTGRES\n"
            << "    if (it->second.pg) { PQfinish(it->second.pg); it->second.pg = nullptr; }\n"
            << "#endif\n"
            << "    o_db_registry().erase(it);\n"
            << "}\n\n"
            << "inline long long o_db_execute(long long handle, const std::string& sql) {\n"
            << "    auto it = o_db_registry().find(handle);\n"
            << "    if (it == o_db_registry().end()) throw std::runtime_error(\"Database not connected\");\n"
            << "    ODbConn& conn = it->second;\n"
            << "    if (conn.driver == \"sqlite\" || conn.driver == \"sqlite3\") {\n"
            << "#ifdef O_HAS_SQLITE\n"
            << "        char* errMsg = nullptr;\n"
            << "        if (sqlite3_exec(conn.sqlite, sql.c_str(), nullptr, nullptr, &errMsg) != SQLITE_OK) {\n"
            << "            conn.lastError = errMsg ? errMsg : \"SQLite error\";\n"
            << "            if (errMsg) sqlite3_free(errMsg);\n"
            << "            o_db_global_error() = conn.lastError;\n"
            << "            throw std::runtime_error(conn.lastError);\n"
            << "        }\n"
            << "        conn.lastInsertId = sqlite3_last_insert_rowid(conn.sqlite);\n"
            << "        return static_cast<long long>(sqlite3_changes(conn.sqlite));\n"
            << "#endif\n"
            << "    } else if (conn.driver == \"mysql\") {\n"
            << "#ifdef O_HAS_MYSQL\n"
            << "        if (mysql_query(conn.mysql, sql.c_str()) != 0) {\n"
            << "            conn.lastError = mysql_error(conn.mysql);\n"
            << "            o_db_global_error() = conn.lastError;\n"
            << "            throw std::runtime_error(conn.lastError);\n"
            << "        }\n"
            << "        conn.lastInsertId = static_cast<long long>(mysql_insert_id(conn.mysql));\n"
            << "        return static_cast<long long>(mysql_affected_rows(conn.mysql));\n"
            << "#endif\n"
            << "    } else if (conn.driver == \"postgres\" || conn.driver == \"postgresql\") {\n"
            << "#ifdef O_HAS_POSTGRES\n"
            << "        PGresult* res = PQexec(conn.pg, sql.c_str());\n"
            << "        if (PQresultStatus(res) != PGRES_COMMAND_OK && PQresultStatus(res) != PGRES_TUPLES_OK) {\n"
            << "            conn.lastError = PQerrorMessage(conn.pg);\n"
            << "            PQclear(res);\n"
            << "            o_db_global_error() = conn.lastError;\n"
            << "            throw std::runtime_error(conn.lastError);\n"
            << "        }\n"
            << "        const char* tuples = PQcmdTuples(res);\n"
            << "        long long affected = (tuples && *tuples) ? std::stoll(tuples) : 0LL;\n"
            << "        PQclear(res);\n"
            << "        return affected;\n"
            << "#endif\n"
            << "    }\n"
            << "    (void)sql;\n"
            << "    return 0LL;\n"
            << "}\n\n"
            << "inline OArrayPtr o_db_query(long long handle, const std::string& sql) {\n"
            << "    auto it = o_db_registry().find(handle);\n"
            << "    if (it == o_db_registry().end()) throw std::runtime_error(\"Database not connected\");\n"
            << "    ODbConn& conn = it->second;\n"
            << "    auto rows = std::make_shared<OArray>();\n"
            << "    if (conn.driver == \"sqlite\" || conn.driver == \"sqlite3\") {\n"
            << "#ifdef O_HAS_SQLITE\n"
            << "        sqlite3_stmt* stmt = nullptr;\n"
            << "        if (sqlite3_prepare_v2(conn.sqlite, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {\n"
            << "            conn.lastError = sqlite3_errmsg(conn.sqlite);\n"
            << "            o_db_global_error() = conn.lastError;\n"
            << "            throw std::runtime_error(conn.lastError);\n"
            << "        }\n"
            << "        int cols = sqlite3_column_count(stmt);\n"
            << "        while (sqlite3_step(stmt) == SQLITE_ROW) {\n"
            << "            auto row = std::make_shared<OArray>();\n"
            << "            for (int c = 0; c < cols; ++c) {\n"
            << "                const char* cname = sqlite3_column_name(stmt, c);\n"
            << "                if (cname) row->colIndex[cname] = static_cast<size_t>(c);\n"
            << "                int t = sqlite3_column_type(stmt, c);\n"
            << "                if (t == SQLITE_NULL) row->items.emplace_back(nullptr);\n"
            << "                else if (t == SQLITE_INTEGER) row->items.emplace_back(static_cast<long long>(sqlite3_column_int64(stmt, c)));\n"
            << "                else if (t == SQLITE_FLOAT) row->items.emplace_back(sqlite3_column_double(stmt, c));\n"
            << "                else {\n"
            << "                    const unsigned char* txt = sqlite3_column_text(stmt, c);\n"
            << "                    row->items.emplace_back(txt ? std::string(reinterpret_cast<const char*>(txt)) : std::string(\"\"));\n"
            << "                }\n"
            << "            }\n"
            << "            rows->items.emplace_back(row);\n"
            << "        }\n"
            << "        sqlite3_finalize(stmt);\n"
            << "#endif\n"
            << "    } else if (conn.driver == \"mysql\") {\n"
            << "#ifdef O_HAS_MYSQL\n"
            << "        if (mysql_query(conn.mysql, sql.c_str()) != 0) {\n"
            << "            conn.lastError = mysql_error(conn.mysql);\n"
            << "            o_db_global_error() = conn.lastError;\n"
            << "            throw std::runtime_error(conn.lastError);\n"
            << "        }\n"
            << "        MYSQL_RES* res = mysql_store_result(conn.mysql);\n"
            << "        if (res) {\n"
            << "            unsigned int cols = mysql_num_fields(res);\n"
            << "            MYSQL_FIELD* fields = mysql_fetch_fields(res);\n"
            << "            MYSQL_ROW mrow;\n"
            << "            while ((mrow = mysql_fetch_row(res))) {\n"
            << "                unsigned long* lens = mysql_fetch_lengths(res);\n"
            << "                auto row = std::make_shared<OArray>();\n"
            << "                for (unsigned int c = 0; c < cols; ++c) {\n"
            << "                    if (fields && fields[c].name) row->colIndex[fields[c].name] = static_cast<size_t>(c);\n"
            << "                    if (!mrow[c]) row->items.emplace_back(nullptr);\n"
            << "                    else row->items.emplace_back(std::string(mrow[c], lens[c]));\n"
            << "                }\n"
            << "                rows->items.emplace_back(row);\n"
            << "            }\n"
            << "            mysql_free_result(res);\n"
            << "        }\n"
            << "#endif\n"
            << "    } else if (conn.driver == \"postgres\" || conn.driver == \"postgresql\") {\n"
            << "#ifdef O_HAS_POSTGRES\n"
            << "        PGresult* res = PQexec(conn.pg, sql.c_str());\n"
            << "        if (PQresultStatus(res) != PGRES_TUPLES_OK) {\n"
            << "            conn.lastError = PQerrorMessage(conn.pg);\n"
            << "            PQclear(res);\n"
            << "            o_db_global_error() = conn.lastError;\n"
            << "            throw std::runtime_error(conn.lastError);\n"
            << "        }\n"
            << "        int nRows = PQntuples(res);\n"
            << "        int nCols = PQnfields(res);\n"
            << "        for (int r = 0; r < nRows; ++r) {\n"
            << "            auto row = std::make_shared<OArray>();\n"
            << "            for (int c = 0; c < nCols; ++c) {\n"
            << "                const char* cname = PQfname(res, c);\n"
            << "                if (cname) row->colIndex[cname] = static_cast<size_t>(c);\n"
            << "                if (PQgetisnull(res, r, c)) row->items.emplace_back(nullptr);\n"
            << "                else row->items.emplace_back(std::string(PQgetvalue(res, r, c)));\n"
            << "            }\n"
            << "            rows->items.emplace_back(row);\n"
            << "        }\n"
            << "        PQclear(res);\n"
            << "#endif\n"
            << "    }\n"
            << "    (void)sql;\n"
            << "    return rows;\n"
            << "}\n\n"
            << "inline long long o_db_last_insert_id(long long handle) {\n"
            << "    auto it = o_db_registry().find(handle);\n"
            << "    return (it != o_db_registry().end()) ? it->second.lastInsertId : 0LL;\n"
            << "}\n\n"
            << "inline std::string o_db_last_error(long long handle) {\n"
            << "    auto it = o_db_registry().find(handle);\n"
            << "    if (it != o_db_registry().end() && !it->second.lastError.empty()) {\n"
            << "        return it->second.lastError;\n"
            << "    }\n"
            << "    return o_db_global_error();\n"
            << "}\n\n";
    }

    if (withHttp) out << HTTP_RUNTIME;
    if (withJson) out << JSON_RUNTIME;
    if (withRegex) out << REGEX_RUNTIME;
    if (withEnv) out << ENV_RUNTIME;
    if (withDates) out << DATES_RUNTIME;
    out << "} // namespace\n\n";
}

void CodeGenerator::emitClassForwardDecls(std::ostringstream& out, const Program& program) const {
    for (const auto& cls : program.classes) {
        std::string key = cls.ns.empty() ? cls.name : (cls.ns + "." + cls.name);
        out << "struct " << classCppNames_.at(key) << ";\n";
    }
    if (!program.classes.empty()) out << "\n";
}

std::string CodeGenerator::emitParamDefault(const Param& param, int line) const {
    if (!param.defaultValue) return "";
    std::string type = param.typeName.empty() ? "string" : resolveType(param.typeName);
    if (type == "object")
        throw std::runtime_error("Default values are not supported for object parameters at line " +
                                 std::to_string(line));
    const Expr* value = param.defaultValue.get();
    if (dynamic_cast<const NullLitExpr*>(value)) {
        std::string cppType = mapTypeChecked(type, line);
        if (cppType.rfind("std::optional<", 0) == 0) return " = std::nullopt";
        if (cppType == "OArrayPtr" || cppType.rfind("std::shared_ptr<", 0) == 0) return " = nullptr";
        throw std::runtime_error("Null default requires a nullable parameter at line " +
                                 std::to_string(line));
    }
    checkAssignable(type, inferOType(value, {}), line, "default for parameter '" + param.name + "'");
    std::string prefix;
    if (auto* unary = dynamic_cast<const UnaryExpr*>(value)) {
        prefix = "-";
        value = unary->operand.get();
    }
    if (auto* integer = dynamic_cast<const IntLitExpr*>(value))
        return " = " + prefix + std::to_string(integer->value) + "LL";
    if (auto* number = dynamic_cast<const FloatLitExpr*>(value)) {
        std::ostringstream stream;
        stream << std::setprecision(17) << number->value;
        std::string result = stream.str();
        if (result.find_first_of(".eE") == std::string::npos) result += ".0";
        return " = " + prefix + result;
    }
    if (auto* boolean = dynamic_cast<const BoolLitExpr*>(value))
        return boolean->value ? " = true" : " = false";
    if (auto* string = dynamic_cast<const StringLitExpr*>(value))
        return " = std::string(\"" + escapeCppString(string->value) + "\")";
    throw std::runtime_error("Unsupported default parameter value at line " + std::to_string(line));
}

void CodeGenerator::emitFunctionDecl(std::ostringstream& out, const FunctionDecl& fn) const {
    std::string key = fn.ns.empty() ? fn.name : (fn.ns + "." + fn.name);
    std::string retType = fnReturnTypes_.at(key);
    std::vector<std::string> tplParams;
    for (size_t i = 0; i < fn.params.size(); ++i) {
        if (fn.params[i].typeName == "object") {
            tplParams.push_back("typename O_T" + std::to_string(i));
        }
    }
    if (!tplParams.empty()) {
        out << "template <";
        for (size_t i = 0; i < tplParams.size(); ++i) {
            if (i > 0) out << ", ";
            out << tplParams[i];
        }
        out << ">\n";
    }
    out << retType << " " << fnCppNames_.at(key) << "(";
    for (size_t i = 0; i < fn.params.size(); ++i) {
        if (i > 0) out << ", ";
        std::string pt;
        if (fn.params[i].typeName == "object") {
            pt = "O_T" + std::to_string(i);
        } else {
            pt = fn.params[i].typeName.empty() ? "std::string" : mapType(fn.params[i].typeName);
        }
        out << pt << " " << fn.params[i].name << emitParamDefault(fn.params[i], fn.line);
    }
    out << ");\n";
}

static const char* accessLabel(AccessModifier a) {
    switch (a) {
        case AccessModifier::Public: return "public:\n";
        case AccessModifier::Protected: return "protected:\n";
        case AccessModifier::Private: return "private:\n";
    }
    return "public:\n";
}

void CodeGenerator::emitClass(std::ostringstream& out, const ClassDecl& cls) {
    std::string key = cls.ns.empty() ? cls.name : (cls.ns + "." + cls.name);
    std::string cppCls = classCppNames_.at(key);
    currentClass_ = key;
    currentClassMethods_.clear();

    std::unordered_map<std::string, std::string> classEnv;
    // Collect inherited fields & methods from base class chain (root -> parent)
    std::vector<const ClassDecl*> chain;
    {
        std::string cur = cls.baseClass;
        std::unordered_set<std::string> seen;
        while (!cur.empty()) {
            std::string resolvedBase = resolveType(cur);
            if (!seen.insert(resolvedBase).second) {
                throw std::runtime_error("Cyclic class inheritance involving '" + resolvedBase + "'");
            }
            auto bit = classes_.find(resolvedBase);
            if (bit == classes_.end()) {
                throw std::runtime_error("Type error at line " + std::to_string(cls.line) +
                                         ": unknown base class '" + cur + "'");
            }
            chain.push_back(bit->second);
            cur = bit->second->baseClass;
        }
        std::reverse(chain.begin(), chain.end());
    }
    std::unordered_set<std::string> ancestorMethods;
    for (const ClassDecl* ancestor : chain) {
        for (const auto& f : ancestor->fields) {
            if (f.access != AccessModifier::Private) {
                std::string ft = f.typeName.empty()
                                     ? (f.initializer ? inferExprType(f.initializer.get(), classEnv) : "std::string")
                                     : mapType(f.typeName);
                classEnv[f.name] = ft;
            }
        }
        for (const auto& m : ancestor->methods) {
            if (m.access != AccessModifier::Private &&
                m.name != ancestor->name && m.name != "constructor") {
                currentClassMethods_.insert(m.name);
                ancestorMethods.insert(m.name);
            }
        }
    }

    for (const auto& m : cls.methods) {
        currentClassMethods_.insert(m.name);
    }

    if (cls.baseClass.empty()) {
        out << "struct " << cppCls << " : public std::enable_shared_from_this<" << cppCls << "> {\n";
        out << "    virtual ~" << cppCls << "() = default;\n";
    } else {
        std::string baseKey = resolveType(cls.baseClass);
        std::string baseCpp = classCppNames_.at(baseKey);
        out << "struct " << cppCls << " : public " << baseCpp << " {\n";
    }

    out << "protected:\n"
        << "    std::shared_ptr<" << cppCls << "> o_self() {\n";
    if (cls.baseClass.empty()) {
        out << "        return this->shared_from_this();\n";
    } else {
        out << "        return std::static_pointer_cast<" << cppCls << ">(this->shared_from_this());\n";
    }
    out << "    }\n";

    for (const auto& f : cls.fields) {
        if (!f.typeName.empty() && f.initializer) {
            checkAssignable(f.typeName, inferOType(f.initializer.get(), classEnv),
                            f.line, "field '" + f.name + "'");
        }
        std::string ft = f.typeName.empty()
                             ? (f.initializer ? inferExprType(f.initializer.get(), classEnv) : "std::string")
                             : mapType(f.typeName);
        if (f.typeName == "object" && f.initializer) {
            ft = inferExprType(f.initializer.get(), classEnv);
        }
        classEnv[f.name] = ft;
        out << accessLabel(f.access);
        out << "    " << ft << " " << f.name;
        if (f.initializer) {
            std::string initCode = emitExpr(f.initializer.get(), classEnv);
            if (dynamic_cast<const NullLitExpr*>(f.initializer.get())) {
                if (ft.rfind("std::optional<", 0) == 0) initCode = "std::nullopt";
                else if (ft == "long long") initCode = "0LL";
                else if (ft == "double") initCode = "0.0";
                else if (ft == "std::string") initCode = "std::string(\"\")";
                else if (ft == "bool") initCode = "false";
                else if (ft == "OArrayPtr") initCode = "o_make_array()";
            }
            out << " = " << initCode;
        }
        out << ";\n";
    }

    // Check if there is a constructor method (named same as class or 'constructor')
    const FunctionDecl* ctor = nullptr;
    for (const auto& m : cls.methods) {
        if (m.name == cls.name || m.name == "constructor") {
            ctor = &m;
            break;
        }
    }
    if (ctor) {
        if (!ctor->params.empty() && !ctor->params.front().defaultValue) {
            out << "public:\n    " << cppCls << "() = default;\n";
        }
        out << accessLabel(ctor->access);
        out << "    " << cppCls << "(";
        std::unordered_map<std::string, std::string> ctorEnv = classEnv;
        for (size_t i = 0; i < ctor->params.size(); ++i) {
            if (i > 0) out << ", ";
            std::string pt = ctor->params[i].typeName.empty() ? "std::string" : mapType(ctor->params[i].typeName);
            ctorEnv[ctor->params[i].name] = pt;
            out << pt << " " << ctor->params[i].name << emitParamDefault(ctor->params[i], ctor->line);
        }
        out << ") {\n";
        for (const auto& s : ctor->body->statements) {
            emitStmt(out, s.get(), 2, ctorEnv);
        }
        out << "    }\n";
    }

    for (const auto& m : cls.methods) {
        if (&m == ctor) continue;
        std::unordered_map<std::string, std::string> mEnv = classEnv;
        for (const auto& p : m.params) {
            mEnv[p.name] = p.typeName.empty() ? "std::string" : mapType(p.typeName);
        }
        std::string retType = m.returnType.empty()
                                  ? inferBlockReturnType(m.body.get(), mEnv)
                                  : (m.returnType == "object"
                                         ? inferBlockReturnType(m.body.get(), mEnv)
                                         : mapType(m.returnType));
        if (m.returnType == "object" && retType == "void") {
            retType = "std::shared_ptr<" + cppCls + ">";
        }
        out << accessLabel(m.access);
        out << "    virtual " << retType << " " << m.name << "(";
        for (size_t i = 0; i < m.params.size(); ++i) {
            if (i > 0) out << ", ";
            std::string pt = m.params[i].typeName.empty() ? "std::string" : mapType(m.params[i].typeName);
            out << pt << " " << m.params[i].name << emitParamDefault(m.params[i], m.line);
        }
        out << ") " << (ancestorMethods.count(m.name) ? "override " : "") << "{\n";
        currentReturnOType_ = m.returnType;
        for (const auto& s : m.body->statements) {
            emitStmt(out, s.get(), 2, mEnv);
        }
        currentReturnOType_.clear();
        out << "    }\n";
    }

    out << "public:\n"
        << "    virtual std::string o_to_json() const" << (cls.baseClass.empty() ? "" : " override") << " {\n"
        << "        std::string out = \"{\";\n";
    for (size_t i = 0; i < cls.fields.size(); ++i) {
        if (i > 0) out << "        out += \",\";\n";
        out << "        out += \"\\\"" << escapeCppString(cls.fields[i].name) << "\\\":\" + ::o_to_json(this->"
            << cls.fields[i].name << ");\n";
    }
    out << "        out += \"}\";\n"
        << "        return out;\n"
        << "    }\n";

    out << "};\n\n";
    currentClass_.clear();
    currentClassMethods_.clear();
}

void CodeGenerator::emitFunction(std::ostringstream& out, const FunctionDecl& fn) {
    std::string key = fn.ns.empty() ? fn.name : (fn.ns + "." + fn.name);
    std::unordered_map<std::string, std::string> env;
    std::vector<std::string> tplParams;
    for (size_t i = 0; i < fn.params.size(); ++i) {
        const auto& p = fn.params[i];
        if (p.typeName == "object") {
            tplParams.push_back("typename O_T" + std::to_string(i));
            env[p.name] = "auto";
        } else {
            env[p.name] = p.typeName.empty() ? "std::string" : mapType(p.typeName);
        }
    }
    std::string retType = fnReturnTypes_.at(key);
    if (!tplParams.empty()) {
        out << "template <";
        for (size_t i = 0; i < tplParams.size(); ++i) {
            if (i > 0) out << ", ";
            out << tplParams[i];
        }
        out << ">\n";
    }
    out << retType << " " << fnCppNames_.at(key) << "(";
    for (size_t i = 0; i < fn.params.size(); ++i) {
        if (i > 0) out << ", ";
        std::string pt;
        if (fn.params[i].typeName == "object") {
            pt = "O_T" + std::to_string(i);
        } else {
            pt = fn.params[i].typeName.empty() ? "std::string" : mapType(fn.params[i].typeName);
        }
        out << pt << " " << fn.params[i].name;
    }
    out << ") {\n";
    currentReturnOType_ = fn.returnType;
    for (const auto& s : fn.body->statements) {
        emitStmt(out, s.get(), 1, env);
    }
    currentReturnOType_.clear();
    out << "}\n\n";
}

void CodeGenerator::emitBlock(std::ostringstream& out, const BlockStmt* block, int indent,
                              std::unordered_map<std::string, std::string>& env) {
    out << indentStr(indent) << "{\n";
    std::unordered_map<std::string, std::string> innerEnv = env;
    for (const auto& s : block->statements) {
        emitStmt(out, s.get(), indent + 1, innerEnv);
    }
    out << indentStr(indent) << "}\n";
}

void CodeGenerator::emitStmt(std::ostringstream& out, const Stmt* stmt, int indent,
                             std::unordered_map<std::string, std::string>& env) {
    if (auto* vd = dynamic_cast<const VarDeclStmt*>(stmt)) {
        if (!vd->typeName.empty()) {
            mapTypeChecked(vd->typeName, vd->line);
            checkAssignable(vd->typeName, inferOType(vd->initializer.get(), env),
                            vd->line, "variable '" + vd->name + "'");
        }
        std::string resolved = resolveType(vd->typeName);
        std::string cType = vd->typeName.empty()
                                ? inferExprType(vd->initializer.get(), env)
                                : mapType(resolved);
        if (resolved == "object") {
            cType = inferExprType(vd->initializer.get(), env);
        }
        if (cType == "std::nullptr_t") {
            cType = "std::optional<std::string>";
        }
        env[vd->name] = cType;
        std::string initExpr = emitExpr(vd->initializer.get(), env);
        if (dynamic_cast<const NullLitExpr*>(vd->initializer.get())) {
            if (cType.rfind("std::optional<", 0) == 0) initExpr = "std::nullopt";
            else if (cType == "long long") initExpr = "0LL";
            else if (cType == "double") initExpr = "0.0";
            else if (cType == "std::string") initExpr = "std::string(\"\")";
            else if (cType == "bool") initExpr = "false";
            else if (cType == "OArrayPtr") initExpr = "o_make_array()";
        } else if (cType.rfind("std::optional<", 0) == 0 && cType.back() == '>') {
            std::string inner = cType.substr(14, cType.size() - 15);
            initExpr = "o_to_optional<" + inner + ">(" + initExpr + ")";
        }
        out << indentStr(indent) << cType << " " << vd->name << " = " << initExpr << ";\n";
    } else if (auto* ps = dynamic_cast<const PrintStmt*>(stmt)) {
        out << indentStr(indent) << "o_print(" << emitExpr(ps->expr.get(), env) << ");\n";
    } else if (auto* wts = dynamic_cast<const WaitStmt*>(stmt)) {
        out << indentStr(indent) << "o_wait(" << emitExpr(wts->durationMs.get(), env) << ");\n";
    } else if (auto* ts = dynamic_cast<const ThrowStmt*>(stmt)) {
        out << indentStr(indent) << "throw std::runtime_error(o_to_string("
            << emitExpr(ts->value.get(), env) << "));\n";
    } else if (auto* tts = dynamic_cast<const TryStmt*>(stmt)) {
        std::string pending = "o_pending_" + std::to_string(tempCounter_++);
        out << indentStr(indent) << "std::exception_ptr " << pending << ";\n";
        out << indentStr(indent) << "try {\n";
        if (tts->catchClause) {
            out << indentStr(indent + 1) << "try {\n";
            emitBlock(out, tts->tryBody.get(), indent + 2, env);
            const CatchClause* clause = tts->catchClause.get();
            out << indentStr(indent + 1) << "} catch (const std::exception& o_error) {\n";
            std::unordered_map<std::string, std::string> catchEnv = env;
            if (!clause->name.empty()) {
                catchEnv[clause->name] = "std::string";
                out << indentStr(indent + 2) << "std::string " << clause->name
                    << " = std::string(o_error.what());\n";
            }
            for (const auto& s : clause->body->statements) {
                emitStmt(out, s.get(), indent + 2, catchEnv);
            }
            out << indentStr(indent + 1) << "} catch (...) {\n";
            std::unordered_map<std::string, std::string> catchAllEnv = env;
            if (!clause->name.empty()) {
                catchAllEnv[clause->name] = "std::string";
                out << indentStr(indent + 2) << "std::string " << clause->name
                    << " = std::string(\"Unknown exception\");\n";
            }
            for (const auto& s : clause->body->statements) {
                emitStmt(out, s.get(), indent + 2, catchAllEnv);
            }
            out << indentStr(indent + 1) << "}\n";
        } else {
            emitBlock(out, tts->tryBody.get(), indent + 1, env);
        }
        out << indentStr(indent) << "} catch (...) {\n";
        out << indentStr(indent + 1) << pending << " = std::current_exception();\n";
        out << indentStr(indent) << "}\n";
        if (tts->finallyBody) {
            emitBlock(out, tts->finallyBody.get(), indent, env);
        }
        out << indentStr(indent) << "if (" << pending << ") std::rethrow_exception(" << pending << ");\n";
    } else if (auto* rs = dynamic_cast<const ReturnStmt*>(stmt)) {
        if (rs->value) {
            if (currentMatchReturnType_.empty() && !currentReturnOType_.empty()) {
                checkAssignable(currentReturnOType_, inferOType(rs->value.get(), env),
                                rs->line, "return statement");
            }
            std::string retExpr = emitExpr(rs->value.get(), env);
            if (currentMatchReturnType_ == "void") {
                out << indentStr(indent) << "(void)(" << retExpr << "); return;\n";
                return;
            }
            if (currentMatchReturnType_ == "OVal")
                retExpr = "OVal(o_array_value(" + retExpr + "))";
            if (dynamic_cast<const NullLitExpr*>(rs->value.get()) &&
                !currentReturnOType_.empty() && currentReturnOType_.back() == '?') {
                std::string mapped = mapType(currentReturnOType_);
                if (mapped.rfind("std::optional<", 0) == 0) {
                    retExpr = "std::nullopt";
                }
            }
            out << indentStr(indent) << "return " << retExpr << ";\n";
        } else {
            if (!currentMatchReturnType_.empty() && currentMatchReturnType_ != "void")
                throw std::runtime_error("Match expression arm must return a value at line " +
                                         std::to_string(rs->line));
            out << indentStr(indent) << "return;\n";
        }
    } else if (auto* ifs = dynamic_cast<const IfStmt*>(stmt)) {
        out << indentStr(indent) << "if (" << emitExpr(ifs->condition.get(), env) << ") ";
        if (auto* tb = dynamic_cast<const BlockStmt*>(ifs->thenBranch.get())) {
            out << "{\n";
            std::unordered_map<std::string, std::string> innerEnv = env;
            for (const auto& s : tb->statements) emitStmt(out, s.get(), indent + 1, innerEnv);
            out << indentStr(indent) << "}";
        } else {
            out << "\n";
            emitStmt(out, ifs->thenBranch.get(), indent + 1, env);
        }
        if (ifs->elseBranch) {
            out << " else ";
            if (auto* eb = dynamic_cast<const BlockStmt*>(ifs->elseBranch.get())) {
                out << "{\n";
                std::unordered_map<std::string, std::string> innerEnv = env;
                for (const auto& s : eb->statements) emitStmt(out, s.get(), indent + 1, innerEnv);
                out << indentStr(indent) << "}\n";
            } else if (dynamic_cast<const IfStmt*>(ifs->elseBranch.get())) {
                // else if
                out << "\n";
                emitStmt(out, ifs->elseBranch.get(), indent, env);
            } else {
                out << "\n";
                emitStmt(out, ifs->elseBranch.get(), indent + 1, env);
            }
        } else {
            out << "\n";
        }
    } else if (auto* ws = dynamic_cast<const WhileStmt*>(stmt)) {
        out << indentStr(indent) << "while (" << emitExpr(ws->condition.get(), env) << ") ";
        if (auto* wb = dynamic_cast<const BlockStmt*>(ws->body.get())) {
            out << "{\n";
            std::unordered_map<std::string, std::string> innerEnv = env;
            for (const auto& s : wb->statements) emitStmt(out, s.get(), indent + 1, innerEnv);
            out << indentStr(indent) << "}\n";
        } else {
            out << "\n";
            emitStmt(out, ws->body.get(), indent + 1, env);
        }
    } else if (auto* fes = dynamic_cast<const ForEachStmt*>(stmt)) {
        std::string arrVar = "o_arr_" + std::to_string(tempCounter_++);
        out << indentStr(indent) << "if (auto " << arrVar << " = "
            << emitExpr(fes->collection.get(), env) << ") {\n";
        std::unordered_map<std::string, std::string> innerEnv = env;
        std::string itemVar = "o_it_" + std::to_string(tempCounter_++);
        if (fes->keyName.empty()) {
            out << indentStr(indent + 1) << "for (const auto& " << itemVar << " : "
                << arrVar << "->items) {\n";
        } else {
            std::string indexVar = "o_idx_" + std::to_string(tempCounter_++);
            std::string keysVar = "o_keys_" + std::to_string(tempCounter_++);
            innerEnv[fes->keyName] = "OValue";
            out << indentStr(indent + 1) << "auto " << keysVar << " = "
                << arrVar << "->keys();\n";
            out << indentStr(indent + 1) << "for (size_t " << indexVar << " = 0; "
                << indexVar << " < " << arrVar << "->items.size(); ++" << indexVar << ") {\n";
            out << indentStr(indent + 2) << "OValue " << fes->keyName << " = "
                << keysVar << "[" << indexVar << "];\n";
            out << indentStr(indent + 2) << "const auto& " << itemVar << " = "
                << arrVar << "->items[" << indexVar << "];\n";
        }
        if (fes->itemType.empty()) {
            innerEnv[fes->itemName] = "OValue";
            out << indentStr(indent + 2) << "OValue " << fes->itemName << " = " << itemVar << ";\n";
        } else {
            std::string cType = mapType(fes->itemType);
            innerEnv[fes->itemName] = cType;
            std::string castFn;
            if (fes->itemType == "integer") castFn = "o_cast_int";
            else if (fes->itemType == "float") castFn = "o_cast_float";
            else if (fes->itemType == "string") castFn = "o_cast_string";
            else if (fes->itemType == "boolean") castFn = "o_cast_bool";
            else {
                throw std::runtime_error("Unsupported loop item type '" + fes->itemType +
                                         "' at line " + std::to_string(fes->line));
            }
            out << indentStr(indent + 2) << cType << " " << fes->itemName
                << " = " << castFn << "(" << itemVar << ");\n";
        }
        if (auto* fb = dynamic_cast<const BlockStmt*>(fes->body.get())) {
            for (const auto& s : fb->statements) {
                emitStmt(out, s.get(), indent + 2, innerEnv);
            }
        } else {
            emitStmt(out, fes->body.get(), indent + 2, innerEnv);
        }
        out << indentStr(indent + 1) << "}\n";
        out << indentStr(indent) << "}\n";
    } else if (auto* blk = dynamic_cast<const BlockStmt*>(stmt)) {
        emitBlock(out, blk, indent, env);
    } else if (auto* es = dynamic_cast<const ExprStmt*>(stmt)) {
        out << indentStr(indent) << emitExpr(es->expr.get(), env) << ";\n";
    }
}

std::string CodeGenerator::emitExpr(const Expr* expr,
                                    const std::unordered_map<std::string, std::string>& env) {
    if (auto* match = dynamic_cast<const MatchExpr*>(expr)) {
        std::string resultType = inferMatchType(match, env);
        std::string subject = "o_match_" + std::to_string(tempCounter_++);
        std::ostringstream code;
        code << "([&]() -> " << resultType << " {\n";
        code << "    auto " << subject << " = " << emitExpr(match->subject.get(), env) << ";\n";
        const MatchArm* defaultArm = nullptr;
        auto emitArm = [&](const MatchArm& arm) {
            if (arm.block) {
                if (match->isStatement) code << "        ([&]() -> void {\n";
                std::unordered_map<std::string, std::string> innerEnv = env;
                std::string savedReturn = currentReturnOType_;
                std::string savedMatchReturn = currentMatchReturnType_;
                currentReturnOType_.clear();
                currentMatchReturnType_ = match->isStatement ? "void" : resultType;
                for (const auto& stmt : arm.block->statements)
                    emitStmt(code, stmt.get(), match->isStatement ? 3 : 2, innerEnv);
                currentReturnOType_ = savedReturn;
                currentMatchReturnType_ = savedMatchReturn;
                if (match->isStatement) code << "        })();\n";
                else code << "        throw std::runtime_error(\"Match arm did not return a value\");\n";
            } else if (match->isStatement) {
                code << "        (void)(" << emitExpr(arm.value.get(), env) << ");\n";
            } else {
                std::string value = emitExpr(arm.value.get(), env);
                if (resultType == "OVal") value = "OVal(o_array_value(" + value + "))";
                code << "        return " << value << ";\n";
            }
        };
        bool first = true;
        for (const auto& arm : match->arms) {
            if (arm.isDefault) {
                defaultArm = &arm;
                continue;
            }
            code << "    " << (first ? "if (" : "else if (");
            for (size_t i = 0; i < arm.conditions.size(); ++i) {
                if (i) code << " || ";
                code << "o_match_eq(" << subject << ", " << emitExpr(arm.conditions[i].get(), env) << ")";
            }
            code << ") {\n";
            emitArm(arm);
            code << "    }\n";
            first = false;
        }
        if (defaultArm) {
            if (!first) code << "    else {\n";
            emitArm(*defaultArm);
            if (!first) code << "    }\n";
        }
        code << "}())";
        return code.str();
    }
    if (auto* i = dynamic_cast<const IntLitExpr*>(expr)) {
        return std::to_string(i->value) + "LL";
    }
    if (auto* f = dynamic_cast<const FloatLitExpr*>(expr)) {
        std::ostringstream ss;
        ss << f->value;
        std::string s = ss.str();
        if (s.find('.') == std::string::npos && s.find('e') == std::string::npos) {
            s += ".0";
        }
        return s;
    }
    if (auto* b = dynamic_cast<const BoolLitExpr*>(expr)) {
        return b->value ? "true" : "false";
    }
    if (dynamic_cast<const NullLitExpr*>(expr)) {
        return "nullptr";
    }
    if (auto* s = dynamic_cast<const StringLitExpr*>(expr)) {
        return "std::string(\"" + escapeCppString(s->value) + "\")";
    }
    if (auto* is = dynamic_cast<const InterpStringExpr*>(expr)) {
        if (is->parts.empty()) return "std::string(\"\")";
        std::ostringstream ss;
        ss << "(";
        for (size_t idx = 0; idx < is->parts.size(); ++idx) {
            if (idx > 0) ss << " + ";
            if (is->parts[idx].isVar) {
                std::string exprText = is->parts[idx].text;
                std::string cppExpr;
                for (size_t k = 0; k < exprText.size(); ++k) {
                    char ch = exprText[k];
                    if (ch == '.') {
                        cppExpr += "->";
                    } else if (std::isalpha(static_cast<unsigned char>(ch)) || ch == '_') {
                        size_t start = k;
                        while (k < exprText.size() &&
                               (std::isalnum(static_cast<unsigned char>(exprText[k])) || exprText[k] == '_')) {
                            ++k;
                        }
                        std::string ident = exprText.substr(start, k - start);
                        bool afterDot = (start > 0 && exprText[start - 1] == '.');
                        if (k < exprText.size() && exprText[k] == '[') {
                            cppExpr += "(*" + ident + ")";
                        } else if (!afterDot && k < exprText.size() && exprText[k] == '(' &&
                                   fnReturnTypes_.count(ident)) {
                            cppExpr += "o_fn_" + ident;
                        } else {
                            cppExpr += ident;
                        }
                        --k;
                    } else {
                        cppExpr.push_back(ch);
                    }
                }
                ss << "o_interp_to_string(" << cppExpr << ")";
            } else {
                ss << "std::string(\"" << escapeCppString(is->parts[idx].text) << "\")";
            }
        }
        ss << ")";
        return ss.str();
    }
    if (auto* v = dynamic_cast<const VarExpr*>(expr)) {
        return v->name;
    }
    if (dynamic_cast<const ThisExpr*>(expr)) {
        return "o_self()";
    }
    if (auto* u = dynamic_cast<const UnaryExpr*>(expr)) {
        if (u->op == TokenType::OP_NOT) {
            return "o_not(" + emitExpr(u->operand.get(), env) + ")";
        }
        std::string opStr;
        switch (u->op) {
            case TokenType::OP_MINUS: opStr = "-"; break;
            case TokenType::OP_PLUS_PLUS: opStr = "++"; break;
            case TokenType::OP_MINUS_MINUS: opStr = "--"; break;
            default: opStr = ""; break;
        }
        std::string operand = emitExpr(u->operand.get(), env);
        return u->isPostfix ? ("(" + operand + opStr + ")") : ("(" + opStr + operand + ")");
    }
    if (auto* b = dynamic_cast<const BinaryExpr*>(expr)) {
        std::string l = emitExpr(b->left.get(), env);
        std::string r = emitExpr(b->right.get(), env);
        if (b->op == TokenType::OP_PLUS) {
            return "o_add(" + l + ", " + r + ")";
        }
        if (b->op == TokenType::OP_EQ) {
            if (dynamic_cast<const NullLitExpr*>(b->right.get())) {
                return "o_is_null(" + l + ")";
            }
            if (dynamic_cast<const NullLitExpr*>(b->left.get())) {
                return "o_is_null(" + r + ")";
            }
            return "o_eq(" + l + ", " + r + ")";
        }
        if (b->op == TokenType::OP_NEQ) {
            if (dynamic_cast<const NullLitExpr*>(b->right.get())) {
                return "(!o_is_null(" + l + "))";
            }
            if (dynamic_cast<const NullLitExpr*>(b->left.get())) {
                return "(!o_is_null(" + r + "))";
            }
            return "(!o_eq(" + l + ", " + r + "))";
        }
        if (b->op == TokenType::OP_STRICT_EQ) {
            return "o_strict_eq(" + l + ", " + r + ")";
        }
        if (b->op == TokenType::OP_STRICT_NEQ) {
            return "(!o_strict_eq(" + l + ", " + r + "))";
        }
        std::string opStr;
        switch (b->op) {
            case TokenType::OP_MINUS: opStr = "-"; break;
            case TokenType::OP_STAR: opStr = "*"; break;
            case TokenType::OP_SLASH: opStr = "/"; break;
            case TokenType::OP_EQ: opStr = "=="; break;
            case TokenType::OP_NEQ: opStr = "!="; break;
            case TokenType::OP_LT: opStr = "<"; break;
            case TokenType::OP_GT: opStr = ">"; break;
            case TokenType::OP_LTE: opStr = "<="; break;
            case TokenType::OP_GTE: opStr = ">="; break;
            case TokenType::OP_AND: opStr = "&&"; break;
            case TokenType::OP_OR: opStr = "||"; break;
            default: opStr = "=="; break;
        }
        return "(" + l + " " + opStr + " " + r + ")";
    }
    if (auto* t = dynamic_cast<const TernaryExpr*>(expr)) {
        return "(" + emitExpr(t->condition.get(), env) + " ? " +
               emitExpr(t->thenExpr.get(), env) + " : " +
               emitExpr(t->elseExpr.get(), env) + ")";
    }
    if (auto* nc = dynamic_cast<const NullCoalesceExpr*>(expr)) {
        return "o_coalesce(" + emitExpr(nc->left.get(), env) + ", " +
               emitExpr(nc->right.get(), env) + ")";
    }
    if (auto* nchk = dynamic_cast<const NullCheckExpr*>(expr)) {
        std::string inner = emitExpr(nchk->operand.get(), env);
        return nchk->negated ? ("(!o_is_null(" + inner + "))") : ("o_is_null(" + inner + ")");
    }
    if (auto* cast = dynamic_cast<const CastExpr*>(expr)) {
        std::string inner = emitExpr(cast->operand.get(), env);
        if (cast->targetType == "integer") return "o_cast_int(" + inner + ")";
        if (cast->targetType == "float") return "o_cast_float(" + inner + ")";
        if (cast->targetType == "string") return "o_cast_string(" + inner + ")";
        if (cast->targetType == "boolean") return "o_cast_bool(" + inner + ")";
        std::ostringstream err;
        err << "Type error at line " << cast->line << ": cannot cast to '"
            << cast->targetType << "' (supported cast types: integer, float, string, boolean)";
        throw std::runtime_error(err.str());
    }
    if (auto* inp = dynamic_cast<const InputExpr*>(expr)) {
        if (inp->prompt) {
            return "o_input(" + emitExpr(inp->prompt.get(), env) + ")";
        }
        return "o_input()";
    }
    if (auto* m = dynamic_cast<const MemberExpr*>(expr)) {
        if (dynamic_cast<const ThisExpr*>(m->object.get())) {
            return "this->" + m->member;
        }
        return emitExpr(m->object.get(), env) + "->" + m->member;
    }
    if (auto* n = dynamic_cast<const NewExpr*>(expr)) {
        std::string resolved = resolveType(n->className);
        auto cit = classCppNames_.find(resolved);
        std::string cppCls = (cit != classCppNames_.end()) ? cit->second : ("o_cls_" + resolved);
        auto singleton = classes_.find(resolved);
        if (singleton != classes_.end() && singleton->second->isSingleton) {
            if (!n->args.empty()) {
                throw std::runtime_error("Singleton '" + n->className +
                                         "' cannot be constructed with arguments at line " +
                                         std::to_string(n->line));
            }
            return "o_singleton_" + cppCls + "()";
        }
        std::ostringstream ss;
        ss << "std::make_shared<" << cppCls << ">(";
        for (size_t i = 0; i < n->args.size(); ++i) {
            if (i > 0) ss << ", ";
            ss << emitExpr(n->args[i].get(), env);
        }
        ss << ")";
        return ss.str();
    }
    if (auto* c = dynamic_cast<const CallExpr*>(expr)) {
        std::ostringstream ss;
        if (auto* fnVar = dynamic_cast<const VarExpr*>(c->callee.get())) {
            if (fnVar->name.rfind("o_db_", 0) == 0 ||
                fnVar->name.rfind("o_math_", 0) == 0 ||
                fnVar->name.rfind("o_file_", 0) == 0 ||
                fnVar->name.rfind("o_http_", 0) == 0 ||
                fnVar->name.rfind("o_json_", 0) == 0 ||
                fnVar->name.rfind("o_regex_", 0) == 0 ||
                fnVar->name.rfind("o_dates_", 0) == 0 ||
                fnVar->name.rfind("o_env_", 0) == 0) {
                ss << fnVar->name;
            } else if (!currentClass_.empty() && currentClassMethods_.count(fnVar->name)) {
                ss << fnVar->name;
            } else {
                auto fit = fnCppNames_.find(fnVar->name);
                ss << (fit != fnCppNames_.end() ? fit->second : ("o_fn_" + fnVar->name));
            }
        } else if (auto* mem = dynamic_cast<const MemberExpr*>(c->callee.get())) {
            // Check if mem is a namespace-qualified function call like Lib.Math.sqrt(...) or M.sqrt(...)
            std::vector<std::string> parts;
            const Expr* cur = mem->object.get();
            bool isChain = true;
            parts.push_back(mem->member);
            while (auto* sub = dynamic_cast<const MemberExpr*>(cur)) {
                parts.push_back(sub->member);
                cur = sub->object.get();
            }
            if (auto* rootVar = dynamic_cast<const VarExpr*>(cur)) {
                if (!env.count(rootVar->name)) {
                    parts.push_back(rootVar->name);
                } else {
                    isChain = false;
                }
            } else {
                isChain = false;
            }
            if (isChain && parts.size() >= 2) {
                std::reverse(parts.begin(), parts.end());
                std::string nsPrefix;
                for (size_t i = 0; i + 1 < parts.size(); ++i) {
                    if (i > 0) nsPrefix += ".";
                    nsPrefix += parts[i];
                }
                nsPrefix = expandNsAlias(nsPrefix);
                std::string qualFn = nsPrefix + "." + parts.back();
                auto fit = fnCppNames_.find(qualFn);
                if (fit != fnCppNames_.end()) {
                    ss << fit->second;
                } else {
                    ss << emitExpr(c->callee.get(), env);
                }
            } else {
                ss << emitExpr(c->callee.get(), env);
            }
        } else {
            ss << emitExpr(c->callee.get(), env);
        }
        ss << "(";
        for (size_t i = 0; i < c->args.size(); ++i) {
            if (i > 0) ss << ", ";
            ss << emitExpr(c->args[i].get(), env);
        }
        ss << ")";
        return ss.str();
    }
    if (auto* arr = dynamic_cast<const ArrayLitExpr*>(expr)) {
        std::ostringstream ss;
        ss << "o_make_array(";
        for (size_t i = 0; i < arr->elements.size(); ++i) {
            if (i > 0) ss << ", ";
            ss << emitExpr(arr->elements[i].get(), env);
        }
        ss << ")";
        return ss.str();
    }
    if (auto* idx = dynamic_cast<const IndexExpr*>(expr)) {
        return "o_index(" + emitExpr(idx->target.get(), env) + ", " +
               emitExpr(idx->index.get(), env) + ")";
    }
    if (auto* a = dynamic_cast<const AssignExpr*>(expr)) {
        if (a->op == TokenType::OP_PLUS_ASSIGN || a->op == TokenType::OP_MINUS_ASSIGN) {
            const bool add = a->op == TokenType::OP_PLUS_ASSIGN;
            const std::string lhsType = inferOType(a->target.get(), env);
            const std::string rhsType = inferOType(a->value.get(), env);
            const bool stringAdd = add && lhsType == "string";
            if (lhsType != "any" && lhsType != "integer" && lhsType != "float" && !stringAdd) {
                throw std::runtime_error("Type error at line " + std::to_string(a->line) +
                                         ": compound assignment requires a numeric target");
            }
            if (!stringAdd && (lhsType != "any" || dynamic_cast<const IndexExpr*>(a->target.get())) &&
                rhsType != "any" && rhsType != "integer" && rhsType != "float") {
                throw std::runtime_error("Type error at line " + std::to_string(a->line) +
                                         ": compound assignment requires a numeric value");
            }
            if (lhsType == "integer" && rhsType == "float") {
                checkAssignable(lhsType, rhsType, a->line, "compound assignment");
            }
            std::string rhs = emitExpr(a->value.get(), env);
            if (auto* idx = dynamic_cast<const IndexExpr*>(a->target.get())) {
                std::string suffix = std::to_string(tempCounter_++);
                std::string array = "o_compound_array_" + suffix;
                std::string key = "o_compound_key_" + suffix;
                std::string value = "o_compound_value_" + suffix;
                return "([&]() { auto " + array + " = o_array_require(" +
                       emitExpr(idx->target.get(), env) + "); auto " + key + " = " +
                       emitExpr(idx->index.get(), env) + "; auto " + value + " = " + rhs +
                       "; return o_compound_index(" + array + ", " + key + ", " + value +
                       ", " + (add ? "true" : "false") + "); }())";
            }
            return "o_compound_assign(" + emitExpr(a->target.get(), env) + ", " + rhs +
                   ", " + (add ? "true" : "false") + ")";
        }
        if (auto* idx = dynamic_cast<const IndexExpr*>(a->target.get())) {
            return "(" + emitExpr(idx->target.get(), env) + "->set(" +
                   emitExpr(idx->index.get(), env) + ", " +
                   emitExpr(a->value.get(), env) + "))";
        }
        if (auto* v = dynamic_cast<const VarExpr*>(a->target.get())) {
            auto it = env.find(v->name);
            if (it != env.end()) {
                checkAssignable(cppToOType(it->second), inferOType(a->value.get(), env),
                                a->line, "assignment to '" + v->name + "'");
            }
        }
        std::string lhsStr = emitExpr(a->target.get(), env);
        std::string rhsStr = emitExpr(a->value.get(), env);
        if (dynamic_cast<const NullLitExpr*>(a->value.get())) {
            std::string lhsType = inferExprType(a->target.get(), env);
            if (lhsType.rfind("std::optional<", 0) == 0) rhsStr = "std::nullopt";
            else if (lhsType == "long long") rhsStr = "0LL";
            else if (lhsType == "double") rhsStr = "0.0";
            else if (lhsType == "std::string") rhsStr = "std::string(\"\")";
            else if (lhsType == "bool") rhsStr = "false";
            else if (lhsType == "OArrayPtr") rhsStr = "o_make_array()";
        } else {
            std::string lhsType = inferExprType(a->target.get(), env);
            if (lhsType.rfind("std::optional<", 0) == 0 && lhsType.back() == '>') {
                std::string inner = lhsType.substr(14, lhsType.size() - 15);
                rhsStr = "o_to_optional<" + inner + ">(" + rhsStr + ")";
            }
        }
        if (a->op == TokenType::OP_STAR_ASSIGN) {
            return "(" + lhsStr + " *= " + rhsStr + ")";
        }
        if (a->op == TokenType::OP_SLASH_ASSIGN) {
            return "(" + lhsStr + " /= " + rhsStr + ")";
        }
        return "(" + lhsStr + " = " + rhsStr + ")";
    }
    throw std::runtime_error("Unsupported expression node in codegen");
}

std::string CodeGenerator::generate(const Program& program) {
    classes_.clear();
    classCppNames_.clear();
    typeAliases_.clear();
    fnReturnTypes_.clear();
    fnCppNames_.clear();
    nsAliases_.clear();
    knownNamespaces_.clear();
    currentMatchReturnType_.clear();
    tempCounter_ = 0;

    for (const auto& u : program.uses) {
        if (!u.alias.empty()) {
            std::string full;
            for (size_t i = 0; i < u.pathSegments.size(); ++i) {
                if (i > 0) full += ".";
                full += u.pathSegments[i];
            }
            nsAliases_[u.alias] = full;
        }
    }

    for (const auto& ta : program.typeAliases) {
        std::string qname = ta.ns.empty() ? ta.name : (ta.ns + "." + ta.name);
        typeAliases_[qname] = ta.targetType;
        if (!typeAliases_.count(ta.name)) {
            typeAliases_[ta.name] = ta.targetType;
        }
        if (!ta.ns.empty()) knownNamespaces_.insert(ta.ns);
    }

    classCppNames_["Date"] = "o_cls_Date";

    for (const auto& cls : program.classes) {
        std::string qname = cls.ns.empty() ? cls.name : (cls.ns + "." + cls.name);
        std::string cppName = cls.ns.empty() ? ("o_cls_" + cls.name)
                                             : ("o_cls_" + mangleNs(cls.ns) + "__" + cls.name);
        classes_[qname] = &cls;
        classCppNames_[qname] = cppName;
        if (!classes_.count(cls.name)) {
            classes_[cls.name] = &cls;
            classCppNames_[cls.name] = cppName;
        }
        if (!cls.ns.empty()) knownNamespaces_.insert(cls.ns);
    }

    for (const auto& cls : program.classes) {
        if (!cls.baseClass.empty()) {
            auto base = classes_.find(resolveType(cls.baseClass));
            if (base != classes_.end() && base->second->isSingleton) {
                throw std::runtime_error("Class '" + cls.name +
                                         "' cannot extend a singleton at line " +
                                         std::to_string(cls.line));
            }
        }
        if (!cls.isSingleton) continue;
        for (const auto& method : cls.methods) {
            if (method.name != "constructor" && method.name != cls.name) continue;
            if (!method.params.empty()) {
                throw std::runtime_error("Singleton '" + cls.name +
                                         "' requires a constructor without parameters at line " +
                                         std::to_string(method.line));
            }
            if (method.access != AccessModifier::Public) {
                throw std::runtime_error("Singleton '" + cls.name +
                                         "' requires a public constructor at line " +
                                         std::to_string(method.line));
            }
        }
    }

    for (const auto& fn : program.functions) {
        std::string qname = fn.ns.empty() ? fn.name : (fn.ns + "." + fn.name);
        std::string cppName = fn.ns.empty() ? ("o_fn_" + fn.name)
                                            : ("o_fn_" + mangleNs(fn.ns) + "__" + fn.name);
        fnCppNames_[qname] = cppName;
        if (!fnCppNames_.count(fn.name)) {
            fnCppNames_[fn.name] = cppName;
        }
        if (!fn.ns.empty()) knownNamespaces_.insert(fn.ns);
    }

    for (const auto& builtin : {
             std::pair{"count", std::pair{"o_array_count", "long long"}},
             std::pair{"inArray", std::pair{"o_array_contains", "bool"}},
             std::pair{"mergeArrays", std::pair{"o_array_merge", "OArrayPtr"}},
             std::pair{"splitArray", std::pair{"o_array_split", "OArrayPtr"}},
             std::pair{"associateArray", std::pair{"o_associate_array", "OArrayPtr"}},
             std::pair{"jsonDecode", std::pair{"o_json_decode", "OVal"}},
             std::pair{"jsonEncode", std::pair{"o_json_encode", "std::string"}},
             std::pair{"toJson", std::pair{"o_array_to_json", "std::string"}}}) {
        if (fnCppNames_.emplace(builtin.first, builtin.second.first).second)
            fnReturnTypes_[builtin.first] = builtin.second.second;
    }

    // Fixed-point pass so forward-referenced function return types resolve cleanly
    for (size_t pass = 0; pass <= program.functions.size(); ++pass) {
        bool changed = false;
        for (const auto& fn : program.functions) {
            std::string qname = fn.ns.empty() ? fn.name : (fn.ns + "." + fn.name);
            std::unordered_map<std::string, std::string> env;
            for (const auto& p : fn.params) {
                env[p.name] = p.typeName.empty() ? "std::string" : mapTypeChecked(p.typeName, fn.line);
            }
            std::string ret = fn.returnType.empty()
                                  ? inferBlockReturnType(fn.body.get(), env)
                                  : mapTypeChecked(fn.returnType, fn.line);
            auto it = fnReturnTypes_.find(qname);
            if (it == fnReturnTypes_.end() || it->second != ret) {
                fnReturnTypes_[qname] = ret;
                if (!fnReturnTypes_.count(fn.name) || fn.ns.empty()) {
                    fnReturnTypes_[fn.name] = ret;
                }
                changed = true;
            }
        }
        if (!changed) break;
    }

    std::ostringstream out;
    bool withDb = classes_.count("Database") > 0;
    bool withHttp = classes_.count("Lib.Http.HttpServer") > 0;
    bool withJson = fnCppNames_.count("Lib.Json.parseJson") > 0 ||
                    fnCppNames_.count("Lib.Json.jsonToArray") > 0 ||
                    fnCppNames_.count("Lib.Json.jsonToAssociatedArray") > 0 ||
                    fnCppNames_.count("Lib.Json.jsonDecode") > 0 ||
                    fnCppNames_.count("Lib.Json.jsonEncode") > 0 ||
                    fnCppNames_.count("jsonDecode") > 0 ||
                    fnCppNames_.count("jsonEncode") > 0;
    bool withRegex = fnCppNames_.count("Lib.Regex.regexMatch") > 0;
    bool withEnv = classes_.count("Lib.Env.Environment") > 0;
    bool withDates = classes_.count("Lib.Dates.DateTime") > 0;
    emitPreamble(out, withDb, withHttp, withJson, withRegex, withEnv, withDates);
    emitClassForwardDecls(out, program);

    for (const auto& cls : program.classes) {
        if (!cls.isSingleton) continue;
        std::string key = cls.ns.empty() ? cls.name : (cls.ns + "." + cls.name);
        const std::string& cppName = classCppNames_.at(key);
        out << "std::shared_ptr<" << cppName << "> o_singleton_" << cppName << "();\n";
    }

    for (const auto& fn : program.functions) {
        emitFunctionDecl(out, fn);
    }
    if (!program.functions.empty()) out << "\n";

    // Emit classes in base-before-derived topological order
    std::vector<const ClassDecl*> sortedClasses;
    std::unordered_set<const ClassDecl*> emitted;
    auto visitClass = [&](auto& self, const ClassDecl* c) -> void {
        if (emitted.count(c)) return;
        if (!c->baseClass.empty()) {
            auto bit = classes_.find(resolveType(c->baseClass));
            if (bit != classes_.end()) self(self, bit->second);
        }
        if (emitted.insert(c).second) sortedClasses.push_back(c);
    };
    for (const auto& cls : program.classes) {
        visitClass(visitClass, &cls);
    }
    for (const ClassDecl* cls : sortedClasses) {
        emitClass(out, *cls);
    }
    for (const ClassDecl* cls : sortedClasses) {
        if (!cls->isSingleton) continue;
        std::string key = cls->ns.empty() ? cls->name : (cls->ns + "." + cls->name);
        const std::string& cppName = classCppNames_.at(key);
        out << "std::shared_ptr<" << cppName << "> o_singleton_" << cppName << "() {\n"
            << "    static thread_local bool constructing = false;\n"
            << "    if (constructing) throw std::runtime_error("
            << "\"Recursive initialization of singleton " << escapeCppString(key) << "\");\n"
            << "    struct Guard {\n"
            << "        bool& active;\n"
            << "        explicit Guard(bool& flag) : active(flag) { active = true; }\n"
            << "        ~Guard() { active = false; }\n"
            << "    } guard(constructing);\n"
            << "    static std::shared_ptr<" << cppName << "> instance = "
            << "std::make_shared<" << cppName << ">();\n"
            << "    return instance;\n"
            << "}\n\n";
    }
    for (const auto& fn : program.functions) {
        emitFunction(out, fn);
    }

    // Generate C++ entry point
    out << "int main(int argc, char** argv) {\n";
    out << "    (void)argc; (void)argv;\n";

    std::unordered_map<std::string, std::string> topEnv;
    for (const auto& s : program.topLevelStmts) {
        emitStmt(out, s.get(), 1, topEnv);
    }

    const FunctionDecl* mainFn = nullptr;
    for (const auto& fn : program.functions) {
        if (fn.name == "main") {
            mainFn = &fn;
            break;
        }
    }
    bool mainReturnsInt = false;
    if (mainFn) {
        std::string mainName = mainFn->ns.empty() ? mainFn->name : mainFn->ns + "." + mainFn->name;
        out << "    ";
        const std::string& retType = fnReturnTypes_.at(mainName);
        mainReturnsInt = (retType == "long long" || retType == "int");
        if (mainReturnsInt) out << "return static_cast<int>(";
        out << fnCppNames_.at(mainName) << "(";
        if (mainFn->params.size() == 1) {
            std::string pt = mainFn->params[0].typeName;
            if (pt == "int") {
                out << "argc > 1 ? std::stoll(argv[1]) : 0LL";
            } else {
                out << "argc > 1 ? std::string(argv[1]) : std::string(\"\")";
            }
        }
        out << ")";
        if (mainReturnsInt) out << ")";
        out << ";\n";
    }
    if (!mainReturnsInt) {
        out << "    return 0;\n";
    }
    out << "}\n";

    return out.str();
}

} // namespace o
