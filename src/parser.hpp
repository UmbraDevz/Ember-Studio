// Recursive-descent parser producing an AST. Recovers from errors at
// statement boundaries so several syntax errors can be reported at once.
#pragma once

#include <memory>
#include <vector>

#include "ast.hpp"
#include "lexer.hpp"

namespace ember {

class Parser {
public:
    Parser(std::vector<Token> tokens, Diagnostics& diag);
    std::unique_ptr<Program> parseProgram();

private:
    struct ParseError {};  // recoverable: resynchronize and continue
    struct FatalError {};  // unrecoverable: stop parsing

    // token helpers
    const Token& peek(size_t k = 0) const;
    const Token& previous() const;
    const Token& advance();
    bool check(Tok kind) const { return peek().kind == kind; }
    bool match(Tok kind);
    const Token& expect(Tok kind, const std::string& what);
    void expectSemi(const char* after);
    [[noreturn]] void fail(SourceLoc loc, const std::string& msg);
    std::string describe(const Token& t) const;
    void synchronize(size_t startPos);

    // declarations
    void parseItems(Program& prog);
    std::unique_ptr<FuncDecl> parseFunction();
    std::unique_ptr<VarDeclStmt> parseVarDecl();
    const Type* parseType();

    // statements
    std::unique_ptr<BlockStmt> parseBlock();
    StmtPtr parseStatement();
    StmtPtr parseIf();
    StmtPtr parseWhile();
    StmtPtr parseFor();

    // expressions
    ExprPtr parseExpr();
    ExprPtr parseBinary(int minPrec);
    ExprPtr parseUnary();
    ExprPtr parsePostfix();
    ExprPtr parsePrimary();
    ExprPtr parseArrayLiteral();

    // Guards against unbounded recursion (here and in later passes) on
    // pathologically nested input.
    static constexpr int kMaxDepth = 1000;
    struct DepthGuard {
        Parser& p;
        explicit DepthGuard(Parser& parser);
        ~DepthGuard() { --p.depth_; }
    };

    std::vector<Token> tokens_;
    size_t pos_ = 0;
    int depth_ = 0;
    Diagnostics& diag_;
};

}  // namespace ember
