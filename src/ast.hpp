#pragma once

#include "token.hpp"

#include <memory>
#include <string>
#include <vector>

namespace o {

struct Expr {
    int line = 1;
    int col = 1;
    virtual ~Expr() = default;
};

struct Stmt {
    int line = 1;
    int col = 1;
    virtual ~Stmt() = default;
};

using ExprPtr = std::unique_ptr<Expr>;
using StmtPtr = std::unique_ptr<Stmt>;

struct IntLitExpr : Expr {
    long long value;
    explicit IntLitExpr(long long v) : value(v) {}
};

struct FloatLitExpr : Expr {
    double value;
    explicit FloatLitExpr(double v) : value(v) {}
};

struct BoolLitExpr : Expr {
    bool value;
    explicit BoolLitExpr(bool v) : value(v) {}
};

struct StringLitExpr : Expr {
    std::string value;
    explicit StringLitExpr(std::string v) : value(std::move(v)) {}
};

struct NullLitExpr : Expr {};

struct InterpPart {
    bool isVar = false;
    std::string text; // literal text or variable/member expression
};

struct InterpStringExpr : Expr {
    std::vector<InterpPart> parts;
};

struct VarExpr : Expr {
    std::string name;
    explicit VarExpr(std::string n) : name(std::move(n)) {}
};

struct ThisExpr : Expr {};

struct UnaryExpr : Expr {
    TokenType op;
    ExprPtr operand;
    bool isPostfix = false;
};

struct BinaryExpr : Expr {
    TokenType op;
    ExprPtr left;
    ExprPtr right;
};

struct TernaryExpr : Expr {
    ExprPtr condition;
    ExprPtr thenExpr;
    ExprPtr elseExpr;
};

struct NullCoalesceExpr : Expr {
    ExprPtr left;
    ExprPtr right;
};

struct NullCheckExpr : Expr {
    ExprPtr operand;
    bool negated = false;
};

struct CastExpr : Expr {
    std::string targetType; // canonical: integer, float, string, boolean
    ExprPtr operand;
};

struct InputExpr : Expr {
    ExprPtr prompt; // optional
};

struct ArrayLitExpr : Expr {
    std::vector<ExprPtr> elements;
};

struct IndexExpr : Expr {
    ExprPtr target;
    ExprPtr index;
};

struct CallExpr : Expr {
    ExprPtr callee;
    std::vector<ExprPtr> args;
};

struct MemberExpr : Expr {
    ExprPtr object;
    std::string member;
};

struct NewExpr : Expr {
    std::string className;
    std::vector<ExprPtr> args;
};

struct AssignExpr : Expr {
    TokenType op = TokenType::OP_ASSIGN;
    ExprPtr target; // VarExpr, MemberExpr, or IndexExpr
    ExprPtr value;
};

// Statements

struct VarDeclStmt : Stmt {
    std::string typeName; // empty if inferred
    std::string name;
    ExprPtr initializer;
};

struct ExprStmt : Stmt {
    ExprPtr expr;
};

struct PrintStmt : Stmt {
    ExprPtr expr;
};

struct WaitStmt : Stmt {
    ExprPtr durationMs;
};

struct ReturnStmt : Stmt {
    ExprPtr value; // nullptr if bare return;
};

struct BlockStmt : Stmt {
    std::vector<StmtPtr> statements;
};

struct MatchArm {
    std::vector<ExprPtr> conditions;
    ExprPtr value;
    std::unique_ptr<BlockStmt> block;
    bool isDefault = false;
};

struct MatchExpr : Expr {
    ExprPtr subject;
    std::vector<MatchArm> arms;
    bool isStatement = false;
};

struct IfStmt : Stmt {
    ExprPtr condition;
    StmtPtr thenBranch;
    StmtPtr elseBranch; // nullptr if no else
};

struct WhileStmt : Stmt {
    ExprPtr condition;
    StmtPtr body;
};

struct ForEachStmt : Stmt {
    ExprPtr collection;
    std::string keyName;
    std::string itemType; // optional canonical type, empty if inferred (OValue)
    std::string itemName;
    StmtPtr body;
};

struct CatchClause {
    std::string name;
    std::string typeName;
    std::unique_ptr<BlockStmt> body;
};

struct TryStmt : Stmt {
    std::unique_ptr<BlockStmt> tryBody;
    std::unique_ptr<CatchClause> catchClause;
    std::unique_ptr<BlockStmt> finallyBody;
};

struct ThrowStmt : Stmt {
    ExprPtr value;
};

// Declarations

enum class AccessModifier {
    Public,
    Protected,
    Private
};

struct Param {
    std::string typeName;
    std::string name;
    ExprPtr defaultValue;
};

struct FunctionDecl {
    std::string name;
    std::string ns;
    std::vector<Param> params;
    std::string returnType; // empty if inferred
    std::unique_ptr<BlockStmt> body;
    AccessModifier access = AccessModifier::Public;
    int line = 1;
};

struct FieldDecl {
    std::string typeName;
    std::string name;
    ExprPtr initializer;
    AccessModifier access = AccessModifier::Public;
    int line = 1;
};

struct ClassDecl {
    std::string name;
    std::string ns;
    std::string baseClass;
    bool isSingleton = false;
    std::vector<FieldDecl> fields;
    std::vector<FunctionDecl> methods;
    int line = 1;
};

struct TypeAliasDecl {
    std::string name;
    std::string ns;
    std::string targetType;
    int line = 1;
};

struct UseDecl {
    std::vector<std::string> pathSegments;
    std::string alias;
    int line = 1;
};

struct Program {
    std::string namespaceName;
    std::vector<UseDecl> uses;
    std::vector<std::string> includes;
    std::vector<TypeAliasDecl> typeAliases;
    std::vector<ClassDecl> classes;
    std::vector<FunctionDecl> functions;
    std::vector<StmtPtr> topLevelStmts;
};

} // namespace o
