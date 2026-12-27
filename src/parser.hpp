#pragma once

#include "ast.hpp"
#include "token.hpp"

#include <vector>

namespace o {

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    Program parseProgram();

private:
    std::vector<Token> tokens_;
    size_t pos_ = 0;
    bool stopAtAssign_ = false;

    const Token& peek(size_t offset = 0) const;
    const Token& previous() const;
    bool isAtEnd() const;
    bool check(TokenType type) const;
    bool match(TokenType type);
    const Token& advance();
    const Token& expect(TokenType type, const std::string& message);

    [[noreturn]] void error(const Token& tok, const std::string& message) const;

    bool isBuiltinTypeToken(TokenType t) const;
    std::string canonicalTypeFromToken(const Token& tok) const;
    bool isTypedVarStart() const;
    std::string parseQualifiedIdent();
    std::string parseTypeName();

    FunctionDecl parseFunction(AccessModifier access = AccessModifier::Public);
    ClassDecl parseClass();
    StmtPtr parseStatement();
    StmtPtr parseVarDecl();
    StmtPtr parseTypedVarDecl();
    StmtPtr parseIf();
    StmtPtr parseWhile();
    StmtPtr parseFor();
    std::unique_ptr<MatchExpr> parseMatch(bool isStatement);
    ExprPtr parseMatchArmValue();
    StmtPtr parsePrint();
    StmtPtr parseWait();
    StmtPtr parseReturn();
    StmtPtr parseTry();
    StmtPtr parseThrow();
    std::unique_ptr<BlockStmt> parseBlock();
    StmtPtr parseExprOrAssignStmt();

    ExprPtr parseExpression();
    ExprPtr parseTernary();
    ExprPtr parseNullCoalesce();
    ExprPtr parseOr();
    ExprPtr parseAnd();
    ExprPtr parseEquality();
    ExprPtr parseComparison();
    ExprPtr parseTerm();
    ExprPtr parseFactor();
    ExprPtr parseUnary();
    ExprPtr parsePostfix();
    ExprPtr parsePrimary();
    ExprPtr parseInterpString(const Token& tok);
};

} // namespace o
