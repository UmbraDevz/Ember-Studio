#include "sema.hpp"

#include <algorithm>

namespace ember {

namespace {

struct BuiltinInfo {
    const char* name;
    Builtin kind;
};

constexpr BuiltinInfo kBuiltins[] = {
    {"print", Builtin::Print},         {"println", Builtin::Println},
    {"len", Builtin::Len},             {"read_int", Builtin::ReadInt},
    {"assert", Builtin::Assert},       {"exit", Builtin::Exit},
    {"print_char", Builtin::PrintChar}, {"to_string", Builtin::ToString},
    {"chr", Builtin::Chr},
};

Builtin findBuiltin(const std::string& name) {
    for (const auto& b : kBuiltins) {
        if (name == b.name) return b.kind;
    }
    return Builtin::None;
}

std::string quote(const Type* t) { return "'" + t->toString() + "'"; }

size_t editDistance(const std::string& a, const std::string& b) {
    std::vector<size_t> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) prev[j] = j;
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = i;
        for (size_t j = 1; j <= b.size(); ++j) {
            size_t cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        std::swap(prev, cur);
    }
    return prev[b.size()];
}

bool isExitCall(const Stmt* s) {
    if (s->kind != StmtKind::ExprStmt) return false;
    const Expr* e = as<ExprStmt>(s)->expr.get();
    return e->kind == ExprKind::Call && as<CallExpr>(e)->builtin == Builtin::Exit;
}

}  // namespace

Sema::Sema(Program& prog, Diagnostics& diag) : prog_(prog), diag_(diag) {}

// ---------------------------------------------------------------------------
// Scopes and symbols
// ---------------------------------------------------------------------------

void Sema::pushScope() { scopes_.emplace_back(); }

void Sema::popScope() {
    for (Symbol* sym : scopes_.back().order) {
        if (!sym->used && !sym->isHidden && !sym->isGlobal && !sym->name.empty() && sym->name[0] != '_') {
            diag_.warning(sym->loc, "unused " + std::string(sym->isParam ? "parameter" : "variable") + " '" +
                                        sym->name + "'");
            diag_.note(sym->loc, "prefix the name with an underscore to silence this warning");
        }
    }
    scopes_.pop_back();
}

int Sema::allocSlot() {
    ++curFunc_->numSlots;
    return -8 * curFunc_->numSlots;
}

Symbol* Sema::declare(const std::string& name, const Type* type, bool isMutable, SourceLoc loc) {
    Scope& scope = scopes_.back();
    auto it = scope.names.find(name);
    if (it != scope.names.end()) {
        diag_.error(loc, "'" + name + "' is already declared in this scope");
        diag_.note(it->second->loc, "previous declaration is here");
    }
    Symbol* sym = prog_.newSymbol();
    sym->name = name;
    sym->type = type;
    sym->loc = loc;
    sym->isMutable = isMutable;
    sym->isGlobal = curFunc_ == nullptr;
    if (!sym->isGlobal) sym->offset = allocSlot();
    scope.names[name] = sym;
    scope.order.push_back(sym);
    return sym;
}

Symbol* Sema::newHidden(const Type* type) {
    Symbol* sym = prog_.newSymbol();
    sym->name = "";
    sym->type = type;
    sym->isHidden = true;
    sym->isMutable = true;
    sym->offset = allocSlot();
    return sym;
}

Symbol* Sema::lookup(const std::string& name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto found = it->names.find(name);
        if (found != it->names.end()) return found->second;
    }
    return nullptr;
}

std::string Sema::suggestion(const std::string& name, bool forFunction) {
    std::string best;
    size_t bestDist = name.size() <= 3 ? 1 : 2;
    auto consider = [&](const std::string& candidate) {
        if (candidate.empty()) return;
        size_t d = editDistance(name, candidate);
        if (d <= bestDist && (best.empty() || d < editDistance(name, best))) best = candidate;
    };
    if (forFunction) {
        for (const auto& [fname, _] : funcs_) consider(fname);
        for (const auto& b : kBuiltins) consider(b.name);
    } else {
        for (const auto& scope : scopes_) {
            for (const auto& [vname, _] : scope.names) consider(vname);
        }
    }
    return best.empty() ? "" : "; did you mean '" + best + "'?";
}

