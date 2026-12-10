// Semantic analysis: name resolution, type checking, control-flow checks
// (missing returns, break outside loop, unreachable code) and stack-slot
// assignment for local variables.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "ast.hpp"

namespace ember {

class Sema {
public:
    Sema(Program& prog, Diagnostics& diag);
    void run();

private:
    struct Scope {
        std::unordered_map<std::string, Symbol*> names;
        std::vector<Symbol*> order;
    };

    void pushScope();
    void popScope();
    Symbol* declare(const std::string& name, const Type* type, bool isMutable, SourceLoc loc);
    Symbol* newHidden(const Type* type);
    Symbol* lookup(const std::string& name);
    int allocSlot();

    void checkGlobal(VarDeclStmt* decl);
    void checkFunction(FuncDecl* fn);

    // Each returns true if control can fall through to the next statement.
    bool checkStmt(Stmt* stmt);
    bool checkBlock(BlockStmt* block);
    bool checkVarDecl(VarDeclStmt* decl);
    void checkAssign(AssignStmt* stmt);
    bool checkIf(IfStmt* stmt);
    bool checkFor(ForStmt* stmt);

    const Type* checkExpr(Expr* expr, const Type* expected = nullptr);
    const Type* checkVar(VarExpr* expr);
    const Type* checkUnary(UnaryExpr* expr);
    const Type* checkBinary(BinaryExpr* expr);
    const Type* binaryResult(BinOp op, const Type* lhs, const Type* rhs, SourceLoc loc);
    void warnDivisionByZero(BinOp op, const Expr* divisor, SourceLoc loc);
    const Type* checkCall(CallExpr* expr);
    const Type* checkBuiltin(CallExpr* expr);
    const Type* checkIndex(IndexExpr* expr);
    const Type* checkArrayLit(ArrayLitExpr* expr, const Type* expected);

    // Reports a mismatch unless `actual` is compatible with `expected`.
    bool expectType(const Type* expected, const Type* actual, SourceLoc loc, const std::string& context = "");
    bool isValueType(const Type* t, SourceLoc loc, const std::string& what);
    std::string suggestion(const std::string& name, bool forFunction);

    Program& prog_;
    Diagnostics& diag_;
    std::unordered_map<std::string, FuncDecl*> funcs_;
    std::vector<Scope> scopes_;
    FuncDecl* curFunc_ = nullptr;
    std::vector<Stmt*> loops_;
};

}  // namespace ember
