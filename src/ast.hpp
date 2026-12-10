// Abstract syntax tree, types and symbols for Ember.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "source.hpp"

namespace ember {

// ---------------------------------------------------------------------------
// Types. Types are interned, so two types are equal iff their pointers are.
// ---------------------------------------------------------------------------

enum class TypeKind { Error, Void, Int, Bool, Str, Array };

struct Type {
    TypeKind kind;
    const Type* elem = nullptr;  // element type for arrays

    bool is(TypeKind k) const { return kind == k; }
    bool isError() const { return kind == TypeKind::Error; }
    std::string toString() const;

    static const Type* error();
    static const Type* voidType();
    static const Type* intType();
    static const Type* boolType();
    static const Type* strType();
    static const Type* arrayOf(const Type* elem);
};

// ---------------------------------------------------------------------------
// Symbols (variables). Owned by Program.
// ---------------------------------------------------------------------------

struct Symbol {
    std::string name;
    const Type* type = nullptr;
    SourceLoc loc;
    bool isMutable = false;
    bool isGlobal = false;
    bool isParam = false;
    bool isHidden = false;  // compiler-generated temporary
    bool used = false;
    int offset = 0;  // frame offset relative to %rbp (locals and parameters)
};

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

enum class ExprKind { IntLit, BoolLit, StrLit, Var, Unary, Binary, Call, Index, ArrayLit, ArrayRepeat };

struct Expr {
    ExprKind kind;
    SourceLoc loc;
    const Type* type = nullptr;  // filled in by semantic analysis