// ---------------------------------------------------------------------------
// Top level
// ---------------------------------------------------------------------------

void Sema::run() {
    // Pass 1: collect function signatures so functions may be called before
    // they are defined.
    for (auto& fn : prog_.funcs) {
        if (findBuiltin(fn->name) != Builtin::None) {
            diag_.error(fn->loc, "cannot define function '" + fn->name + "': it is a built-in function");
            continue;
        }
        auto [it, inserted] = funcs_.emplace(fn->name, fn.get());
        if (!inserted) {
            diag_.error(fn->loc, "function '" + fn->name + "' is already defined");
            diag_.note(it->second->loc, "previous definition is here");
        }
    }

    auto mainIt = funcs_.find("main");
    if (mainIt == funcs_.end()) {
        diag_.error(SourceLoc{}, "program has no 'main' function");
    } else {
        FuncDecl* m = mainIt->second;
        m->used = true;
        if (!m->params.empty()) diag_.error(m->loc, "'main' must not take parameters");
        if (!m->returnType->is(TypeKind::Void) && !m->returnType->is(TypeKind::Int)) {
            diag_.error(m->loc, "'main' must return 'int' or nothing, not " + quote(m->returnType));
        }
    }

    // Pass 2: globals, in declaration order (each sees only earlier globals).
    pushScope();
    for (auto& g : prog_.globals) checkGlobal(g.get());

    // Pass 3: function bodies (these see every global).
    for (auto& fn : prog_.funcs) checkFunction(fn.get());
    scopes_.pop_back();

    for (auto& fn : prog_.funcs) {
        if (!fn->used && fn->name[0] != '_') {
            diag_.warning(fn->loc, "function '" + fn->name + "' is never called");
        }
    }
}

void Sema::checkGlobal(VarDeclStmt* decl) {
    curFunc_ = nullptr;
    checkVarDecl(decl);
}

void Sema::checkFunction(FuncDecl* fn) {
    curFunc_ = fn;
    pushScope();
    for (size_t i = 0; i < fn->params.size(); ++i) {
        Param& p = fn->params[i];
        if (p.type->is(TypeKind::Void)) diag_.error(p.loc, "parameter cannot have type 'void'");
        Symbol* sym = declare(p.name, p.type, /*isMutable=*/false, p.loc);
        sym->isParam = true;
        if (i >= 6) {
            // Passed on the stack by the caller: above the return address.
            --fn->numSlots;
            sym->offset = 16 + 8 * static_cast<int>(i - 6);
        }
        p.sym = sym;
    }

    bool fallsThrough = checkBlock(fn->body.get());
    if (fallsThrough && !fn->returnType->is(TypeKind::Void) && !fn->returnType->isError()) {
        diag_.error(fn->body->endLoc, "function '" + fn->name + "' must return a value of type " +
                                          quote(fn->returnType) + " on every path");
        diag_.note(fn->loc, "function declared here");
    }
    popScope();
    curFunc_ = nullptr;
}

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

bool Sema::checkBlock(BlockStmt* block) {
    pushScope();
    bool reachable = true;
    bool warned = false;
    for (auto& stmt : block->stmts) {
        if (!reachable && !warned) {
            diag_.warning(stmt->loc, "unreachable code");
            warned = true;
        }
        if (!checkStmt(stmt.get())) reachable = false;
    }
    popScope();
    return reachable;
}

