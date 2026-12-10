// x86-64 code generation (GNU assembler / AT&T syntax) for Linux and Windows.
//
// The generator walks the typed AST and emits assembly using %rax as an
// accumulator and the machine stack for temporaries. It keeps track of the
// stack depth so every call is made with a 16-byte aligned stack, and it uses
// a few peephole tricks (immediate/memory operands, fused compare-and-branch,
// shifts for power-of-two multiplies, in-place `x += k`) to keep code tight.
#pragma once

#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "ast.hpp"
#include "runtime.hpp"

namespace ember {

class CodeGen {
public:
    CodeGen(const Program& prog, std::string sourceName, Target target);
    std::string generate();

private:
    // emission helpers
    void ins(const std::string& text);
    void label(const std::string& name);
    std::string newLabel();
    void push();
    void pop(const char* reg);
    void callRuntime(const std::string& fn);
    std::string strLabel(const std::string& value);
    std::string symAddr(const Symbol* sym) const;
    std::string simpleOperand(const Expr* e) const;

    // out-of-line failure paths, emitted after each function body
    std::string boundsStub(int line);
    std::string divZeroStub(int line);
    std::string negSizeStub(int line);
    void flushStubs();

    // functions
    void beginFunction(const std::string& name);
    void endFunction(const std::string& name);
    void genFunction(const FuncDecl* fn);
    void genInit();
    void genEntry();

    // statements
    void genBlock(const BlockStmt* block);
    void genStmt(const Stmt* stmt);
    void genVarDecl(const VarDeclStmt* decl);
    void genAssign(const AssignStmt* stmt);
    void genIf(const IfStmt* stmt);
    void genWhile(const WhileStmt* stmt);
    void genFor(const ForStmt* stmt);
    void genDefaultValue(const Type* type);

    // expressions (result in %rax)
    void genExpr(const Expr* e);
    void genBinary(const BinaryExpr* e);
    void genArithOp(BinOp op, const std::string& operand, std::optional<int64_t> constant, int line);
    std::string genCompare(const BinaryExpr* e);  // emits cmp, returns condition-code suffix
    void genBranch(const Expr* e, const std::string& target, bool jumpIf);
    void genCall(const CallExpr* e);
    void genBuiltin(const CallExpr* e);
    void genPrint(const Expr* arg);
    void genIndex(const IndexExpr* e);
    void genIndexBaseAndIndex(const IndexExpr* e);  // %rax = base, %rcx = checked index

    const Program& prog_;
    std::string sourceName_;
    Target target_;
    std::ostringstream out_;
    int labelCounter_ = 0;
    int depth_ = 0;  // 8-byte words pushed since the frame was set up

    std::unordered_map<std::string, std::string> strings_;  // contents -> label
    std::vector<std::pair<std::string, std::string>> stringOrder_;
    std::vector<std::string> stubs_;  // pending stub code for the current function
    std::vector<std::pair<std::string, std::string>> loops_;  // (continue, break) labels
    std::string retLabel_;
    const FuncDecl* curFunc_ = nullptr;
};

}  // namespace ember