    Expr(ExprKind k, SourceLoc l) : kind(k), loc(l) {}
    virtual ~Expr() = default;
};
using ExprPtr = std::unique_ptr<Expr>;

struct IntLitExpr : Expr {
    int64_t value;
    IntLitExpr(SourceLoc l, int64_t v) : Expr(ExprKind::IntLit, l), value(v) {}
};

struct BoolLitExpr : Expr {
    bool value;
    BoolLitExpr(SourceLoc l, bool v) : Expr(ExprKind::BoolLit, l), value(v) {}
};

struct StrLitExpr : Expr {
    std::string value;
    StrLitExpr(SourceLoc l, std::string v) : Expr(ExprKind::StrLit, l), value(std::move(v)) {}
};

struct VarExpr : Expr {
    std::string name;
    Symbol* sym = nullptr;
    VarExpr(SourceLoc l, std::string n) : Expr(ExprKind::Var, l), name(std::move(n)) {}
};

enum class UnOp { Neg, Not, BitNot };

struct UnaryExpr : Expr {
    UnOp op;
    ExprPtr operand;
    UnaryExpr(SourceLoc l, UnOp o, ExprPtr e) : Expr(ExprKind::Unary, l), op(o), operand(std::move(e)) {}
};

enum class BinOp {
    Add, Sub, Mul, Div, Mod,
    BitAnd, BitOr, BitXor, Shl, Shr,
    Eq, Ne, Lt, Le, Gt, Ge,
    And, Or,
};

const char* binOpSpelling(BinOp op);
const char* unOpSpelling(UnOp op);
bool isComparison(BinOp op);

struct BinaryExpr : Expr {
    BinOp op;
    ExprPtr lhs, rhs;
    BinaryExpr(SourceLoc l, BinOp o, ExprPtr a, ExprPtr b)
        : Expr(ExprKind::Binary, l), op(o), lhs(std::move(a)), rhs(std::move(b)) {}
};

enum class Builtin { None, Print, Println, Len, ReadInt, Assert, Exit, PrintChar, ToString, Chr };

struct FuncDecl;

struct CallExpr : Expr {
    std::string callee;
    std::vector<ExprPtr> args;
    FuncDecl* func = nullptr;  // resolved user function
    Builtin builtin = Builtin::None;
    CallExpr(SourceLoc l, std::string c) : Expr(ExprKind::Call, l), callee(std::move(c)) {}
};

struct IndexExpr : Expr {
    ExprPtr base, index;
    IndexExpr(SourceLoc l, ExprPtr b, ExprPtr i)
        : Expr(ExprKind::Index, l), base(std::move(b)), index(std::move(i)) {}
};

struct ArrayLitExpr : Expr {
    std::vector<ExprPtr> elems;
    explicit ArrayLitExpr(SourceLoc l) : Expr(ExprKind::ArrayLit, l) {}
};

struct ArrayRepeatExpr : Expr {
    ExprPtr value, count;
    ArrayRepeatExpr(SourceLoc l, ExprPtr v, ExprPtr c)
        : Expr(ExprKind::ArrayRepeat, l), value(std::move(v)), count(std::move(c)) {}
};

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

enum class StmtKind { VarDecl, Assign, If, While, For, Return, Break, Continue, Block, ExprStmt };

struct Stmt {
    StmtKind kind;
    SourceLoc loc;
    Stmt(StmtKind k, SourceLoc l) : kind(k), loc(l) {}
    virtual ~Stmt() = default;
};
using StmtPtr = std::unique_ptr<Stmt>;

struct BlockStmt : Stmt {
    std::vector<StmtPtr> stmts;
    SourceLoc endLoc;  // location of the closing brace
    explicit BlockStmt(SourceLoc l) : Stmt(StmtKind::Block, l) {}
};

struct VarDeclStmt : Stmt {
    std::string name;
    bool isMutable;
    const Type* declType = nullptr;  // explicit annotation, if any
    ExprPtr init;                    // may be null
    Symbol* sym = nullptr;
    VarDeclStmt(SourceLoc l, std::string n, bool m) : Stmt(StmtKind::VarDecl, l), name(std::move(n)), isMutable(m) {}
};

struct AssignStmt : Stmt {
    ExprPtr target;
    std::optional<BinOp> op;  // set for compound assignment (+= etc.)
    ExprPtr value;
    AssignStmt(SourceLoc l, ExprPtr t, std::optional<BinOp> o, ExprPtr v)
        : Stmt(StmtKind::Assign, l), target(std::move(t)), op(o), value(std::move(v)) {}
};

struct IfStmt : Stmt {
    ExprPtr cond;
    std::unique_ptr<BlockStmt> thenBlock;
    StmtPtr elseStmt;  // BlockStmt, IfStmt, or null
    IfStmt(SourceLoc l) : Stmt(StmtKind::If, l) {}
};

struct WhileStmt : Stmt {
    ExprPtr cond;
    std::unique_ptr<BlockStmt> body;
    bool hasBreak = false;
    WhileStmt(SourceLoc l) : Stmt(StmtKind::While, l) {}
};

struct ForStmt : Stmt {
    std::string varName;
    SourceLoc varLoc;
    ExprPtr iterable;  // range start, or the array/string being iterated
    ExprPtr end;       // range end; null when iterating an array/string
    bool inclusive = false;
    std::unique_ptr<BlockStmt> body;
    bool hasBreak = false;
    Symbol* varSym = nullptr;
    Symbol* hiddenA = nullptr;  // range end, or the array being iterated
    Symbol* hiddenB = nullptr;  // index (array iteration only)
    ForStmt(SourceLoc l) : Stmt(StmtKind::For, l) {}
};

struct ReturnStmt : Stmt {
    ExprPtr value;  // may be null
    ReturnStmt(SourceLoc l, ExprPtr v) : Stmt(StmtKind::Return, l), value(std::move(v)) {}
};

struct BreakStmt : Stmt {
    explicit BreakStmt(SourceLoc l) : Stmt(StmtKind::Break, l) {}
};

struct ContinueStmt : Stmt {
    explicit ContinueStmt(SourceLoc l) : Stmt(StmtKind::Continue, l) {}
};

struct ExprStmt : Stmt {
    ExprPtr expr;
    ExprStmt(SourceLoc l, ExprPtr e) : Stmt(StmtKind::ExprStmt, l), expr(std::move(e)) {}
};

// ---------------------------------------------------------------------------
// Declarations
// ---------------------------------------------------------------------------

struct Param {
    std::string name;
    const Type* type = nullptr;
    SourceLoc loc;
    Symbol* sym = nullptr;
};

struct FuncDecl {
    std::string name;
    SourceLoc loc;
    std::vector<Param> params;
    const Type* returnType = nullptr;
    std::unique_ptr<BlockStmt> body;
    int numSlots = 0;  // 8-byte stack slots for locals
    bool used = false;
};

struct Program {
    std::vector<std::unique_ptr<VarDeclStmt>> globals;
    std::vector<std::unique_ptr<FuncDecl>> funcs;
    std::vector<std::unique_ptr<Symbol>> symbols;

    Symbol* newSymbol() {
        symbols.push_back(std::make_unique<Symbol>());
        return symbols.back().get();
    }
};

template <class T>
T* as(Expr* e) { return static_cast<T*>(e); }
template <class T>
const T* as(const Expr* e) { return static_cast<const T*>(e); }
template <class T>
T* as(Stmt* s) { return static_cast<T*>(s); }
template <class T>
const T* as(const Stmt* s) { return static_cast<const T*>(s); }

}  // namespace ember