bool Sema::checkStmt(Stmt* stmt) {
    switch (stmt->kind) {
        case StmtKind::Block:
            return checkBlock(as<BlockStmt>(stmt));
        case StmtKind::VarDecl:
            return checkVarDecl(as<VarDeclStmt>(stmt));
        case StmtKind::Assign:
            checkAssign(as<AssignStmt>(stmt));
            return true;
        case StmtKind::If:
            return checkIf(as<IfStmt>(stmt));
        case StmtKind::While: {
            auto* w = as<WhileStmt>(stmt);
            const Type* t = checkExpr(w->cond.get(), Type::boolType());
            expectType(Type::boolType(), t, w->cond->loc, "in 'while' condition");
            loops_.push_back(w);
            checkBlock(w->body.get());
            loops_.pop_back();
            bool infinite = w->cond->kind == ExprKind::BoolLit && as<BoolLitExpr>(w->cond.get())->value;
            return !infinite || w->hasBreak;
        }
        case StmtKind::For:
            return checkFor(as<ForStmt>(stmt));
        case StmtKind::Return: {
            auto* r = as<ReturnStmt>(stmt);
            const Type* want = curFunc_->returnType;
            if (r->value) {
                const Type* t = checkExpr(r->value.get(), want);
                if (want->is(TypeKind::Void)) {
                    diag_.error(r->value->loc, "function '" + curFunc_->name + "' does not return a value");
                } else {
                    expectType(want, t, r->value->loc, "in return value");
                }
            } else if (!want->is(TypeKind::Void) && !want->isError()) {
                diag_.error(r->loc, "function '" + curFunc_->name + "' must return a value of type " + quote(want));
            }
            return false;
        }
        case StmtKind::Break:
        case StmtKind::Continue: {
            const char* word = stmt->kind == StmtKind::Break ? "break" : "continue";
            if (loops_.empty()) {
                diag_.error(stmt->loc, std::string("'") + word + "' outside of a loop");
            } else if (stmt->kind == StmtKind::Break) {
                Stmt* loop = loops_.back();
                if (loop->kind == StmtKind::While) as<WhileStmt>(loop)->hasBreak = true;
                else as<ForStmt>(loop)->hasBreak = true;
            }
            return false;
        }
        case StmtKind::ExprStmt: {
            auto* s = as<ExprStmt>(stmt);
            checkExpr(s->expr.get());
            if (s->expr->kind != ExprKind::Call) {
                if (s->expr->kind == ExprKind::Binary && as<BinaryExpr>(s->expr.get())->op == BinOp::Eq) {
                    diag_.warning(s->expr->loc, "result of '==' comparison is unused; did you mean '='?");
                } else {
                    diag_.warning(s->expr->loc, "expression result is unused");
                }
            }
            return !isExitCall(stmt);
        }
    }
    return true;
}

bool Sema::checkVarDecl(VarDeclStmt* decl) {
    const Type* type = decl->declType;
    if (type && type->is(TypeKind::Void)) {
        diag_.error(decl->loc, "variable cannot have type 'void'");
        type = Type::error();
    }
    if (decl->init) {
        const Type* initType = checkExpr(decl->init.get(), type);
        if (type) {
            expectType(type, initType, decl->init->loc, "in initializer of '" + decl->name + "'");
        } else if (isValueType(initType, decl->init->loc, "initializer of '" + decl->name + "'")) {
            type = initType;
        } else {
            type = Type::error();
        }
    }
    if (!type) {
        if (!decl->init) {
            diag_.error(decl->loc, "variable '" + decl->name + "' needs a type annotation or an initializer");
        }
        type = Type::error();
    }
    decl->sym = declare(decl->name, type, decl->isMutable, decl->loc);
    // Globals may be used by any function; erroneous declarations already
    // produced an error, so an "unused" warning would only add noise.
    if (decl->sym->isGlobal || type->isError()) decl->sym->used = true;
    return true;
}

