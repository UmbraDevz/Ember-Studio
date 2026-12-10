#include "optimize.hpp"

#include <cstdint>

namespace ember {

namespace {

// Two's-complement wrapping arithmetic, matching the generated machine code.
int64_t wrapAdd(int64_t a, int64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) + static_cast<uint64_t>(b)); }
int64_t wrapSub(int64_t a, int64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) - static_cast<uint64_t>(b)); }
int64_t wrapMul(int64_t a, int64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) * static_cast<uint64_t>(b)); }

bool isInt(const Expr* e, int64_t* out = nullptr) {
    if (e->kind != ExprKind::IntLit) return false;
    if (out) *out = as<IntLitExpr>(e)->value;
    return true;
}

bool isBool(const Expr* e, bool* out = nullptr) {
    if (e->kind != ExprKind::BoolLit) return false;
    if (out) *out = as<BoolLitExpr>(e)->value;
    return true;
}

ExprPtr makeInt(SourceLoc loc, int64_t v) {
    auto e = std::make_unique<IntLitExpr>(loc, v);
    e->type = Type::intType();
    return e;
}

ExprPtr makeBool(SourceLoc loc, bool v) {
    auto e = std::make_unique<BoolLitExpr>(loc, v);
    e->type = Type::boolType();
    return e;
}

class Optimizer {
public:
    void run(Program& prog) {
        for (auto& g : prog.globals) {
            if (g->init) foldExpr(g->init);
        }
        for (auto& fn : prog.funcs) foldBlock(fn->body.get());
    }

private:
    void foldExpr(ExprPtr& e) {
        switch (e->kind) {
            case ExprKind::IntLit:
            case ExprKind::BoolLit:
            case ExprKind::StrLit:
            case ExprKind::Var:
                return;
            case ExprKind::Unary:
                foldUnary(e);
                return;
            case ExprKind::Binary:
                foldBinary(e);
                return;
            case ExprKind::Call:
                for (auto& a : as<CallExpr>(e.get())->args) foldExpr(a);
                foldCall(e);
                return;
            case ExprKind::Index: {
                auto* ix = as<IndexExpr>(e.get());
                foldExpr(ix->base);
                foldExpr(ix->index);
                // "abc"[1] with a constant in-range index folds to the byte value.
                int64_t i;
                if (ix->base->kind == ExprKind::StrLit && isInt(ix->index.get(), &i)) {
                    const std::string& s = as<StrLitExpr>(ix->base.get())->value;
                    if (i >= 0 && i < static_cast<int64_t>(s.size())) {
                        e = makeInt(e->loc, static_cast<unsigned char>(s[i]));
                    }
                }
                return;
            }
            case ExprKind::ArrayLit:
                for (auto& el : as<ArrayLitExpr>(e.get())->elems) foldExpr(el);
                return;
            case ExprKind::ArrayRepeat: {
                auto* r = as<ArrayRepeatExpr>(e.get());
                foldExpr(r->value);
                foldExpr(r->count);
                return;
            }
        }
    }

    void foldUnary(ExprPtr& e) {
        auto* u = as<UnaryExpr>(e.get());
        foldExpr(u->operand);
        int64_t i;
        bool b;
        switch (u->op) {
            case UnOp::Neg:
                if (isInt(u->operand.get(), &i)) e = makeInt(e->loc, wrapSub(0, i));
                break;
            case UnOp::BitNot:
                if (isInt(u->operand.get(), &i)) e = makeInt(e->loc, ~i);
                break;
            case UnOp::Not:
                if (isBool(u->operand.get(), &b)) {
                    e = makeBool(e->loc, !b);
                } else if (u->operand->kind == ExprKind::Unary && as<UnaryExpr>(u->operand.get())->op == UnOp::Not) {
                    e = std::move(as<UnaryExpr>(u->operand.get())->operand);  // !!x -> x
                }
                break;
        }
    }

