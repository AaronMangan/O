#include "parser.hpp"

#include <cctype>
#include <sstream>
#include <stdexcept>

namespace o {

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

const Token& Parser::peek(size_t offset) const {
    if (pos_ + offset >= tokens_.size()) return tokens_.back();
    return tokens_[pos_ + offset];
}

const Token& Parser::previous() const {
    return tokens_[pos_ > 0 ? pos_ - 1 : 0];
}

bool Parser::isAtEnd() const {
    return peek().type == TokenType::END_OF_FILE;
}

bool Parser::check(TokenType type) const {
    if (isAtEnd()) return false;
    return peek().type == type;
}

bool Parser::match(TokenType type) {
    if (check(type)) {
        advance();
        return true;
    }
    return false;
}

const Token& Parser::advance() {
    if (!isAtEnd()) ++pos_;
    return previous();
}

const Token& Parser::expect(TokenType type, const std::string& message) {
    if (check(type)) return advance();
    error(peek(), message);
}

void Parser::error(const Token& tok, const std::string& message) const {
    std::ostringstream ss;
    ss << "Parse error at line " << tok.line << ", column " << tok.column
       << " (near '" << tok.lexeme << "'): " << message;
    throw std::runtime_error(ss.str());
}

bool Parser::isBuiltinTypeToken(TokenType t) const {
    return t == TokenType::TYPE_INTEGER || t == TokenType::TYPE_FLOAT ||
           t == TokenType::TYPE_STRING || t == TokenType::TYPE_BOOLEAN ||
           t == TokenType::TYPE_ARRAY || t == TokenType::TYPE_OBJECT;
}

std::string Parser::canonicalTypeFromToken(const Token& tok) const {
    switch (tok.type) {
        case TokenType::TYPE_INTEGER: return "integer";
        case TokenType::TYPE_FLOAT: return "float";
        case TokenType::TYPE_STRING: return "string";
        case TokenType::TYPE_BOOLEAN: return "boolean";
        case TokenType::TYPE_ARRAY: return "array";
        case TokenType::TYPE_OBJECT: return "object";
        default: return tok.lexeme;
    }
}

bool Parser::isTypedVarStart() const {
    if (isBuiltinTypeToken(peek().type)) {
        size_t next = (peek(1).type == TokenType::OP_QUESTION) ? 2 : 1;
        return peek(next).type == TokenType::IDENT;
    }
    if (peek().type == TokenType::IDENT) {
        size_t i = 1;
        while (peek(i).type == TokenType::DOT && peek(i + 1).type == TokenType::IDENT) {
            i += 2;
        }
        if (peek(i).type == TokenType::OP_QUESTION) ++i;
        if (peek(i).type == TokenType::IDENT) {
            return true;
        }
    }
    return false;
}

std::string Parser::parseQualifiedIdent() {
    std::string result = expect(TokenType::IDENT, "Expected identifier").lexeme;
    while (match(TokenType::DOT)) {
        result += ".";
        result += expect(TokenType::IDENT, "Expected identifier after '.'").lexeme;
    }
    return result;
}

std::string Parser::parseTypeName() {
    std::string t;
    if (isBuiltinTypeToken(peek().type)) {
        t = canonicalTypeFromToken(advance());
    } else {
        t = parseQualifiedIdent();
    }
    if (match(TokenType::OP_QUESTION)) {
        t += "?";
    }
    return t;
}

Program Parser::parseProgram() {
    Program prog;
    std::string currentNs;
    while (!isAtEnd()) {
        if (match(TokenType::KW_INCLUDE)) {
            const Token& pathTok = expect(TokenType::STRING_LIT, "Expected file path string after 'include'");
            expect(TokenType::SEMICOLON, "Expected ';' after include statement");
            prog.includes.push_back(pathTok.lexeme);
        } else if (match(TokenType::KW_NAMESPACE)) {
            std::string nsName = parseQualifiedIdent();
            if (match(TokenType::LBRACE)) {
                while (!check(TokenType::RBRACE) && !isAtEnd()) {
                    if (match(TokenType::KW_TYPE)) {
                        const Token& nameTok = expect(TokenType::IDENT, "Expected type alias name after 'type'");
                        expect(TokenType::OP_ASSIGN, "Expected '=' after type alias name");
                        TypeAliasDecl ta;
                        ta.name = nameTok.lexeme;
                        ta.ns = nsName;
                        ta.line = nameTok.line;
                        if (isBuiltinTypeToken(peek().type)) {
                            ta.targetType = canonicalTypeFromToken(advance());
                        } else {
                            ta.targetType = parseQualifiedIdent();
                        }
                        expect(TokenType::SEMICOLON, "Expected ';' after type alias declaration");
                        prog.typeAliases.push_back(std::move(ta));
                    } else if (match(TokenType::KW_FUNCTION)) {
                        FunctionDecl fn = parseFunction();
                        fn.ns = nsName;
                        prog.functions.push_back(std::move(fn));
                    } else if (match(TokenType::KW_CLASS)) {
                        ClassDecl cls = parseClass();
                        cls.ns = nsName;
                        prog.classes.push_back(std::move(cls));
                    } else if (match(TokenType::KW_SINGLETON)) {
                        expect(TokenType::KW_CLASS, "Expected 'class' after 'singleton'");
                        ClassDecl cls = parseClass();
                        cls.ns = nsName;
                        cls.isSingleton = true;
                        prog.classes.push_back(std::move(cls));
                    } else {
                        prog.topLevelStmts.push_back(parseStatement());
                    }
                }
                expect(TokenType::RBRACE, "Expected '}' after namespace block");
            } else {
                expect(TokenType::SEMICOLON, "Expected ';' or '{' after namespace name");
                currentNs = nsName;
                if (prog.namespaceName.empty()) {
                    prog.namespaceName = nsName;
                }
            }
        } else if (match(TokenType::KW_USE)) {
            UseDecl u;
            u.line = previous().line;
            u.pathSegments.push_back(expect(TokenType::IDENT, "Expected namespace or module name after 'use'").lexeme);
            while (match(TokenType::DOT)) {
                u.pathSegments.push_back(expect(TokenType::IDENT, "Expected identifier after '.' in 'use'").lexeme);
            }
            if ((check(TokenType::OP_ASSIGN) && peek().lexeme == "as") ||
                (check(TokenType::IDENT) && peek().lexeme == "as")) {
                advance();
                u.alias = expect(TokenType::IDENT, "Expected alias name after 'as'").lexeme;
            }
            expect(TokenType::SEMICOLON, "Expected ';' after 'use' statement");
            prog.uses.push_back(std::move(u));
        } else if (match(TokenType::KW_TYPE)) {
            const Token& nameTok = expect(TokenType::IDENT, "Expected type alias name after 'type'");
            expect(TokenType::OP_ASSIGN, "Expected '=' after type alias name");
            TypeAliasDecl ta;
            ta.name = nameTok.lexeme;
            ta.ns = currentNs;
            ta.line = nameTok.line;
            if (isBuiltinTypeToken(peek().type)) {
                ta.targetType = canonicalTypeFromToken(advance());
            } else {
                ta.targetType = parseQualifiedIdent();
            }
            expect(TokenType::SEMICOLON, "Expected ';' after type alias declaration");
            prog.typeAliases.push_back(std::move(ta));
        } else if (match(TokenType::KW_FUNCTION)) {
            FunctionDecl fn = parseFunction();
            fn.ns = currentNs;
            prog.functions.push_back(std::move(fn));
        } else if (match(TokenType::KW_CLASS)) {
            ClassDecl cls = parseClass();
            cls.ns = currentNs;
            prog.classes.push_back(std::move(cls));
        } else if (match(TokenType::KW_SINGLETON)) {
            expect(TokenType::KW_CLASS, "Expected 'class' after 'singleton'");
            ClassDecl cls = parseClass();
            cls.ns = currentNs;
            cls.isSingleton = true;
            prog.classes.push_back(std::move(cls));
        } else {
            prog.topLevelStmts.push_back(parseStatement());
        }
    }
    return prog;
}

FunctionDecl Parser::parseFunction(AccessModifier access) {
    FunctionDecl fn;
    fn.access = access;

    // Support optional return type before function/method name: e.g. `method string getName()` or `method string? find()`
    if (isBuiltinTypeToken(peek().type)) {
        fn.returnType = parseTypeName();
    } else if (peek().type == TokenType::KW_THIS) {
        advance();
        fn.returnType = "this";
    } else if (peek().type == TokenType::IDENT &&
               (peek(1).type == TokenType::IDENT ||
                (peek(1).type == TokenType::OP_QUESTION && peek(2).type == TokenType::IDENT))) {
        fn.returnType = parseTypeName();
    }

    const Token& nameTok = expect(TokenType::IDENT, "Expected function name");
    fn.name = nameTok.lexeme;
    fn.line = nameTok.line;

    expect(TokenType::LPAREN, "Expected '(' after function name");
    if (!check(TokenType::RPAREN)) {
        bool hasDefault = false;
        do {
            Param param;
            if (isBuiltinTypeToken(peek().type)) {
                param.typeName = parseTypeName();
                const Token& pName = expect(TokenType::IDENT, "Expected parameter name after type");
                param.name = pName.lexeme;
            } else {
                const Token& first = expect(TokenType::IDENT, "Expected parameter type or name");
                if (match(TokenType::OP_QUESTION)) {
                    const Token& pName = expect(TokenType::IDENT, "Expected parameter name after type");
                    param.typeName = first.lexeme + "?";
                    param.name = pName.lexeme;
                } else if (check(TokenType::IDENT)) {
                    const Token& second = advance();
                    param.typeName = first.lexeme;
                    param.name = second.lexeme;
                } else {
                    param.name = first.lexeme;
                }
            }
            if (match(TokenType::OP_ASSIGN)) {
                param.defaultValue = parseExpression();
                const Expr* value = param.defaultValue.get();
                bool literal = dynamic_cast<const IntLitExpr*>(value) ||
                               dynamic_cast<const FloatLitExpr*>(value) ||
                               dynamic_cast<const BoolLitExpr*>(value) ||
                               dynamic_cast<const StringLitExpr*>(value) ||
                               dynamic_cast<const NullLitExpr*>(value);
                if (auto* unary = dynamic_cast<const UnaryExpr*>(value)) {
                    literal = unary->op == TokenType::OP_MINUS &&
                              (dynamic_cast<const IntLitExpr*>(unary->operand.get()) ||
                               dynamic_cast<const FloatLitExpr*>(unary->operand.get()));
                }
                if (!literal) error(previous(), "Default parameter value must be a literal");
                hasDefault = true;
            } else if (hasDefault) {
                error(peek(), "Required parameter cannot follow a default parameter");
            }
            fn.params.push_back(std::move(param));
        } while (match(TokenType::COMMA));
    }
    expect(TokenType::RPAREN, "Expected ')' after parameters");

    if (match(TokenType::OP_COLON)) {
        if (match(TokenType::KW_THIS)) {
            fn.returnType = "this";
        } else {
            fn.returnType = parseTypeName();
        }
    }

    expect(TokenType::LBRACE, "Expected '{' before function body");
    fn.body = parseBlock();
    return fn;
}

ClassDecl Parser::parseClass() {
    ClassDecl cls;
    const Token& nameTok = expect(TokenType::IDENT, "Expected class name");
    cls.name = nameTok.lexeme;
    cls.line = nameTok.line;

    if (match(TokenType::KW_EXTENDS)) {
        cls.baseClass = parseQualifiedIdent();
    }

    expect(TokenType::LBRACE, "Expected '{' before class body");
    while (!check(TokenType::RBRACE) && !isAtEnd()) {
        AccessModifier access = AccessModifier::Public;
        if (match(TokenType::KW_PUBLIC)) {
            access = AccessModifier::Public;
        } else if (match(TokenType::KW_PROTECTED)) {
            access = AccessModifier::Protected;
        } else if (match(TokenType::KW_PRIVATE)) {
            access = AccessModifier::Private;
        }

        if (match(TokenType::KW_FUNCTION)) {
            cls.methods.push_back(parseFunction(access));
        } else if (match(TokenType::KW_SET)) {
            FieldDecl field;
            field.access = access;
            if (isBuiltinTypeToken(peek().type)) {
                field.typeName = parseTypeName();
                const Token& fName = expect(TokenType::IDENT, "Expected field name after type");
                field.name = fName.lexeme;
                field.line = fName.line;
            } else {
                const Token& first = expect(TokenType::IDENT, "Expected field type or name");
                if (match(TokenType::OP_QUESTION)) {
                    field.typeName = first.lexeme + "?";
                    field.name = expect(TokenType::IDENT, "Expected field name after type").lexeme;
                } else if (check(TokenType::IDENT)) {
                    field.typeName = first.lexeme;
                    field.name = advance().lexeme;
                } else {
                    field.name = first.lexeme;
                }
                field.line = first.line;
            }
            if (match(TokenType::OP_ASSIGN)) {
                field.initializer = parseExpression();
            }
            expect(TokenType::SEMICOLON, "Expected ';' after field declaration");
            cls.fields.push_back(std::move(field));
        } else if (isTypedVarStart()) {
            FieldDecl field;
            field.access = access;
            field.typeName = parseTypeName();
            const Token& fName = expect(TokenType::IDENT, "Expected field name after type");
            field.name = fName.lexeme;
            field.line = fName.line;
            if (match(TokenType::OP_ASSIGN)) {
                field.initializer = parseExpression();
            }
            expect(TokenType::SEMICOLON, "Expected ';' after field declaration");
            cls.fields.push_back(std::move(field));
        } else {
            error(peek(), "Expected field or method declaration in class body");
        }
    }
    expect(TokenType::RBRACE, "Expected '}' after class body");
    return cls;
}

StmtPtr Parser::parseStatement() {
    if (match(TokenType::KW_SET)) return parseVarDecl();
    if (isTypedVarStart()) return parseTypedVarDecl();
    if (match(TokenType::KW_IF)) return parseIf();
    if (match(TokenType::KW_WHILE)) return parseWhile();
    if (match(TokenType::KW_FOR)) return parseFor();
    if (match(TokenType::KW_MATCH)) {
        auto stmt = std::make_unique<ExprStmt>();
        stmt->line = previous().line;
        stmt->col = previous().column;
        stmt->expr = parseMatch(true);
        match(TokenType::SEMICOLON);
        return stmt;
    }
    if (match(TokenType::KW_PRINT)) return parsePrint();
    if (match(TokenType::KW_WAIT)) return parseWait();
    if (match(TokenType::KW_RETURN)) return parseReturn();
    if (match(TokenType::KW_TRY)) return parseTry();
    if (match(TokenType::KW_THROW)) return parseThrow();
    if (match(TokenType::LBRACE)) return parseBlock();
    return parseExprOrAssignStmt();
}

StmtPtr Parser::parseTypedVarDecl() {
    auto stmt = std::make_unique<VarDeclStmt>();
    stmt->typeName = parseTypeName();
    const Token& nameTok = expect(TokenType::IDENT, "Expected variable name after type");
    stmt->name = nameTok.lexeme;
    stmt->line = nameTok.line;
    stmt->col = nameTok.column;

    expect(TokenType::OP_ASSIGN, "Expected '=' or 'as' in variable declaration");
    stmt->initializer = parseExpression();
    expect(TokenType::SEMICOLON, "Expected ';' after variable declaration");
    return stmt;
}

StmtPtr Parser::parseVarDecl() {
    auto stmt = std::make_unique<VarDeclStmt>();
    if (isBuiltinTypeToken(peek().type) || isTypedVarStart()) {
        const Token& first = peek();
        stmt->typeName = parseTypeName();
        const Token& nameTok = expect(TokenType::IDENT, "Expected variable name after type");
        stmt->name = nameTok.lexeme;
        stmt->line = first.line;
        stmt->col = first.column;
    } else {
        const Token& first = expect(TokenType::IDENT, "Expected variable name or type");
        stmt->line = first.line;
        stmt->col = first.column;
        stmt->name = first.lexeme;
    }

    expect(TokenType::OP_ASSIGN, "Expected '=' or 'as' in variable declaration");
    stmt->initializer = parseExpression();
    expect(TokenType::SEMICOLON, "Expected ';' after variable declaration");
    return stmt;
}

StmtPtr Parser::parseIf() {
    auto stmt = std::make_unique<IfStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;

    expect(TokenType::LPAREN, "Expected '(' after 'if'");
    stmt->condition = parseExpression();
    expect(TokenType::RPAREN, "Expected ')' after condition");

    stmt->thenBranch = parseStatement();
    if (match(TokenType::KW_ELSE)) {
        stmt->elseBranch = parseStatement();
    }
    return stmt;
}

StmtPtr Parser::parseWhile() {
    auto stmt = std::make_unique<WhileStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;

    expect(TokenType::LPAREN, "Expected '(' after 'while'");
    stmt->condition = parseExpression();
    expect(TokenType::RPAREN, "Expected ')' after condition");

    stmt->body = parseStatement();
    return stmt;
}

StmtPtr Parser::parseFor() {
    auto stmt = std::make_unique<ForEachStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;

    expect(TokenType::LPAREN, "Expected '(' after 'for'");
    bool prevStop = stopAtAssign_;
    stopAtAssign_ = true;
    stmt->collection = parseExpression();
    stopAtAssign_ = prevStop;

    if (match(TokenType::OP_ASSIGN) || match(TokenType::OP_COLON)) {
        // 'as', '=', or ':'
    } else if (check(TokenType::IDENT) && (peek().lexeme == "as" || peek().lexeme == "in")) {
        advance();
    } else {
        error(peek(), "Expected 'as' (or ':') after array expression in 'for' loop");
    }

    if (check(TokenType::IDENT) &&
        (peek(1).type == TokenType::OP_ARROW ||
         (peek(1).type == TokenType::OP_ASSIGN && peek(2).type == TokenType::OP_GT))) {
        stmt->keyName = advance().lexeme;
        if (!match(TokenType::OP_ARROW)) {
            advance();
            advance();
        }
    }

    if (isBuiltinTypeToken(peek().type)) {
        stmt->itemType = canonicalTypeFromToken(advance());
    }
    const Token& itemTok = expect(TokenType::IDENT, "Expected loop variable name in 'for' loop");
    stmt->itemName = itemTok.lexeme;

    expect(TokenType::RPAREN, "Expected ')' after 'for' clause");
    stmt->body = parseStatement();
    return stmt;
}

ExprPtr Parser::parseMatchArmValue() {
    size_t savedPos = pos_;
    ExprPtr lhs = parsePostfix();
    bool isLvalue = dynamic_cast<VarExpr*>(lhs.get()) ||
                    dynamic_cast<MemberExpr*>(lhs.get()) ||
                    dynamic_cast<IndexExpr*>(lhs.get());
    if (isLvalue && (match(TokenType::OP_ASSIGN) ||
                     match(TokenType::OP_PLUS_ASSIGN) || match(TokenType::OP_MINUS_ASSIGN) ||
                     match(TokenType::OP_STAR_ASSIGN) || match(TokenType::OP_SLASH_ASSIGN))) {
        auto assign = std::make_unique<AssignExpr>();
        assign->line = lhs->line;
        assign->col = lhs->col;
        assign->op = previous().type;
        assign->target = std::move(lhs);
        assign->value = parseExpression();
        return assign;
    }
    pos_ = savedPos;
    return parseExpression();
}

std::unique_ptr<MatchExpr> Parser::parseMatch(bool isStatement) {
    auto node = std::make_unique<MatchExpr>();
    node->line = previous().line;
    node->col = previous().column;
    node->isStatement = isStatement;
    expect(TokenType::LPAREN, "Expected '(' after 'match'");
    node->subject = parseExpression();
    expect(TokenType::RPAREN, "Expected ')' after match subject");
    expect(TokenType::LBRACE, "Expected '{' after match subject");
    bool hasDefault = false;
    while (!check(TokenType::RBRACE) && !isAtEnd()) {
        MatchArm arm;
        if (match(TokenType::KW_DEFAULT)) {
            if (hasDefault) error(previous(), "Duplicate default match arm");
            arm.isDefault = true;
            hasDefault = true;
        } else {
            arm.conditions.push_back(parseExpression());
            while (match(TokenType::COMMA)) arm.conditions.push_back(parseExpression());
        }
        expect(TokenType::OP_ARROW, "Expected '=>' after match condition");
        if (match(TokenType::LBRACE)) arm.block = parseBlock();
        else arm.value = parseMatchArmValue();
        node->arms.push_back(std::move(arm));
        if (!match(TokenType::COMMA)) break;
    }
    expect(TokenType::RBRACE, "Expected '}' after match arms");
    if (!isStatement && !hasDefault) error(previous(), "Match expression requires a default arm");
    return node;
}

StmtPtr Parser::parsePrint() {
    auto stmt = std::make_unique<PrintStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;
    stmt->expr = parseExpression();
    expect(TokenType::SEMICOLON, "Expected ';' after print statement");
    return stmt;
}

StmtPtr Parser::parseWait() {
    auto stmt = std::make_unique<WaitStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;
    stmt->durationMs = parseExpression();
    expect(TokenType::SEMICOLON, "Expected ';' after wait statement");
    return stmt;
}

StmtPtr Parser::parseReturn() {
    auto stmt = std::make_unique<ReturnStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;
    if (!check(TokenType::SEMICOLON)) {
        stmt->value = parseExpression();
    }
    expect(TokenType::SEMICOLON, "Expected ';' after return statement");
    return stmt;
}

StmtPtr Parser::parseTry() {
    auto stmt = std::make_unique<TryStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;
    expect(TokenType::LBRACE, "Expected '{' after 'try'");
    stmt->tryBody = parseBlock();

    if (match(TokenType::KW_CATCH)) {
        auto clause = std::make_unique<CatchClause>();
        if (match(TokenType::LPAREN)) {
            if (!check(TokenType::RPAREN)) {
                if (peek(1).type == TokenType::IDENT) {
                    clause->typeName = advance().lexeme;
                    clause->name = expect(TokenType::IDENT, "Expected catch parameter name").lexeme;
                } else {
                    clause->name = expect(TokenType::IDENT, "Expected catch parameter name").lexeme;
                }
            }
            expect(TokenType::RPAREN, "Expected ')' after catch parameter");
        }
        expect(TokenType::LBRACE, "Expected '{' after 'catch'");
        clause->body = parseBlock();
        stmt->catchClause = std::move(clause);
    }

    if (match(TokenType::KW_FINALLY)) {
        expect(TokenType::LBRACE, "Expected '{' after 'finally'");
        stmt->finallyBody = parseBlock();
    }

    if (!stmt->catchClause && !stmt->finallyBody) {
        error(previous(), "Expected 'catch' or 'finally' after 'try'");
    }
    return stmt;
}

StmtPtr Parser::parseThrow() {
    auto stmt = std::make_unique<ThrowStmt>();
    stmt->line = previous().line;
    stmt->col = previous().column;
    if (check(TokenType::SEMICOLON)) {
        error(peek(), "Expected a value after 'throw'");
    }
    stmt->value = parseExpression();
    expect(TokenType::SEMICOLON, "Expected ';' after throw statement");
    return stmt;
}

std::unique_ptr<BlockStmt> Parser::parseBlock() {
    auto block = std::make_unique<BlockStmt>();
    block->line = previous().line;
    block->col = previous().column;

    while (!check(TokenType::RBRACE) && !isAtEnd()) {
        block->statements.push_back(parseStatement());
    }
    expect(TokenType::RBRACE, "Expected '}' after block");
    return block;
}

StmtPtr Parser::parseExprOrAssignStmt() {
    size_t savedPos = pos_;
    ExprPtr lhs = parsePostfix();
    bool isLvalue = dynamic_cast<VarExpr*>(lhs.get()) ||
                    dynamic_cast<MemberExpr*>(lhs.get()) ||
                    dynamic_cast<IndexExpr*>(lhs.get());
    if (isLvalue && (match(TokenType::OP_ASSIGN) || match(TokenType::OP_EQ) ||
                     match(TokenType::OP_PLUS_ASSIGN) || match(TokenType::OP_MINUS_ASSIGN) ||
                     match(TokenType::OP_STAR_ASSIGN) || match(TokenType::OP_SLASH_ASSIGN))) {
        TokenType opUsed = previous().type;
        ExprPtr value = parseExpression();
        if (opUsed != TokenType::OP_EQ || check(TokenType::SEMICOLON)) {
            expect(TokenType::SEMICOLON, "Expected ';' after assignment");
            auto assign = std::make_unique<AssignExpr>();
            assign->line = lhs->line;
            assign->col = lhs->col;
            assign->op = (opUsed == TokenType::OP_EQ) ? TokenType::OP_ASSIGN : opUsed;
            assign->target = std::move(lhs);
            assign->value = std::move(value);
            auto stmt = std::make_unique<ExprStmt>();
            stmt->line = assign->line;
            stmt->col = assign->col;
            stmt->expr = std::move(assign);
            return stmt;
        }
    }

    pos_ = savedPos;
    ExprPtr expr = parseExpression();
    expect(TokenType::SEMICOLON, "Expected ';' after expression");
    auto stmt = std::make_unique<ExprStmt>();
    stmt->line = expr->line;
    stmt->col = expr->col;
    stmt->expr = std::move(expr);
    return stmt;
}

ExprPtr Parser::parseExpression() {
    return parseTernary();
}

ExprPtr Parser::parseTernary() {
    ExprPtr cond = parseNullCoalesce();
    if (match(TokenType::OP_QUESTION)) {
        ExprPtr thenExpr = parseExpression();
        expect(TokenType::OP_COLON, "Expected ':' in ternary expression");
        ExprPtr elseExpr = parseTernary();
        auto node = std::make_unique<TernaryExpr>();
        node->line = cond->line;
        node->col = cond->col;
        node->condition = std::move(cond);
        node->thenExpr = std::move(thenExpr);
        node->elseExpr = std::move(elseExpr);
        return node;
    }
    return cond;
}

ExprPtr Parser::parseNullCoalesce() {
    ExprPtr expr = parseOr();
    while (match(TokenType::OP_NULL_COALESCE)) {
        ExprPtr right = parseOr();
        auto node = std::make_unique<NullCoalesceExpr>();
        node->line = expr->line;
        node->col = expr->col;
        node->left = std::move(expr);
        node->right = std::move(right);
        expr = std::move(node);
    }
    return expr;
}

ExprPtr Parser::parseOr() {
    ExprPtr expr = parseAnd();
    while (match(TokenType::OP_OR)) {
        TokenType op = previous().type;
        ExprPtr right = parseAnd();
        auto node = std::make_unique<BinaryExpr>();
        node->line = expr->line;
        node->col = expr->col;
        node->op = op;
        node->left = std::move(expr);
        node->right = std::move(right);
        expr = std::move(node);
    }
    return expr;
}

ExprPtr Parser::parseAnd() {
    ExprPtr expr = parseEquality();
    while (match(TokenType::OP_AND)) {
        TokenType op = previous().type;
        ExprPtr right = parseEquality();
        auto node = std::make_unique<BinaryExpr>();
        node->line = expr->line;
        node->col = expr->col;
        node->op = op;
        node->left = std::move(expr);
        node->right = std::move(right);
        expr = std::move(node);
    }
    return expr;
}

ExprPtr Parser::parseEquality() {
    ExprPtr expr = parseComparison();
    while (true) {
        if (check(TokenType::OP_IS_NULL) || check(TokenType::OP_IS_NOT_NULL)) {
            TokenType op = advance().type;
            auto node = std::make_unique<NullCheckExpr>();
            node->line = expr->line;
            node->col = expr->col;
            node->operand = std::move(expr);
            node->negated = (op == TokenType::OP_IS_NOT_NULL);
            expr = std::move(node);
            continue;
        }
        if (check(TokenType::OP_NOT) && peek(1).type == TokenType::KW_NULL) {
            advance(); // OP_NOT
            advance(); // KW_NULL
            auto node = std::make_unique<NullCheckExpr>();
            node->line = expr->line;
            node->col = expr->col;
            node->operand = std::move(expr);
            node->negated = true;
            expr = std::move(node);
            continue;
        }
        if (check(TokenType::OP_EQ) || check(TokenType::OP_NEQ) ||
            check(TokenType::OP_STRICT_EQ) || check(TokenType::OP_STRICT_NEQ) ||
            (!stopAtAssign_ && check(TokenType::OP_ASSIGN))) {
            TokenType op = advance().type;
            // Inside an expression (e.g. if (a = b) or if (a equals b)), '=' acts as equality
            if (op == TokenType::OP_ASSIGN) {
                op = TokenType::OP_EQ;
            }
            ExprPtr right = parseComparison();
            auto node = std::make_unique<BinaryExpr>();
            node->line = expr->line;
            node->col = expr->col;
            node->op = op;
            node->left = std::move(expr);
            node->right = std::move(right);
            expr = std::move(node);
            continue;
        }
        break;
    }
    return expr;
}

ExprPtr Parser::parseComparison() {
    ExprPtr expr = parseTerm();
    while (check(TokenType::OP_LT) || check(TokenType::OP_GT) ||
           check(TokenType::OP_LTE) || check(TokenType::OP_GTE)) {
        TokenType op = advance().type;
        ExprPtr right = parseTerm();
        auto node = std::make_unique<BinaryExpr>();
        node->line = expr->line;
        node->col = expr->col;
        node->op = op;
        node->left = std::move(expr);
        node->right = std::move(right);
        expr = std::move(node);
    }
    return expr;
}

ExprPtr Parser::parseTerm() {
    ExprPtr expr = parseFactor();
    while (check(TokenType::OP_PLUS) || check(TokenType::OP_MINUS)) {
        TokenType op = advance().type;
        ExprPtr right = parseFactor();
        auto node = std::make_unique<BinaryExpr>();
        node->line = expr->line;
        node->col = expr->col;
        node->op = op;
        node->left = std::move(expr);
        node->right = std::move(right);
        expr = std::move(node);
    }
    return expr;
}

ExprPtr Parser::parseFactor() {
    ExprPtr expr = parseUnary();
    while (check(TokenType::OP_STAR) || check(TokenType::OP_SLASH)) {
        TokenType op = advance().type;
        ExprPtr right = parseUnary();
        auto node = std::make_unique<BinaryExpr>();
        node->line = expr->line;
        node->col = expr->col;
        node->op = op;
        node->left = std::move(expr);
        node->right = std::move(right);
        expr = std::move(node);
    }
    return expr;
}

ExprPtr Parser::parseUnary() {
    if (check(TokenType::LPAREN) && isBuiltinTypeToken(peek(1).type) &&
        peek(2).type == TokenType::RPAREN) {
        const Token& lp = advance(); // '('
        const Token& typeTok = advance();
        advance(); // ')'
        ExprPtr operand = parseUnary();
        auto node = std::make_unique<CastExpr>();
        node->line = lp.line;
        node->col = lp.column;
        node->targetType = canonicalTypeFromToken(typeTok);
        node->operand = std::move(operand);
        return node;
    }
    if (check(TokenType::OP_NOT) || check(TokenType::OP_MINUS) ||
        check(TokenType::OP_PLUS_PLUS) || check(TokenType::OP_MINUS_MINUS)) {
        const Token& tok = advance();
        ExprPtr operand = parseUnary();
        auto node = std::make_unique<UnaryExpr>();
        node->line = tok.line;
        node->col = tok.column;
        node->op = tok.type;
        node->operand = std::move(operand);
        node->isPostfix = false;
        return node;
    }
    return parsePostfix();
}

ExprPtr Parser::parsePostfix() {
    ExprPtr expr = parsePrimary();
    while (true) {
        if (match(TokenType::LPAREN)) {
            auto call = std::make_unique<CallExpr>();
            call->line = expr->line;
            call->col = expr->col;
            call->callee = std::move(expr);
            if (!check(TokenType::RPAREN)) {
                do {
                    call->args.push_back(parseExpression());
                } while (match(TokenType::COMMA));
            }
            expect(TokenType::RPAREN, "Expected ')' after arguments");
            expr = std::move(call);
        } else if (match(TokenType::DOT)) {
            const Token& mem = expect(TokenType::IDENT, "Expected property or method name after '.'");
            auto access = std::make_unique<MemberExpr>();
            access->line = expr->line;
            access->col = expr->col;
            access->object = std::move(expr);
            access->member = mem.lexeme;
            expr = std::move(access);
        } else if (match(TokenType::LBRACKET)) {
            ExprPtr index = parseExpression();
            expect(TokenType::RBRACKET, "Expected ']' after array index");
            auto idx = std::make_unique<IndexExpr>();
            idx->line = expr->line;
            idx->col = expr->col;
            idx->target = std::move(expr);
            idx->index = std::move(index);
            expr = std::move(idx);
        } else if (check(TokenType::OP_PLUS_PLUS) || check(TokenType::OP_MINUS_MINUS)) {
            const Token& tok = advance();
            auto post = std::make_unique<UnaryExpr>();
            post->line = tok.line;
            post->col = tok.column;
            post->op = tok.type;
            post->operand = std::move(expr);
            post->isPostfix = true;
            expr = std::move(post);
        } else {
            break;
        }
    }
    return expr;
}

ExprPtr Parser::parsePrimary() {
    if (match(TokenType::KW_MATCH)) return parseMatch(false);
    if (match(TokenType::INT_LIT)) {
        auto node = std::make_unique<IntLitExpr>(std::stoll(previous().lexeme));
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::FLOAT_LIT)) {
        auto node = std::make_unique<FloatLitExpr>(std::stod(previous().lexeme));
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::KW_TRUE)) {
        auto node = std::make_unique<BoolLitExpr>(true);
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::KW_FALSE)) {
        auto node = std::make_unique<BoolLitExpr>(false);
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::KW_NULL)) {
        auto node = std::make_unique<NullLitExpr>();
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::STRING_LIT)) {
        auto node = std::make_unique<StringLitExpr>(previous().lexeme);
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::INTERP_STRING)) {
        return parseInterpString(previous());
    }
    if (match(TokenType::KW_THIS)) {
        auto node = std::make_unique<ThisExpr>();
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::KW_INPUT)) {
        auto node = std::make_unique<InputExpr>();
        node->line = previous().line;
        node->col = previous().column;
        if (match(TokenType::LPAREN)) {
            if (!check(TokenType::RPAREN)) {
                node->prompt = parseExpression();
            }
            expect(TokenType::RPAREN, "Expected ')' after input prompt");
        } else if (check(TokenType::STRING_LIT) || check(TokenType::INTERP_STRING)) {
            node->prompt = parsePrimary();
        }
        return node;
    }
    if (match(TokenType::KW_NEW)) {
        const Token& cls = peek();
        auto node = std::make_unique<NewExpr>();
        node->line = cls.line;
        node->col = cls.column;
        node->className = parseQualifiedIdent();
        expect(TokenType::LPAREN, "Expected '(' after class name");
        if (!check(TokenType::RPAREN)) {
            do {
                node->args.push_back(parseExpression());
            } while (match(TokenType::COMMA));
        }
        expect(TokenType::RPAREN, "Expected ')' after constructor arguments");
        return node;
    }
    if (isBuiltinTypeToken(peek().type) && peek(1).type == TokenType::LPAREN) {
        const Token& typeTok = advance();
        advance(); // '('
        ExprPtr operand = parseExpression();
        expect(TokenType::RPAREN, "Expected ')' after cast expression");
        auto node = std::make_unique<CastExpr>();
        node->line = typeTok.line;
        node->col = typeTok.column;
        node->targetType = canonicalTypeFromToken(typeTok);
        node->operand = std::move(operand);
        return node;
    }
    if (match(TokenType::IDENT)) {
        auto node = std::make_unique<VarExpr>(previous().lexeme);
        node->line = previous().line;
        node->col = previous().column;
        return node;
    }
    if (match(TokenType::LPAREN)) {
        ExprPtr expr = parseExpression();
        expect(TokenType::RPAREN, "Expected ')' after expression");
        return expr;
    }
    if (match(TokenType::LBRACKET)) {
        auto arr = std::make_unique<ArrayLitExpr>();
        arr->line = previous().line;
        arr->col = previous().column;
        if (!check(TokenType::RBRACKET)) {
            do {
                arr->elements.push_back(parseExpression());
            } while (match(TokenType::COMMA));
        }
        expect(TokenType::RBRACKET, "Expected ']' after array elements");
        return arr;
    }

    error(peek(), "Expected expression");
}