void Sema::checkAssign(AssignStmt* stmt) {
    Expr* target = stmt->target.get();
    const Type* targetType = Type::error();
    if (target->kind == ExprKind::Var) {
        auto* v = as<VarExpr>(target);
        targetType = checkVar(v);
        if (v->sym && !v->sym->isMutable) {
            if (v->sym->isParam) {
                diag_.error(v->loc, "cannot assign to parameter '" + v->name + "'; parameters are immutable");
                diag_.note(v->sym->loc, "copy it into a 'var' to modify it");
            } else if (v->sym->name.empty() || v->sym->isHidden) {
                diag_.error(v->loc, "cannot assign to this variable");
            } else {
                diag_.error(v->loc, "cannot assign twice to immutable variable '" + v->name + "'");
                diag_.note(v->sym->loc, "declared with 'let' here; use 'var' to make it mutable");
            }
        }
    } else if (target->kind == ExprKind::Index) {
        auto* ix = as<IndexExpr>(target);
        targetType = checkIndex(ix);
        if (ix->base->type && ix->base->type->is(TypeKind::Str)) {
            diag_.error(ix->loc, "cannot assign to a character of a 'str': strings are immutable");
            targetType = Type::error();
        }
    } else {
        checkExpr(target);  // already reported as an invalid target by the parser
        targetType = Type::error();
    }
    if (!target->type) target->type = targetType;

    const Type* valueType = checkExpr(stmt->value.get(), targetType);
    if (stmt->op) {
        warnDivisionByZero(*stmt->op, stmt->value.get(), stmt->loc);
        const Type* result = binaryResult(*stmt->op, targetType, valueType, stmt->loc);
        expectType(targetType, result, stmt->loc,
                   std::string("in compound assignment '") + binOpSpelling(*stmt->op) + "='");
    } else {
        expectType(targetType, valueType, stmt->value->loc, "in assignment");
    }
}

bool Sema::checkIf(IfStmt* stmt) {
    const Type* t = checkExpr(stmt->cond.get(), Type::boolType());
    expectType(Type::boolType(), t, stmt->cond->loc, "in 'if' condition");
    bool thenFalls = checkBlock(stmt->thenBlock.get());
    if (!stmt->elseStmt) return true;
    bool elseFalls = checkStmt(stmt->elseStmt.get());
    return thenFalls || elseFalls;
}

bool Sema::checkFor(ForStmt* stmt) {
    const Type* varType = Type::error();
    const Type* first = checkExpr(stmt->iterable.get());
    if (stmt->end) {
        expectType(Type::intType(), first, stmt->iterable->loc, "in range start");
        const Type* last = checkExpr(stmt->end.get(), Type::intType());
        expectType(Type::intType(), last, stmt->end->loc, "in range end");
        varType = Type::intType();
        stmt->hiddenA = newHidden(Type::intType());
    } else if (first->is(TypeKind::Array)) {
        varType = first->elem;
        stmt->hiddenA = newHidden(first);
        stmt->hiddenB = newHidden(Type::intType());
    } else if (first->is(TypeKind::Str)) {
        varType = Type::intType();
        stmt->hiddenA = newHidden(first);
        stmt->hiddenB = newHidden(Type::intType());
    } else if (!first->isError()) {
        diag_.error(stmt->iterable->loc, "cannot iterate over a value of type " + quote(first) +
                                             "; expected a range (a..b), an array or a string");
    }
    if (!stmt->hiddenA) stmt->hiddenA = newHidden(Type::intType());
    if (!stmt->hiddenB) stmt->hiddenB = newHidden(Type::intType());

    pushScope();
    stmt->varSym = declare(stmt->varName, varType, /*isMutable=*/false, stmt->varLoc);
    loops_.push_back(stmt);
    checkBlock(stmt->body.get());
    loops_.pop_back();
    popScope();
    return true;
}

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

bool Sema::expectType(const Type* expected, const Type* actual, SourceLoc loc, const std::string& context) {
    if (expected->isError() || actual->isError() || expected == actual) return true;
    std::string msg = "mismatched types: expected " + quote(expected) + ", found " + quote(actual);
    if (!context.empty()) msg += " " + context;
    diag_.error(loc, msg);
    return false;
}

bool Sema::isValueType(const Type* t, SourceLoc loc, const std::string& what) {
    if (t->isError()) return false;
    if (t->is(TypeKind::Void)) {
        diag_.error(loc, what + " does not produce a value");
        return false;
    }
    return true;
}

