#pragma once

#include "ast.hpp"

#include <string>
#include <unordered_map>
#include <unordered_set>

namespace o {

class CodeGenerator {
public:
    std::string generate(const Program& program);

private:
    std::unordered_map<std::string, std::string> fnReturnTypes_;
    std::unordered_map<std::string, std::string> fnCppNames_;
    std::unordered_map<std::string, const ClassDecl*> classes_;
    std::unordered_map<std::string, std::string> classCppNames_;
    std::unordered_map<std::string, std::string> typeAliases_;
    std::unordered_map<std::string, std::string> nsAliases_;
    std::unordered_set<std::string> knownNamespaces_;
    std::string currentClass_;
    std::unordered_set<std::string> currentClassMethods_;
    std::string currentReturnOType_;
    std::string currentMatchReturnType_;
    size_t tempCounter_ = 0;

    static std::string mangleNs(const std::string& ns);
    std::string expandNsAlias(const std::string& name) const;
    std::string resolveType(const std::string& oType) const;
    std::string mapType(const std::string& oType) const;
    std::string mapTypeChecked(const std::string& oType, int line) const;
    std::string cppToOType(const std::string& cppType) const;
    std::string inferOType(const Expr* expr,
                           const std::unordered_map<std::string, std::string>& oEnv) const;
    void checkAssignable(const std::string& expected, const std::string& actual,
                         int line, const std::string& context) const;
    std::string inferExprType(const Expr* expr,
                              const std::unordered_map<std::string, std::string>& env) const;
    std::string inferBlockReturnType(const BlockStmt* block,
                                     const std::unordered_map<std::string, std::string>& env) const;
    std::string inferMatchType(const MatchExpr* expr,
                               const std::unordered_map<std::string, std::string>& env) const;

    void emitPreamble(std::ostringstream& out, bool withDb, bool withHttp,
                      bool withJson, bool withRegex, bool withEnv, bool withDates) const;
    void emitClassForwardDecls(std::ostringstream& out, const Program& program) const;
    void emitClass(std::ostringstream& out, const ClassDecl& cls);
    void emitFunctionDecl(std::ostringstream& out, const FunctionDecl& fn) const;
    std::string emitParamDefault(const Param& param, int line) const;
    void emitFunction(std::ostringstream& out, const FunctionDecl& fn);

    void emitStmt(std::ostringstream& out, const Stmt* stmt, int indent,
                  std::unordered_map<std::string, std::string>& env);
    void emitBlock(std::ostringstream& out, const BlockStmt* block, int indent,
                   std::unordered_map<std::string, std::string>& env);
    std::string emitExpr(const Expr* expr,
                         const std::unordered_map<std::string, std::string>& env);

    static std::string escapeCppString(const std::string& s);
    static std::string indentStr(int indent);
};

} // namespace o