    void foldBinary(ExprPtr& e) {
        auto* bin = as<BinaryExpr>(e.get());
        foldExpr(bin->lhs);
        foldExpr(bin->rhs);
        Expr* l = bin->lhs.get();
        Expr* r = bin->rhs.get();
        SourceLoc loc = e->loc;
        const BinOp op = bin->op;  // `bin` dies as soon as `e` is replaced

        // Short-circuit operators with a constant left operand.
        bool lb, rb;
        if (op == BinOp::And || op == BinOp::Or) {
            bool isAnd = op == BinOp::And;
            if (isBool(l, &lb)) {
                if (lb == isAnd) {
                    e = std::move(bin->rhs);  // true && x -> x ; false || x -> x
                } else {
                    e = makeBool(loc, lb);    // false && x -> false ; true || x -> true
                }
                return;
            }
            if (isBool(r, &rb) && rb == isAnd) {
                e = std::move(bin->lhs);      // x && true -> x ; x || false -> x
            }
            return;
        }

        if (isBool(l, &lb) && isBool(r, &rb)) {
            if (op == BinOp::Eq) e = makeBool(loc, lb == rb);
            if (op == BinOp::Ne) e = makeBool(loc, lb != rb);
            return;
        }

        if (l->kind == ExprKind::StrLit && r->kind == ExprKind::StrLit) {
            const std::string& a = as<StrLitExpr>(l)->value;
            const std::string& b = as<StrLitExpr>(r)->value;
            if (op == BinOp::Add) {
                auto s = std::make_unique<StrLitExpr>(loc, a + b);
                s->type = Type::strType();
                e = std::move(s);
            } else if (op == BinOp::Eq) {
                e = makeBool(loc, a == b);
            } else if (op == BinOp::Ne) {
                e = makeBool(loc, a != b);
            }
            return;
        }

        int64_t a, b;
        bool lc = isInt(l, &a);
        bool rc = isInt(r, &b);

        if ((op == BinOp::Div || op == BinOp::Mod) && rc && b == 0) {
            return;  // left to the runtime check; sema already warned
        }

        if (lc && rc) {
            switch (op) {
                case BinOp::Add: e = makeInt(loc, wrapAdd(a, b)); return;
                case BinOp::Sub: e = makeInt(loc, wrapSub(a, b)); return;
                case BinOp::Mul: e = makeInt(loc, wrapMul(a, b)); return;
                case BinOp::Div: e = makeInt(loc, b == -1 ? wrapSub(0, a) : a / b); return;
                case BinOp::Mod: e = makeInt(loc, b == -1 ? 0 : a % b); return;
                case BinOp::BitAnd: e = makeInt(loc, a & b); return;
                case BinOp::BitOr: e = makeInt(loc, a | b); return;
                case BinOp::BitXor: e = makeInt(loc, a ^ b); return;
                case BinOp::Shl: e = makeInt(loc, static_cast<int64_t>(static_cast<uint64_t>(a) << (b & 63))); return;
                case BinOp::Shr: e = makeInt(loc, a >> (b & 63)); return;
                case BinOp::Eq: e = makeBool(loc, a == b); return;
                case BinOp::Ne: e = makeBool(loc, a != b); return;
                case BinOp::Lt: e = makeBool(loc, a < b); return;
                case BinOp::Le: e = makeBool(loc, a <= b); return;
                case BinOp::Gt: e = makeBool(loc, a > b); return;
                case BinOp::Ge: e = makeBool(loc, a >= b); return;
                default: return;
            }
        }

        // Algebraic identities that do not drop side effects.
        if (rc) {
            if ((op == BinOp::Add || op == BinOp::Sub || op == BinOp::BitOr ||
                 op == BinOp::BitXor || op == BinOp::Shl || op == BinOp::Shr) && b == 0) {
                e = std::move(bin->lhs);
                return;
            }
            if ((op == BinOp::Mul || op == BinOp::Div) && b == 1) {
                e = std::move(bin->lhs);
                return;
            }
        }
        if (lc) {
            if ((op == BinOp::Add || op == BinOp::BitOr || op == BinOp::BitXor) && a == 0) {
                e = std::move(bin->rhs);
                return;
            }
            if (op == BinOp::Mul && a == 1) {
                e = std::move(bin->rhs);
                return;
            }
        }
    }