const Type* Sema::checkExpr(Expr* expr, const Type* expected) {
    const Type* t = Type::error();
    switch (expr->kind) {
        case ExprKind::IntLit: t = Type::intType(); break;
        case ExprKind::BoolLit: t = Type::boolType(); break;
        case ExprKind::StrLit: t = Type::strType(); break;
        case ExprKind::Var: t = checkVar(as<VarExpr>(expr)); break;
        case ExprKind::Unary: t = checkUnary(as<UnaryExpr>(expr)); break;
        case ExprKind::Binary: t = checkBinary(as<BinaryExpr>(expr)); break;
        case ExprKind::Call: t = checkCall(as<CallExpr>(expr)); break;
        case ExprKind::Index: t = checkIndex(as<IndexExpr>(expr)); break;
        case ExprKind::ArrayLit: t = checkArrayLit(as<ArrayLitExpr>(expr), expected); break;
        case ExprKind::ArrayRepeat: {
            auto* r = as<ArrayRepeatExpr>(expr);
            const Type* elemExpected = expected && expected->is(TypeKind::Array) ? expected->elem : nullptr;
            const Type* elem = checkExpr(r->value.get(), elemExpected);
            const Type* count = checkExpr(r->count.get(), Type::intType());
            expectType(Type::intType(), count, r->count->loc, "in array length");
            t = isValueType(elem, r->value->loc, "array element") ? Type::arrayOf(elem) : Type::error();
            break;
        }
    }
    expr->type = t;
    return t;
}

const Type* Sema::checkVar(VarExpr* expr) {
    Symbol* sym = lookup(expr->name);
    if (!sym) {
        if (funcs_.count(expr->name) || findBuiltin(expr->name) != Builtin::None) {
            if (funcs_.count(expr->name)) funcs_[expr->name]->used = true;  // avoid a cascading warning
            diag_.error(expr->loc, "'" + expr->name + "' is a function; call it with '" + expr->name + "(...)'");
        } else {
            diag_.error(expr->loc, "cannot find variable '" + expr->name + "' in this scope" +
                                       suggestion(expr->name, false));
        }
        return Type::error();
    }
    sym->used = true;
    expr->sym = sym;
    return sym->type;
}

const Type* Sema::checkUnary(UnaryExpr* expr) {
    const Type* t = checkExpr(expr->operand.get());
    if (t->isError()) return t;
    const Type* want = expr->op == UnOp::Not ? Type::boolType() : Type::intType();
    if (t != want) {
        diag_.error(expr->loc, std::string("cannot apply unary operator '") + unOpSpelling(expr->op) +
                                   "' to a value of type " + quote(t));
        return Type::error();
    }
    return want;
}

const Type* Sema::checkBinary(BinaryExpr* expr) {
    const Type* lhs = checkExpr(expr->lhs.get());
    const Type* rhs = checkExpr(expr->rhs.get(), lhs->is(TypeKind::Array) ? lhs : nullptr);
    warnDivisionByZero(expr->op, expr->rhs.get(), expr->loc);
    return binaryResult(expr->op, lhs, rhs, expr->loc);
}

void Sema::warnDivisionByZero(BinOp op, const Expr* divisor, SourceLoc loc) {
    if ((op == BinOp::Div || op == BinOp::Mod) && divisor->kind == ExprKind::IntLit &&
        as<IntLitExpr>(divisor)->value == 0) {
        diag_.warning(loc, "division by zero; this will fail at runtime");
    }
}

