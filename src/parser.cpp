#include "parser.hpp"

#include <cstdint>

namespace ember {

Parser::Parser(std::vector<Token> tokens, Diagnostics& diag) : tokens_(std::move(tokens)), diag_(diag) {}

const Token& Parser::peek(size_t k) const {
    size_t i = pos_ + k;
    return i < tokens_.size() ? tokens_[i] : tokens_.back();
}

const Token& Parser::previous() const { return tokens_[pos_ > 0 ? pos_ - 1 : 0]; }

const Token& Parser::advance() {
    const Token& t = tokens_[pos_];
    if (t.kind != Tok::Eof) ++pos_;
    return t;
}

bool Parser::match(Tok kind) {
    if (!check(kind)) return false;
    advance();
    return true;
}

Parser::DepthGuard::DepthGuard(Parser& parser) : p(parser) {
    if (++p.depth_ > kMaxDepth) {
        --p.depth_;  // this guard's destructor will not run
        p.diag_.error(p.peek().loc, "program is nested too deeply (limit is " + std::to_string(kMaxDepth) + " levels)");
        throw FatalError{};
    }
}

void Parser::fail(SourceLoc loc, const std::string& msg) {
    diag_.error(loc, msg);
    throw ParseError{};
}

std::string Parser::describe(const Token& t) const {
    switch (t.kind) {
        case Tok::Ident: return "identifier '" + t.text + "'";
        case Tok::Int: return "integer literal";
        case Tok::Str: return "string literal";
        case Tok::Eof: return "end of file";
        default: return tokName(t.kind);
    }
}

const Token& Parser::expect(Tok kind, const std::string& what) {
    if (check(kind)) return advance();
    fail(peek().loc, "expected " + what + ", found " + describe(peek()));
}

// A missing semicolon is reported right after the previous token, which is
// where the user needs to type it.
void Parser::expectSemi(const char* after) {
    if (match(Tok::Semi)) return;
    const Token& prev = previous();
    SourceLoc loc = peek().loc;
    if (pos_ > 0 && prev.loc.line != peek().loc.line) {
        loc = SourceLoc{prev.loc.line, prev.loc.col + prev.length};
    }
    fail(loc, std::string("expected ';' after ") + after + ", found " + describe(peek()));
}

void Parser::synchronize(size_t startPos) {
    if (pos_ == startPos) advance();
    while (!check(Tok::Eof)) {
        if (previous().kind == Tok::Semi) return;
        switch (peek().kind) {
            case Tok::RBrace:
            case Tok::KwLet:
            case Tok::KwVar:
            case Tok::KwIf:
            case Tok::KwWhile:
            case Tok::KwFor:
            case Tok::KwReturn:
            case Tok::KwBreak:
            case Tok::KwContinue:
            case Tok::KwFn:
                return;
            default:
                advance();
        }
    }
}

// ---------------------------------------------------------------------------
// Declarations
// ---------------------------------------------------------------------------

std::unique_ptr<Program> Parser::parseProgram() {
    auto prog = std::make_unique<Program>();
    try {
        parseItems(*prog);
    } catch (const FatalError&) {
        // Already reported; the partial program is discarded by the caller.
    }
    return prog;
}

void Parser::parseItems(Program& program) {
    Program* prog = &program;
    while (!check(Tok::Eof)) {
        size_t start = pos_;
        try {
            if (check(Tok::KwFn)) {
                prog->funcs.push_back(parseFunction());
            } else if (check(Tok::KwLet) || check(Tok::KwVar)) {
                prog->globals.push_back(parseVarDecl());
            } else {
                fail(peek().loc, "expected 'fn', 'let' or 'var' at top level, found " + describe(peek()));
            }
        } catch (const ParseError&) {
            if (pos_ == start) advance();
            while (!check(Tok::Eof) && !check(Tok::KwFn)) advance();
        }
    }
}

std::unique_ptr<FuncDecl> Parser::parseFunction() {
    expect(Tok::KwFn, "'fn'");
    auto fn = std::make_unique<FuncDecl>();
    const Token& name = expect(Tok::Ident, "function name");
    fn->name = name.text;
    fn->loc = name.loc;
    expect(Tok::LParen, "'(' after function name");
    if (!check(Tok::RParen)) {
        do {
            if (check(Tok::RParen)) break;  // trailing comma
            Param p;
            const Token& pname = expect(Tok::Ident, "parameter name");
            p.name = pname.text;
            p.loc = pname.loc;
            expect(Tok::Colon, "':' and a type after parameter '" + p.name + "'");
            p.type = parseType();
            fn->params.push_back(std::move(p));
        } while (match(Tok::Comma));
    }
    expect(Tok::RParen, "')' after parameters");
    fn->returnType = Type::voidType();
    if (match(Tok::Arrow)) fn->returnType = parseType();
    fn->body = parseBlock();
    return fn;
}

std::unique_ptr<VarDeclStmt> Parser::parseVarDecl() {
    bool isMutable = advance().kind == Tok::KwVar;
    const Token& name = expect(Tok::Ident, "variable name");
    auto decl = std::make_unique<VarDeclStmt>(name.loc, name.text, isMutable);
    if (match(Tok::Colon)) decl->declType = parseType();
    if (match(Tok::Eq)) decl->init = parseExpr();
    expectSemi("variable declaration");
    return decl;
}

const Type* Parser::parseType() {
    if (match(Tok::KwInt)) return Type::intType();
    if (match(Tok::KwBool)) return Type::boolType();
    if (match(Tok::KwStr)) return Type::strType();
    if (match(Tok::LBracket)) {
        const Type* elem = parseType();
        expect(Tok::RBracket, "']' to close array type");
        return Type::arrayOf(elem);
    }
    fail(peek().loc, "expected a type (int, bool, str or [T]), found " + describe(peek()));
}

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

std::unique_ptr<BlockStmt> Parser::parseBlock() {
    DepthGuard guard(*this);
    const Token& open = expect(Tok::LBrace, "'{'");
    auto block = std::make_unique<BlockStmt>(open.loc);
    while (!check(Tok::RBrace) && !check(Tok::Eof)) {
        if (check(Tok::KwFn)) {
            // Most likely a missing '}' before the next function.
            diag_.error(peek().loc, "expected '}' before 'fn' (functions cannot be nested)");
            diag_.note(open.loc, "to match this '{'");
            block->endLoc = peek().loc;
            return block;
        }
        size_t start = pos_;
        try {
            if (StmtPtr s = parseStatement()) block->stmts.push_back(std::move(s));
        } catch (const ParseError&) {
            synchronize(start);
        }
    }
    block->endLoc = peek().loc;
    if (check(Tok::Eof)) {
        diag_.error(peek().loc, "expected '}' before end of file");
        diag_.note(open.loc, "to match this '{'");
        throw ParseError{};
    }
    advance();
    return block;
}

static std::optional<BinOp> compoundOp(Tok kind) {
    switch (kind) {
        case Tok::PlusEq: return BinOp::Add;
        case Tok::MinusEq: return BinOp::Sub;
        case Tok::StarEq: return BinOp::Mul;
        case Tok::SlashEq: return BinOp::Div;
        case Tok::PercentEq: return BinOp::Mod;
        case Tok::AmpEq: return BinOp::BitAnd;
        case Tok::PipeEq: return BinOp::BitOr;
        case Tok::CaretEq: return BinOp::BitXor;
        case Tok::ShlEq: return BinOp::Shl;
        case Tok::ShrEq: return BinOp::Shr;
        default: return std::nullopt;
    }
}

StmtPtr Parser::parseStatement() {
    switch (peek().kind) {
        case Tok::KwLet:
        case Tok::KwVar:
            return parseVarDecl();
        case Tok::KwIf:
            return parseIf();
        case Tok::KwWhile:
            return parseWhile();
        case Tok::KwFor:
            return parseFor();
        case Tok::KwReturn: {
            SourceLoc loc = advance().loc;
            ExprPtr value;
            if (!check(Tok::Semi)) value = parseExpr();
            expectSemi("return statement");
            return std::make_unique<ReturnStmt>(loc, std::move(value));
        }
        case Tok::KwBreak: {
            SourceLoc loc = advance().loc;
            expectSemi("'break'");
            return std::make_unique<BreakStmt>(loc);
        }
        case Tok::KwContinue: {
            SourceLoc loc = advance().loc;
            expectSemi("'continue'");
            return std::make_unique<ContinueStmt>(loc);
        }
        case Tok::LBrace:
            return parseBlock();
        case Tok::Semi:
            advance();  // empty statement
            return nullptr;
        case Tok::KwElse:
            fail(peek().loc, "'else' without a matching 'if'");
        default:
            break;
    }

    SourceLoc loc = peek().loc;
    ExprPtr expr = parseExpr();
    std::optional<BinOp> op;
    bool isAssign = false;
    if (check(Tok::Eq)) {
        isAssign = true;
    } else if (auto c = compoundOp(peek().kind)) {
        isAssign = true;
        op = c;
    }
    if (isAssign) {
        SourceLoc opLoc = advance().loc;
        ExprPtr value = parseExpr();
        expectSemi("assignment");
        if (expr->kind != ExprKind::Var && expr->kind != ExprKind::Index) {
            diag_.error(expr->loc, "invalid assignment target: expected a variable or an array element");
        }
        return std::make_unique<AssignStmt>(opLoc, std::move(expr), op, std::move(value));
    }
    expectSemi("expression");
    return std::make_unique<ExprStmt>(loc, std::move(expr));
}

StmtPtr Parser::parseIf() {
    DepthGuard guard(*this);
    auto stmt = std::make_unique<IfStmt>(advance().loc);
    stmt->cond = parseExpr();
    stmt->thenBlock = parseBlock();
    if (match(Tok::KwElse)) {
        if (check(Tok::KwIf)) {
            stmt->elseStmt = parseIf();
        } else {
            stmt->elseStmt = parseBlock();
        }
    }
    return stmt;
}

StmtPtr Parser::parseWhile() {
    auto stmt = std::make_unique<WhileStmt>(advance().loc);
    stmt->cond = parseExpr();
    stmt->body = parseBlock();
    return stmt;
}

StmtPtr Parser::parseFor() {
    auto stmt = std::make_unique<ForStmt>(advance().loc);
    const Token& name = expect(Tok::Ident, "loop variable name");
    stmt->varName = name.text;
    stmt->varLoc = name.loc;
    expect(Tok::KwIn, "'in'");
    stmt->iterable = parseExpr();
    if (match(Tok::DotDot)) {
        stmt->end = parseExpr();
    } else if (match(Tok::DotDotEq)) {
        stmt->end = parseExpr();
        stmt->inclusive = true;
    }
    stmt->body = parseBlock();
    return stmt;
}

// ---------------------------------------------------------------------------
// Expressions (precedence climbing)
// ---------------------------------------------------------------------------

struct OpInfo {
    BinOp op;
    int prec;  // 0 = not a binary operator
};

static OpInfo binaryOpInfo(Tok kind) {
    switch (kind) {
        case Tok::OrOr: return {BinOp::Or, 1};
        case Tok::AndAnd: return {BinOp::And, 2};
        case Tok::EqEq: return {BinOp::Eq, 3};
        case Tok::NotEq: return {BinOp::Ne, 3};
        case Tok::Lt: return {BinOp::Lt, 3};
        case Tok::Le: return {BinOp::Le, 3};
        case Tok::Gt: return {BinOp::Gt, 3};
        case Tok::Ge: return {BinOp::Ge, 3};
        case Tok::Pipe: return {BinOp::BitOr, 4};
        case Tok::Caret: return {BinOp::BitXor, 5};
        case Tok::Amp: return {BinOp::BitAnd, 6};
        case Tok::Shl: return {BinOp::Shl, 7};
        case Tok::Shr: return {BinOp::Shr, 7};
        case Tok::Plus: return {BinOp::Add, 8};
        case Tok::Minus: return {BinOp::Sub, 8};
        case Tok::Star: return {BinOp::Mul, 9};
        case Tok::Slash: return {BinOp::Div, 9};
        case Tok::Percent: return {BinOp::Mod, 9};
        default: return {BinOp::Add, 0};
    }
}

ExprPtr Parser::parseExpr() {
    DepthGuard guard(*this);
    return parseBinary(1);
}

ExprPtr Parser::parseBinary(int minPrec) {
    ExprPtr lhs = parseUnary();
    int chain = 0;  // each operator deepens the (left-leaning) tree by one
    for (;;) {
        OpInfo info = binaryOpInfo(peek().kind);
        if (info.prec == 0 || info.prec < minPrec) break;
        if (++chain + depth_ > kMaxDepth) {
            diag_.error(peek().loc, "expression is too long (more than " + std::to_string(kMaxDepth) + " operators)");
            throw FatalError{};
        }
        SourceLoc loc = advance().loc;
        ExprPtr rhs = parseBinary(info.prec + 1);
        // Comparisons do not chain: `a < b < c` is almost always a mistake.
        if (isComparison(info.op) && binaryOpInfo(peek().kind).prec == 3) {
            fail(peek().loc, "comparison operators cannot be chained; use '&&' to combine comparisons");
        }
        lhs = std::make_unique<BinaryExpr>(loc, info.op, std::move(lhs), std::move(rhs));
    }
    return lhs;
}

ExprPtr Parser::parseUnary() {
    if (!check(Tok::Minus) && !check(Tok::Bang) && !check(Tok::Tilde)) return parsePostfix();
    DepthGuard guard(*this);  // only prefix operators recurse here
    SourceLoc loc = peek().loc;
    if (match(Tok::Minus)) {
        // Fold negative literals here so that -9223372036854775808 is accepted.
        if (check(Tok::Int) && peek(1).kind != Tok::LBracket && peek(1).kind != Tok::LParen) {
            uint64_t v = advance().intValue;
            return std::make_unique<IntLitExpr>(loc, static_cast<int64_t>(uint64_t{0} - v));
        }
        return std::make_unique<UnaryExpr>(loc, UnOp::Neg, parseUnary());
    }
    if (match(Tok::Bang)) return std::make_unique<UnaryExpr>(loc, UnOp::Not, parseUnary());
    if (match(Tok::Tilde)) return std::make_unique<UnaryExpr>(loc, UnOp::BitNot, parseUnary());
    return parsePostfix();
}

ExprPtr Parser::parsePostfix() {
    ExprPtr expr = parsePrimary();
    for (;;) {
        if (check(Tok::LParen)) {
            SourceLoc loc = advance().loc;
            if (expr->kind != ExprKind::Var) fail(loc, "only named functions can be called");
            auto call = std::make_unique<CallExpr>(expr->loc, as<VarExpr>(expr.get())->name);
            if (!check(Tok::RParen)) {
                do {
                    if (check(Tok::RParen)) break;  // trailing comma
                    call->args.push_back(parseExpr());
                } while (match(Tok::Comma));
            }
            expect(Tok::RParen, "')' after arguments");
            expr = std::move(call);
        } else if (check(Tok::LBracket)) {
            SourceLoc loc = advance().loc;
            ExprPtr index = parseExpr();
            expect(Tok::RBracket, "']' after index");
            expr = std::make_unique<IndexExpr>(loc, std::move(expr), std::move(index));
        } else {
            return expr;
        }
    }
}

ExprPtr Parser::parsePrimary() {
    const Token& t = peek();
    switch (t.kind) {
        case Tok::Int: {
            advance();
            if (t.intValue > static_cast<uint64_t>(INT64_MAX)) {
                diag_.error(t.loc, "integer literal is too large (maximum is 9223372036854775807)");
            }
            return std::make_unique<IntLitExpr>(t.loc, static_cast<int64_t>(t.intValue));
        }
        case Tok::Str:
            advance();
            return std::make_unique<StrLitExpr>(t.loc, t.text);
        case Tok::KwTrue:
            advance();
            return std::make_unique<BoolLitExpr>(t.loc, true);
        case Tok::KwFalse:
            advance();
            return std::make_unique<BoolLitExpr>(t.loc, false);
        case Tok::Ident:
            advance();
            return std::make_unique<VarExpr>(t.loc, t.text);
        case Tok::LParen: {
            advance();
            ExprPtr e = parseExpr();
            expect(Tok::RParen, "')'");
            return e;
        }
        case Tok::LBracket:
            return parseArrayLiteral();
        case Tok::Error:
            advance();
            throw ParseError{};  // already reported by the lexer
        default:
            fail(t.loc, "expected expression, found " + describe(t));
    }
}

// [a, b, c]  or  [value; count]
ExprPtr Parser::parseArrayLiteral() {
    SourceLoc loc = advance().loc;
    if (match(Tok::RBracket)) return std::make_unique<ArrayLitExpr>(loc);
    ExprPtr first = parseExpr();
    if (match(Tok::Semi)) {
        ExprPtr count = parseExpr();
        expect(Tok::RBracket, "']' after array length");
        return std::make_unique<ArrayRepeatExpr>(loc, std::move(first), std::move(count));
    }
    auto lit = std::make_unique<ArrayLitExpr>(loc);
    lit->elems.push_back(std::move(first));
    while (match(Tok::Comma)) {
        if (check(Tok::RBracket)) break;  // trailing comma
        lit->elems.push_back(parseExpr());
    }
    expect(Tok::RBracket, "']' or ',' in array literal");
    return lit;
}

}  // namespace ember