    void foldCall(ExprPtr& e) {
        auto* call = as<CallExpr>(e.get());
        if (call->args.size() != 1) return;
        Expr* arg = call->args[0].get();
        int64_t i;
        if (call->builtin == Builtin::Len && arg->kind == ExprKind::StrLit) {
            e = makeInt(e->loc, static_cast<int64_t>(as<StrLitExpr>(arg)->value.size()));
        } else if (call->builtin == Builtin::ToString && isInt(arg, &i)) {
            auto s = std::make_unique<StrLitExpr>(e->loc, std::to_string(i));
            s->type = Type::strType();
            e = std::move(s);
        } else if (call->builtin == Builtin::Chr && isInt(arg, &i) && i >= 0 && i <= 255) {
            auto s = std::make_unique<StrLitExpr>(e->loc, std::string(1, static_cast<char>(i)));
            s->type = Type::strType();
            e = std::move(s);
        }
    }

    // Folds a statement, possibly replacing it (e.g. a constant `if`).
    void foldStmt(StmtPtr& s) {
        switch (s->kind) {
            case StmtKind::Block:
                foldBlock(as<BlockStmt>(s.get()));
                return;
            case StmtKind::VarDecl: {
                auto* d = as<VarDeclStmt>(s.get());
                if (d->init) foldExpr(d->init);
                return;
            }
            case StmtKind::Assign: {
                auto* a = as<AssignStmt>(s.get());
                if (a->target->kind == ExprKind::Index) {
                    auto* ix = as<IndexExpr>(a->target.get());
                    foldExpr(ix->base);
                    foldExpr(ix->index);
                }
                foldExpr(a->value);
                return;
            }
            case StmtKind::If: {
                auto* i = as<IfStmt>(s.get());
                foldExpr(i->cond);
                foldBlock(i->thenBlock.get());
                if (i->elseStmt) foldStmt(i->elseStmt);
                bool c;
                if (isBool(i->cond.get(), &c)) {
                    if (c) {
                        s = std::move(i->thenBlock);
                    } else if (i->elseStmt) {
                        s = std::move(i->elseStmt);
                    } else {
                        s = std::make_unique<BlockStmt>(s->loc);
                    }
                }
                return;
            }
            case StmtKind::While: {
                auto* w = as<WhileStmt>(s.get());
                foldExpr(w->cond);
                foldBlock(w->body.get());
                bool c;
                if (isBool(w->cond.get(), &c) && !c) s = std::make_unique<BlockStmt>(s->loc);
                return;
            }
            case StmtKind::For: {
                auto* f = as<ForStmt>(s.get());
                foldExpr(f->iterable);
                if (f->end) foldExpr(f->end);
                foldBlock(f->body.get());
                return;
            }
            case StmtKind::Return: {
                auto* r = as<ReturnStmt>(s.get());
                if (r->value) foldExpr(r->value);
                return;
            }
            case StmtKind::ExprStmt:
                foldExpr(as<ExprStmt>(s.get())->expr);
                return;
            case StmtKind::Break:
            case StmtKind::Continue:
                return;
        }
    }

    void foldBlock(BlockStmt* block) {
        auto& stmts = block->stmts;
        for (size_t i = 0; i < stmts.size(); ++i) {
            foldStmt(stmts[i]);
            StmtKind k = stmts[i]->kind;
            if (k == StmtKind::Return || k == StmtKind::Break || k == StmtKind::Continue) {
                stmts.resize(i + 1);  // everything after is unreachable
                break;
            }
        }
    }

};

}  // namespace

void optimizeProgram(Program& prog) {
    Optimizer opt;
    opt.run(prog);
}

}  // namespace ember