const Type* Sema::binaryResult(BinOp op, const Type* lhs, const Type* rhs, SourceLoc loc) {
    if (lhs->isError() || rhs->isError()) return Type::error();
    const Type* intT = Type::intType();
    const Type* boolT = Type::boolType();
    const Type* strT = Type::strType();
    auto bad = [&]() {
        diag_.error(loc, std::string("cannot apply operator '") + binOpSpelling(op) + "' to " + quote(lhs) +
                             " and " + quote(rhs));
        return Type::error();
    };
    switch (op) {
        case BinOp::Add:
            if (lhs == intT && rhs == intT) return intT;
            if (lhs == strT && rhs == strT) return strT;
            if (lhs == strT || rhs == strT) {
                diag_.error(loc, "cannot apply operator '+' to " + quote(lhs) + " and " + quote(rhs));
                diag_.note(loc, "use to_string(...) to convert a value to a string first");
                return Type::error();
            }
            return bad();
        case BinOp::Sub:
        case BinOp::Mul:
        case BinOp::Div:
        case BinOp::Mod:
        case BinOp::BitAnd:
        case BinOp::BitOr:
        case BinOp::BitXor:
        case BinOp::Shl:
        case BinOp::Shr:
            if (lhs == intT && rhs == intT) return intT;
            return bad();
        case BinOp::Eq:
        case BinOp::Ne:
            if (lhs != rhs) return bad();
            if (lhs == intT || lhs == boolT || lhs == strT) return boolT;
            if (lhs->is(TypeKind::Array)) {
                diag_.error(loc, "arrays cannot be compared with '" + std::string(binOpSpelling(op)) +
                                     "'; compare their elements instead");
                return Type::error();
            }
            return bad();
        case BinOp::Lt:
        case BinOp::Le:
        case BinOp::Gt:
        case BinOp::Ge:
            if (lhs == intT && rhs == intT) return boolT;
            return bad();
        case BinOp::And:
        case BinOp::Or:
            if (lhs == boolT && rhs == boolT) return boolT;
            return bad();
    }
    return bad();
}

const Type* Sema::checkCall(CallExpr* expr) {
    expr->builtin = findBuiltin(expr->callee);
    if (expr->builtin != Builtin::None) return checkBuiltin(expr);

    auto it = funcs_.find(expr->callee);
    if (it == funcs_.end()) {
        for (auto& arg : expr->args) checkExpr(arg.get());
        if (Symbol* sym = lookup(expr->callee)) {
            sym->used = true;  // avoid a cascading "unused" warning
            diag_.error(expr->loc, "'" + expr->callee + "' is a variable, not a function");
        } else {
            diag_.error(expr->loc, "cannot find function '" + expr->callee + "'" + suggestion(expr->callee, true));
        }
        return Type::error();
    }
    FuncDecl* fn = it->second;
    if (fn != curFunc_) fn->used = true;
    expr->func = fn;

    if (expr->args.size() != fn->params.size()) {
        for (auto& arg : expr->args) checkExpr(arg.get());
        diag_.error(expr->loc, "function '" + fn->name + "' takes " + std::to_string(fn->params.size()) +
                                   (fn->params.size() == 1 ? " argument" : " arguments") + " but " +
                                   std::to_string(expr->args.size()) +
                                   (expr->args.size() == 1 ? " was" : " were") + " supplied");
        diag_.note(fn->loc, "'" + fn->name + "' is defined here");
        return fn->returnType;
    }
    for (size_t i = 0; i < expr->args.size(); ++i) {
        const Type* want = fn->params[i].type;
        const Type* got = checkExpr(expr->args[i].get(), want);
        expectType(want, got, expr->args[i]->loc,
                   "in argument " + std::to_string(i + 1) + " ('" + fn->params[i].name + "') of '" + fn->name + "'");
    }
    return fn->returnType;
}