ExprPtr Parser::parseInterpString(const Token& tok) {
    auto node = std::make_unique<InterpStringExpr>();
    node->line = tok.line;
    node->col = tok.column;

    const std::string& raw = tok.lexeme;
    std::string lit;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\x01') {
            lit.push_back('@');
            continue;
        }
        if (raw[i] == '@') {
            if (i + 1 < raw.size() && raw[i + 1] == '{') {
                size_t close = raw.find('}', i + 2);
                if (close == std::string::npos) {
                    error(tok, "Unterminated '@{...}' in interpolated string");
                }
                if (!lit.empty()) {
                    node->parts.push_back({false, std::move(lit)});
                    lit.clear();
                }
                std::string varName = raw.substr(i + 2, close - (i + 2));
                node->parts.push_back({true, varName});
                i = close;
                continue;
            }
            if (i + 1 < raw.size() &&
                (std::isalpha(static_cast<unsigned char>(raw[i + 1])) || raw[i + 1] == '_')) {
                if (!lit.empty()) {
                    node->parts.push_back({false, std::move(lit)});
                    lit.clear();
                }
                size_t j = i + 1;
                while (j < raw.size() &&
                       (std::isalnum(static_cast<unsigned char>(raw[j])) || raw[j] == '_')) {
                    ++j;
                }
                // Support chained .field / .method(...) / ->field / [idx] after @ident
                while (j < raw.size()) {
                    if (raw[j] == '.' && j + 1 < raw.size() &&
                        (std::isalpha(static_cast<unsigned char>(raw[j + 1])) || raw[j + 1] == '_')) {
                        ++j;
                        while (j < raw.size() &&
                               (std::isalnum(static_cast<unsigned char>(raw[j])) || raw[j] == '_')) {
                            ++j;
                        }
                        if (j < raw.size() && raw[j] == '(') {
                            int depth = 1;
                            ++j;
                            while (j < raw.size() && depth > 0) {
                                if (raw[j] == '(') ++depth;
                                else if (raw[j] == ')') --depth;
                                ++j;
                            }
                        }
                    } else if (raw[j] == '[' ) {
                        int depth = 1;
                        ++j;
                        while (j < raw.size() && depth > 0) {
                            if (raw[j] == '[') ++depth;
                            else if (raw[j] == ']') --depth;
                            ++j;
                        }
                    } else {
                        break;
                    }
                }
                node->parts.push_back({true, raw.substr(i + 1, j - (i + 1))});
                i = j - 1;
                continue;
            }
        }
        lit.push_back(raw[i]);
    }
    if (!lit.empty()) {
        node->parts.push_back({false, std::move(lit)});
    }
    return node;
}

} // namespace o