const Type* Sema::checkBuiltin(CallExpr* expr) {
    auto& args = expr->args;
    auto arity = [&](size_t lo, size_t hi) {
        if (args.size() >= lo && args.size() <= hi) return true;
        std::string want = lo == hi ? std::to_string(lo) : std::to_string(lo) + " or " + std::to_string(hi);
        diag_.error(expr->loc, "built-in '" + expr->callee + "' takes " + want +
                                   (hi == 1 && lo == 1 ? " argument" : " arguments") + " but " +
                                   std::to_string(args.size()) + (args.size() == 1 ? " was" : " were") + " supplied");
        for (auto& a : args) checkExpr(a.get());
        return false;
    };
    const Type* intT = Type::intType();

    switch (expr->builtin) {
        case Builtin::Print:
        case Builtin::Println: {
            if (!arity(expr->builtin == Builtin::Print ? 1 : 0, 1)) return Type::voidType();
            if (!args.empty()) {
                const Type* t = checkExpr(args[0].get());
                isValueType(t, args[0]->loc, "argument of '" + expr->callee + "'");
            }
            return Type::voidType();
        }
        case Builtin::Len: {
            if (!arity(1, 1)) return intT;
            const Type* t = checkExpr(args[0].get());
            if (!t->isError() && !t->is(TypeKind::Array) && !t->is(TypeKind::Str)) {
                diag_.error(args[0]->loc, "len() expects an array or a string, found " + quote(t));
            }
            return intT;
        }
        case Builtin::ReadInt:
            arity(0, 0);
            return intT;
        case Builtin::Assert: {
            if (!arity(1, 2)) return Type::voidType();
            expectType(Type::boolType(), checkExpr(args[0].get(), Type::boolType()), args[0]->loc,
                       "in assertion condition");
            if (args.size() == 2) {
                expectType(Type::strType(), checkExpr(args[1].get(), Type::strType()), args[1]->loc,
                           "in assertion message");
            }
            return Type::voidType();
        }
        case Builtin::Exit:
        case Builtin::PrintChar: {
            if (!arity(1, 1)) return Type::voidType();
            expectType(intT, checkExpr(args[0].get(), intT), args[0]->loc,
                       "in argument of '" + expr->callee + "'");
            return Type::voidType();
        }
        case Builtin::Chr: {
            if (!arity(1, 1)) return Type::strType();
            expectType(intT, checkExpr(args[0].get(), intT), args[0]->loc, "in argument of 'chr'");
            return Type::strType();
        }
        case Builtin::ToString: {
            if (!arity(1, 1)) return Type::strType();
            const Type* t = checkExpr(args[0].get());
            if (!t->isError() && !t->is(TypeKind::Int) && !t->is(TypeKind::Bool) && !t->is(TypeKind::Str)) {
                diag_.error(args[0]->loc, "to_string() expects an 'int', 'bool' or 'str', found " + quote(t));
            }
            return Type::strType();
        }
        case Builtin::None:
            break;
    }
    return Type::error();
}

const Type* Sema::checkIndex(IndexExpr* expr) {
    const Type* base = checkExpr(expr->base.get());
    const Type* index = checkExpr(expr->index.get(), Type::intType());
    expectType(Type::intType(), index, expr->index->loc, "in array index");
    if (base->isError()) return base;
    if (base->is(TypeKind::Array)) return base->elem;
    if (base->is(TypeKind::Str)) return Type::intType();  // byte value
    diag_.error(expr->loc, "cannot index into a value of type " + quote(base));
    return Type::error();
}

const Type* Sema::checkArrayLit(ArrayLitExpr* expr, const Type* expected) {
    if (expr->elems.empty()) {
        if (expected && expected->is(TypeKind::Array)) return expected;
        if (expected && expected->isError()) return expected;
        diag_.error(expr->loc, "cannot infer the element type of an empty array literal");
        diag_.note(expr->loc, "add a type annotation, e.g. 'let xs: [int] = [];'");
        return Type::error();
    }
    const Type* elemExpected = expected && expected->is(TypeKind::Array) ? expected->elem : nullptr;
    const Type* elem = checkExpr(expr->elems[0].get(), elemExpected);
    if (!isValueType(elem, expr->elems[0]->loc, "array element")) return Type::error();
    for (size_t i = 1; i < expr->elems.size(); ++i) {
        const Type* t = checkExpr(expr->elems[i].get(), elem);
        expectType(elem, t, expr->elems[i]->loc, "in array element " + std::to_string(i + 1));
    }
    return Type::arrayOf(elem);
}

}  // namespace ember
