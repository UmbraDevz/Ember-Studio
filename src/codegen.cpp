#include "codegen.hpp"

#include <string_view>

#include <bit>
#include <cctype>
#include <climits>
#include <cstdio>
#include <vector>

namespace ember {

namespace {

// Minimal "{}" formatter (avoids requiring <format>, so older GCCs work).
void fmtAppend(std::ostringstream& os, std::string_view f) { os << f; }

template <class T, class... Rest>
void fmtAppend(std::ostringstream& os, std::string_view f, const T& value, const Rest&... rest) {
    size_t p = f.find("{}");
    os << f.substr(0, p) << value;
    fmtAppend(os, f.substr(p + 2), rest...);
}

template <class... Args>
std::string fmt(std::string_view f, const Args&... args) {
    std::ostringstream os;
    fmtAppend(os, f, args...);
    return os.str();
}

const char* const kArgRegs[6] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};


std::string asmString(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"') {
            out += "\\\"";
        } else if (c == '\\') {
            out += "\\\\";
        } else if (c >= 0x20 && c < 0x7f) {
            out += static_cast<char>(c);
        } else {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\%03o", c);
            out += buf;
        }
    }
    return out + "\"";
}

std::string escapePercent(const std::string& s) {
    std::string out;
    for (char c : s) {
        out += c;
        if (c == '%') out += '%';
    }
    return out;
}

bool fitsInt32(int64_t v) { return v >= INT32_MIN && v <= INT32_MAX; }

// Type code understood by __ember_print_value.
int typeCode(const Type* t) {
    switch (t->kind) {
        case TypeKind::Bool: return 1;
        case TypeKind::Str: return 2;
        case TypeKind::Array: return 3 + typeCode(t->elem);
        default: return 0;
    }
}

const char* condCode(BinOp op) {
    switch (op) {
        case BinOp::Eq: return "e";
        case BinOp::Ne: return "ne";
        case BinOp::Lt: return "l";
        case BinOp::Le: return "le";
        case BinOp::Gt: return "g";
        case BinOp::Ge: return "ge";
        default: return "?";
    }
}

std::string invertCond(const std::string& cc) {
    if (cc == "e") return "ne";
    if (cc == "ne") return "e";
    if (cc == "l") return "ge";
    if (cc == "ge") return "l";
    if (cc == "le") return "g";
    if (cc == "g") return "le";
    return cc;
}

std::optional<int64_t> intConst(const Expr* e) {
    if (e->kind == ExprKind::IntLit) return as<IntLitExpr>(e)->value;
    return std::nullopt;
}

// Returns s if v == 2^s with 1 <= s <= 30, else -1.
int log2Exact(int64_t v) {
    if (v < 2 || v > (int64_t{1} << 30) || (v & (v - 1)) != 0) return -1;
    return std::countr_zero(static_cast<uint64_t>(v));
}

// Line-based peephole optimizer for the generated code. Each rule looks at
// two adjacent lines only, so labels act as barriers automatically.
std::string peephole(const std::string& code) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start < code.size()) {
        size_t end = code.find('\n', start);
        if (end == std::string::npos) end = code.size();
        std::string line = code.substr(start, end - start);
        start = end + 1;

        // jmp L / L:  ->  L:
        if (!out.empty() && !line.empty() && line.back() == ':' &&
            out.back() == "\tjmp " + line.substr(0, line.size() - 1)) {
            out.pop_back();
        }
        if (!out.empty()) {
            std::string& prev = out.back();
            // push %rax / pop %rax  ->  nothing;  push %rax / pop %rcx  ->  mov %rax, %rcx
            if (prev == "\tpush %rax" && line == "\tpop %rax") {
                out.pop_back();
                continue;
            }
            if (prev == "\tpush %rax" && line == "\tpop %rcx") {
                prev = "\tmov %rax, %rcx";
                continue;
            }
            // mov %R, X / mov X, %rax  ->  mov %R, X / mov %R, %rax  (dropped if R is %rax)
            if (prev.rfind("\tmov %r", 0) == 0) {
                size_t comma = prev.find(", ");
                std::string reg = prev.substr(5, comma - 5);
                std::string dst = prev.substr(comma + 2);
                bool isReg64 = reg.size() == 4 || (reg.size() == 3 && std::isdigit(static_cast<unsigned char>(reg[2])));
                if (isReg64 && line == "\tmov " + dst + ", %rax") {
                    if (reg == "%rax") continue;
                    line = "\tmov " + reg + ", %rax";
                }
            }
        }
        out.push_back(std::move(line));
    }
    std::string result;
    result.reserve(code.size());
    for (const auto& l : out) {
        result += l;
        result += '\n';
    }
    return result;
}

}  // namespace

CodeGen::CodeGen(const Program& prog, std::string sourceName, Target target)
    : prog_(prog), sourceName_(std::move(sourceName)), target_(target) {}

// ELF symbol metadata; PE/COFF has no equivalent directives.
void CodeGen::beginFunction(const std::string& name) {
    if (target_ == Target::Linux) out_ << "\n\t.type " << name << ", @function\n";
    else out_ << "\n";
    out_ << name << ":\n";
}

void CodeGen::endFunction(const std::string& name) {
    if (target_ == Target::Linux) out_ << "\t.size " << name << ", .-" << name << "\n";
}

// ---------------------------------------------------------------------------
// Emission helpers
// ---------------------------------------------------------------------------

void CodeGen::ins(const std::string& text) { out_ << '\t' << text << '\n'; }
void CodeGen::label(const std::string& name) { out_ << name << ":\n"; }
std::string CodeGen::newLabel() { return ".L" + std::to_string(labelCounter_++); }

void CodeGen::push() {
    ins("push %rax");
    ++depth_;
}

void CodeGen::pop(const char* reg) {
    ins(std::string("pop ") + reg);
    --depth_;
}

// Calls a function whose arguments are already in registers, keeping the
// stack 16-byte aligned as the ABI requires.
void CodeGen::callRuntime(const std::string& fn) {
    if (depth_ % 2 != 0) {
        ins("sub $8, %rsp");
        ins("call " + fn);
        ins("add $8, %rsp");
    } else {
        ins("call " + fn);
    }
}

std::string CodeGen::strLabel(const std::string& value) {
    auto it = strings_.find(value);
    if (it != strings_.end()) return it->second;
    std::string name = ".LS" + std::to_string(stringOrder_.size());
    strings_.emplace(value, name);
    stringOrder_.emplace_back(value, name);
    return name;
}

std::string CodeGen::symAddr(const Symbol* sym) const {
    if (sym->isGlobal) return "eg_" + sym->name + "(%rip)";
    return std::to_string(sym->offset) + "(%rbp)";
}

// An operand usable directly as the source of an instruction (an immediate
// or a variable in memory), or "" if the expression must be computed.
std::string CodeGen::simpleOperand(const Expr* e) const {
    switch (e->kind) {
        case ExprKind::IntLit: {
            int64_t v = as<IntLitExpr>(e)->value;
            return fitsInt32(v) ? "$" + std::to_string(v) : "";
        }
        case ExprKind::BoolLit:
            return as<BoolLitExpr>(e)->value ? "$1" : "$0";
        case ExprKind::Var:
            return symAddr(as<VarExpr>(e)->sym);
        default:
            return "";
    }
}

// Failure stubs live out of line so that the hot path is a single
// compare-and-branch. They expect the register state documented below.
std::string CodeGen::boundsStub(int line) {  // %rax = array, %rcx = index
    std::string l = newLabel();
    stubs_.push_back(fmt(
        "{}:\n\tlea .Lmsg_bounds(%rip), %rdi\n\tmov ${}, %esi\n\tmov %rcx, %rdx\n\tmov -8(%rax), %rcx\n"
        "\tcall __ember_panic\n",
        l, line));
    return l;
}

std::string CodeGen::divZeroStub(int line) {
    std::string l = newLabel();
    stubs_.push_back(fmt("{}:\n\tlea .Lmsg_div(%rip), %rdi\n\tmov ${}, %esi\n\tcall __ember_panic\n", l, line));
    return l;
}

std::string CodeGen::negSizeStub(int line) {  // %rax = offending value
    std::string l = newLabel();
    stubs_.push_back(fmt(
        "{}:\n\tlea .Lmsg_negsize(%rip), %rdi\n\tmov ${}, %esi\n\tmov %rax, %rdx\n\tcall __ember_panic\n", l, line));
    return l;
}

void CodeGen::flushStubs() {
    for (const auto& s : stubs_) out_ << s;
    stubs_.clear();
}

// ---------------------------------------------------------------------------
// Program structure
// ---------------------------------------------------------------------------

std::string CodeGen::generate() {
    out_ << "# Generated by emberc from " << sourceName_ << "\n";
    out_ << "\t.text\n";
    for (const auto& fn : prog_.funcs) genFunction(fn.get());
    genInit();
    genEntry();
    std::string code = peephole(out_.str());
    out_.str("");
    out_ << code << runtimeAssembly(target_);

    std::string file = escapePercent(sourceName_);
    // The runtime leaves its read-only data section open.
    out_ << ".Lmsg_bounds:\n\t.string "
         << asmString(file + ":%lld: runtime error: index %lld out of bounds for length %lld\n") << "\n";
    out_ << ".Lmsg_div:\n\t.string " << asmString(file + ":%lld: runtime error: division by zero\n") << "\n";
    out_ << ".Lmsg_negsize:\n\t.string " << asmString(file + ":%lld: runtime error: negative array length %lld\n")
         << "\n";
    out_ << ".Lmsg_chr:\n\t.string " << asmString(file + ":%lld: runtime error: chr() argument %lld is not in 0..255\n")
         << "\n";
    out_ << ".Lmsg_assert:\n\t.string " << asmString(file + ":%lld: assertion failed\n") << "\n";
    out_ << ".Lmsg_assert_msg:\n\t.string " << asmString(file + ":%lld: assertion failed: %.*s\n") << "\n";
    for (const auto& [value, name] : stringOrder_) {
        out_ << "\t.p2align 3\n\t.quad " << value.size() << "\n" << name << ":\n\t.string " << asmString(value) << "\n";
    }

    if (!prog_.globals.empty()) {
        out_ << "\n\t.data\n";
        for (const auto& g : prog_.globals) {
            int64_t value = 0;
            if (g->init && g->init->kind == ExprKind::IntLit) value = as<IntLitExpr>(g->init.get())->value;
            if (g->init && g->init->kind == ExprKind::BoolLit) value = as<BoolLitExpr>(g->init.get())->value;
            out_ << "\t.p2align 3\neg_" << g->name << ":\n\t.quad " << value << "\n";
        }
    }
    if (target_ == Target::Linux) out_ << "\n\t.section .note.GNU-stack,\"\",@progbits\n";
    return out_.str();
}

void CodeGen::genFunction(const FuncDecl* fn) {
    curFunc_ = fn;
    depth_ = 0;
    retLabel_ = newLabel();
    std::string name = "ef_" + fn->name;
    int frame = (fn->numSlots * 8 + 15) & ~15;

    beginFunction(name);
    ins("push %rbp");
    ins("mov %rsp, %rbp");
    if (frame > 0) ins(fmt("sub ${}, %rsp", frame));
    for (size_t i = 0; i < fn->params.size() && i < 6; ++i) {
        ins(fmt("mov {}, {}", kArgRegs[i], symAddr(fn->params[i].sym)));
    }

    genBlock(fn->body.get());

    label(retLabel_);
    if (fn->returnType->is(TypeKind::Void)) ins("xor %eax, %eax");
    ins("leave");
    ins("ret");
    flushStubs();
    endFunction(name);
    curFunc_ = nullptr;
}

// Runs global initializers that are not compile-time constants.
void CodeGen::genInit() {
    depth_ = 0;
    beginFunction("__ember_init");
    ins("push %rbp");
    ins("mov %rsp, %rbp");
    for (const auto& g : prog_.globals) {
        const Expr* init = g->init.get();
        if (init && (init->kind == ExprKind::IntLit || init->kind == ExprKind::BoolLit)) continue;
        if (!init && (g->sym->type->is(TypeKind::Int) || g->sym->type->is(TypeKind::Bool))) continue;
        if (init) {
            genExpr(init);
        } else {
            genDefaultValue(g->sym->type);
        }
        ins("mov %rax, " + symAddr(g->sym));
    }
    ins("pop %rbp");
    ins("ret");
    flushStubs();
}

void CodeGen::genEntry() {
    const FuncDecl* mainFn = nullptr;
    for (const auto& fn : prog_.funcs) {
        if (fn->name == "main") mainFn = fn.get();
    }
    out_ << "\n\t.globl main\n";
    beginFunction("main");
    ins("push %rbp");
    ins("mov %rsp, %rbp");
    // On Windows %rdi and %rsi are callee-saved, but Ember code uses them freely.
    bool win = target_ == Target::Windows;
    if (win) {
        ins("push %rdi");
        ins("push %rsi");
    }
    ins("call __ember_install_handlers");
    ins("call __ember_init");
    ins("call ef_main");
    if (mainFn && mainFn->returnType->is(TypeKind::Void)) ins("xor %eax, %eax");
    if (win) {
        ins("pop %rsi");
        ins("pop %rdi");
    }
    ins("pop %rbp");
    ins("ret");
    endFunction("main");
}

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

void CodeGen::genBlock(const BlockStmt* block) {
    for (const auto& s : block->stmts) genStmt(s.get());
}

void CodeGen::genStmt(const Stmt* stmt) {
    switch (stmt->kind) {
        case StmtKind::Block:
            genBlock(as<BlockStmt>(stmt));
            break;
        case StmtKind::VarDecl:
            genVarDecl(as<VarDeclStmt>(stmt));
            break;
        case StmtKind::Assign:
            genAssign(as<AssignStmt>(stmt));
            break;
        case StmtKind::If:
            genIf(as<IfStmt>(stmt));
            break;
        case StmtKind::While:
            genWhile(as<WhileStmt>(stmt));
            break;
        case StmtKind::For:
            genFor(as<ForStmt>(stmt));
            break;
        case StmtKind::Return: {
            auto* r = as<ReturnStmt>(stmt);
            if (r->value) genExpr(r->value.get());
            ins("jmp " + retLabel_);
            break;
        }
        case StmtKind::Break:
            ins("jmp " + loops_.back().second);
            break;
        case StmtKind::Continue:
            ins("jmp " + loops_.back().first);
            break;
        case StmtKind::ExprStmt:
            genExpr(as<ExprStmt>(stmt)->expr.get());
            break;
    }
}

void CodeGen::genDefaultValue(const Type* type) {
    switch (type->kind) {
        case TypeKind::Str:
            ins("lea " + strLabel("") + "(%rip), %rax");
            break;
        case TypeKind::Array:
            ins("lea __ember_empty(%rip), %rax");
            break;
        default:
            ins("xor %eax, %eax");
            break;
    }
}

void CodeGen::genVarDecl(const VarDeclStmt* decl) {
    std::string addr = symAddr(decl->sym);
    if (decl->init) {
        std::string opnd = simpleOperand(decl->init.get());
        if (!opnd.empty() && opnd[0] == '$') {
            ins(fmt("movq {}, {}", opnd, addr));
            return;
        }
        genExpr(decl->init.get());
    } else {
        genDefaultValue(decl->sym->type);
    }
    ins("mov %rax, " + addr);
}

static const char* inPlaceMnemonic(BinOp op) {
    switch (op) {
        case BinOp::Add: return "addq";
        case BinOp::Sub: return "subq";
        case BinOp::BitAnd: return "andq";
        case BinOp::BitOr: return "orq";
        case BinOp::BitXor: return "xorq";
        default: return nullptr;
    }
}

void CodeGen::genAssign(const AssignStmt* stmt) {
    int line = stmt->loc.line;
    const Expr* value = stmt->value.get();
    std::string valOp = simpleOperand(value);
    bool valImm = !valOp.empty() && valOp[0] == '$';
    bool isStrConcat = stmt->op && *stmt->op == BinOp::Add && stmt->target->type->is(TypeKind::Str);

    if (stmt->target->kind == ExprKind::Var) {
        std::string addr = symAddr(as<VarExpr>(stmt->target.get())->sym);
        if (!stmt->op) {
            if (valImm) {
                ins(fmt("movq {}, {}", valOp, addr));
            } else {
                genExpr(value);
                ins("mov %rax, " + addr);
            }
            return;
        }
        if (isStrConcat) {
            genExpr(value);
            ins("mov %rax, %rsi");
            ins("mov " + addr + ", %rdi");
            callRuntime("__ember_str_concat");
            ins("mov %rax, " + addr);
            return;
        }
        if (valImm && inPlaceMnemonic(*stmt->op)) {
            ins(fmt("{} {}, {}", inPlaceMnemonic(*stmt->op), valOp, addr));
            return;
        }
        std::optional<int64_t> k = valImm ? intConst(value) : std::nullopt;
        if (valOp.empty()) {
            genExpr(value);
            ins("mov %rax, %rcx");
            valOp = "%rcx";
        }
        ins("mov " + addr + ", %rax");
        genArithOp(*stmt->op, valOp, k, line);
        ins("mov %rax, " + addr);
        return;
    }

    // Array element assignment.
    const auto* ix = as<IndexExpr>(stmt->target.get());
    if (!stmt->op) {
        std::string idxOp = simpleOperand(ix->index.get());
        if (!idxOp.empty() && !valOp.empty()) {
            genExpr(ix->base.get());
            ins("mov " + idxOp + ", %rcx");
            ins("cmp -8(%rax), %rcx");
            ins("jae " + boundsStub(ix->loc.line));
            if (valImm) {
                ins(fmt("movq {}, (%rax,%rcx,8)", valOp));
            } else {
                ins("mov " + valOp + ", %rdx");
                ins("mov %rdx, (%rax,%rcx,8)");
            }
            return;
        }
        genExpr(ix->base.get());
        push();
        genExpr(ix->index.get());
        push();
        genExpr(value);
        ins("mov %rax, %rdx");
        pop("%rcx");
        pop("%rax");
        ins("cmp -8(%rax), %rcx");
        ins("jae " + boundsStub(ix->loc.line));
        ins("mov %rdx, (%rax,%rcx,8)");
        return;
    }

    genIndexBaseAndIndex(ix);
    if (valImm && inPlaceMnemonic(*stmt->op)) {
        ins(fmt("{} {}, (%rax,%rcx,8)", inPlaceMnemonic(*stmt->op), valOp));
        return;
    }
    ins("lea (%rax,%rcx,8), %rax");
    push();
    genExpr(value);
    ins("mov %rax, %rcx");
    ins("mov (%rsp), %rax");
    ins("mov (%rax), %rax");
    if (isStrConcat) {
        ins("mov %rax, %rdi");
        ins("mov %rcx, %rsi");
        callRuntime("__ember_str_concat");
    } else {
        genArithOp(*stmt->op, "%rcx", std::nullopt, line);
    }
    pop("%rdx");
    ins("mov %rax, (%rdx)");
}

void CodeGen::genIf(const IfStmt* stmt) {
    std::string elseLabel = newLabel();
    genBranch(stmt->cond.get(), elseLabel, false);
    genBlock(stmt->thenBlock.get());
    if (stmt->elseStmt) {
        std::string endLabel = newLabel();
        ins("jmp " + endLabel);
        label(elseLabel);
        genStmt(stmt->elseStmt.get());
        label(endLabel);
    } else {
        label(elseLabel);
    }
}

// Loops are laid out with the test at the bottom so that each iteration
// executes a single conditional branch.
void CodeGen::genWhile(const WhileStmt* stmt) {
    std::string body = newLabel(), cond = newLabel(), end = newLabel();
    ins("jmp " + cond);
    label(body);
    loops_.emplace_back(cond, end);
    genBlock(stmt->body.get());
    loops_.pop_back();
    label(cond);
    genBranch(stmt->cond.get(), body, true);
    label(end);
}

void CodeGen::genFor(const ForStmt* stmt) {
    std::string body = newLabel(), cont = newLabel(), cond = newLabel(), end = newLabel();
    std::string var = symAddr(stmt->varSym);

    if (stmt->end) {
        genExpr(stmt->iterable.get());
        ins("mov %rax, " + var);
        std::string endOp = simpleOperand(stmt->end.get());
        if (endOp.empty() || endOp[0] != '$') {
            genExpr(stmt->end.get());
            endOp = symAddr(stmt->hiddenA);
            ins("mov %rax, " + endOp);
        }
        ins("jmp " + cond);
        label(body);
        loops_.emplace_back(cont, end);
        genBlock(stmt->body.get());
        loops_.pop_back();
        label(cont);
        ins("incq " + var);
        label(cond);
        ins("mov " + var + ", %rax");
        ins("cmp " + endOp + ", %rax");
        ins(std::string(stmt->inclusive ? "jle " : "jl ") + body);
        label(end);
        return;
    }

    bool isStr = stmt->iterable->type->is(TypeKind::Str);
    std::string arr = symAddr(stmt->hiddenA);
    std::string idx = symAddr(stmt->hiddenB);
    genExpr(stmt->iterable.get());
    ins("mov %rax, " + arr);
    ins("movq $0, " + idx);
    ins("jmp " + cond);
    label(body);
    ins("mov " + arr + ", %rax");
    ins("mov " + idx + ", %rcx");
    ins(isStr ? "movzbl (%rax,%rcx), %eax" : "mov (%rax,%rcx,8), %rax");
    ins("mov %rax, " + var);
    loops_.emplace_back(cont, end);
    genBlock(stmt->body.get());
    loops_.pop_back();
    label(cont);
    ins("incq " + idx);
    label(cond);
    ins("mov " + idx + ", %rcx");
    ins("mov " + arr + ", %rax");
    ins("cmp -8(%rax), %rcx");
    ins("jl " + body);
    label(end);
}

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

void CodeGen::genExpr(const Expr* e) {
    switch (e->kind) {
        case ExprKind::IntLit: {
            int64_t v = as<IntLitExpr>(e)->value;
            if (v == 0) {
                ins("xor %eax, %eax");
            } else if (fitsInt32(v)) {
                ins(fmt("mov ${}, %rax", v));
            } else {
                ins(fmt("movabs ${}, %rax", v));
            }
            break;
        }
        case ExprKind::BoolLit:
            ins(as<BoolLitExpr>(e)->value ? "mov $1, %eax" : "xor %eax, %eax");
            break;
        case ExprKind::StrLit:
            ins("lea " + strLabel(as<StrLitExpr>(e)->value) + "(%rip), %rax");
            break;
        case ExprKind::Var:
            ins("mov " + symAddr(as<VarExpr>(e)->sym) + ", %rax");
            break;
        case ExprKind::Unary: {
            auto* u = as<UnaryExpr>(e);
            genExpr(u->operand.get());
            switch (u->op) {
                case UnOp::Neg: ins("neg %rax"); break;
                case UnOp::Not: ins("xor $1, %eax"); break;
                case UnOp::BitNot: ins("not %rax"); break;
            }
            break;
        }
        case ExprKind::Binary:
            genBinary(as<BinaryExpr>(e));
            break;
        case ExprKind::Call:
            genCall(as<CallExpr>(e));
            break;
        case ExprKind::Index:
            genIndex(as<IndexExpr>(e));
            break;
        case ExprKind::ArrayLit: {
            auto* lit = as<ArrayLitExpr>(e);
            if (lit->elems.empty()) {
                ins("lea __ember_empty(%rip), %rax");
                break;
            }
            ins(fmt("mov ${}, %edi", lit->elems.size()));
            callRuntime("__ember_alloc_array");
            push();
            for (size_t i = 0; i < lit->elems.size(); ++i) {
                const Expr* el = lit->elems[i].get();
                std::string opnd = simpleOperand(el);
                if (!opnd.empty() && opnd[0] == '$') {
                    if (opnd == "$0") continue;  // memory is already zeroed
                    ins("mov (%rsp), %rcx");
                    ins(fmt("movq {}, {}(%rcx)", opnd, 8 * i));
                } else {
                    genExpr(el);
                    ins("mov (%rsp), %rcx");
                    ins(fmt("mov %rax, {}(%rcx)", 8 * i));
                }
            }
            pop("%rax");
            break;
        }
        case ExprKind::ArrayRepeat: {
            // [value; count]: the value expression is evaluated once per
            // element, so `[[0; m]; n]` creates n distinct rows.
            auto* r = as<ArrayRepeatExpr>(e);
            std::string valOp = simpleOperand(r->value.get());
            if (!valOp.empty()) {
                genExpr(r->count.get());
                ins("test %rax, %rax");
                ins("js " + negSizeStub(e->loc.line));
                ins("mov %rax, %rdi");
                ins("mov " + valOp + ", %rsi");
                callRuntime("__ember_array_repeat");
                break;
            }
            std::string loop = newLabel(), done = newLabel();
            genExpr(r->count.get());
            ins("test %rax, %rax");
            ins("js " + negSizeStub(e->loc.line));
            push();  // 16(%rsp): count
            ins("mov %rax, %rdi");
            callRuntime("__ember_alloc_array");
            push();  // 8(%rsp): array
            ins("pushq $0");  // (%rsp): index
            ++depth_;
            label(loop);
            ins("mov (%rsp), %rcx");
            ins("cmp 16(%rsp), %rcx");
            ins("jge " + done);
            genExpr(r->value.get());
            ins("mov (%rsp), %rcx");
            ins("mov 8(%rsp), %rdx");
            ins("mov %rax, (%rdx,%rcx,8)");
            ins("incq (%rsp)");
            ins("jmp " + loop);
            label(done);
            ins("mov 8(%rsp), %rax");
            ins("add $24, %rsp");
            depth_ -= 3;
            break;
        }
    }
}

void CodeGen::genBinary(const BinaryExpr* e) {
    const Expr* lhs = e->lhs.get();
    const Expr* rhs = e->rhs.get();

    if (e->op == BinOp::And || e->op == BinOp::Or) {
        std::string falseLabel = newLabel(), endLabel = newLabel();
        genBranch(e, falseLabel, false);
        ins("mov $1, %eax");
        ins("jmp " + endLabel);
        label(falseLabel);
        ins("xor %eax, %eax");
        label(endLabel);
        return;
    }

    if (isComparison(e->op)) {
        if (lhs->type->is(TypeKind::Str)) {
            genExpr(lhs);
            push();
            genExpr(rhs);
            ins("mov %rax, %rsi");
            pop("%rdi");
            callRuntime("__ember_str_eq");
            if (e->op == BinOp::Ne) ins("xor $1, %eax");
            return;
        }
        std::string cc = genCompare(e);
        ins("set" + cc + " %al");
        ins("movzbl %al, %eax");
        return;
    }

    if (e->op == BinOp::Add && e->type->is(TypeKind::Str)) {
        genExpr(lhs);
        push();
        genExpr(rhs);
        ins("mov %rax, %rsi");
        pop("%rdi");
        callRuntime("__ember_str_concat");
        return;
    }

    std::string opnd = simpleOperand(rhs);
    std::optional<int64_t> k = !opnd.empty() && opnd[0] == '$' ? intConst(rhs) : std::nullopt;
    genExpr(lhs);
    if (opnd.empty()) {
        push();
        genExpr(rhs);
        ins("mov %rax, %rcx");
        pop("%rax");
        opnd = "%rcx";
    }
    genArithOp(e->op, opnd, k, e->loc.line);
}

// %rax = %rax <op> operand. `constant` is set when operand is an immediate.
void CodeGen::genArithOp(BinOp op, const std::string& operand, std::optional<int64_t> k, int line) {
    switch (op) {
        case BinOp::Add: ins("add " + operand + ", %rax"); return;
        case BinOp::Sub: ins("sub " + operand + ", %rax"); return;
        case BinOp::BitAnd: ins("and " + operand + ", %rax"); return;
        case BinOp::BitOr: ins("or " + operand + ", %rax"); return;
        case BinOp::BitXor: ins("xor " + operand + ", %rax"); return;
        case BinOp::Mul:
            if (k && log2Exact(*k) > 0) {
                ins(fmt("sal ${}, %rax", log2Exact(*k)));
            } else if (k) {
                ins(fmt("imul ${}, %rax, %rax", *k));
            } else {
                ins("imul " + operand + ", %rax");
            }
            return;
        case BinOp::Shl:
        case BinOp::Shr: {
            const char* mn = op == BinOp::Shl ? "sal" : "sar";
            if (k) {
                ins(fmt("{} ${}, %rax", mn, *k & 63));
            } else {
                if (operand != "%rcx") ins("mov " + operand + ", %rcx");
                ins(fmt("{} %cl, %rax", mn));
            }
            return;
        }
        case BinOp::Div:
        case BinOp::Mod: {
            bool isMod = op == BinOp::Mod;
            int shift = k ? log2Exact(*k) : -1;
            if (shift > 0) {
                // Signed division by 2^s, rounding toward zero.
                ins("mov %rax, %rdx");
                ins("sar $63, %rdx");
                ins(fmt("shr ${}, %rdx", 64 - shift));
                if (isMod) {
                    ins("lea (%rax,%rdx), %rcx");
                    ins(fmt("and ${}, %rcx", -*k));
                    ins("sub %rcx, %rax");
                } else {
                    ins("add %rdx, %rax");
                    ins(fmt("sar ${}, %rax", shift));
                }
                return;
            }
            if (operand != "%rcx") ins("mov " + operand + ", %rcx");
            if (k && *k != 0 && *k != -1) {
                ins("cqo");
                ins("idiv %rcx");
                if (isMod) ins("mov %rdx, %rax");
                return;
            }
            // Check for zero (runtime error) and -1 (INT64_MIN / -1 would trap).
            std::string normal = newLabel(), done = newLabel();
            ins("test %rcx, %rcx");
            ins("je " + divZeroStub(line));
            ins("cmp $-1, %rcx");
            ins("jne " + normal);
            ins(isMod ? "xor %eax, %eax" : "neg %rax");
            ins("jmp " + done);
            label(normal);
            ins("cqo");
            ins("idiv %rcx");
            if (isMod) ins("mov %rdx, %rax");
            label(done);
            return;
        }
        default:
            return;
    }
}

std::string CodeGen::genCompare(const BinaryExpr* e) {
    std::string opnd = simpleOperand(e->rhs.get());
    genExpr(e->lhs.get());
    if (opnd.empty()) {
        push();
        genExpr(e->rhs.get());
        ins("mov %rax, %rcx");
        pop("%rax");
        opnd = "%rcx";
    }
    if (opnd == "$0") {
        ins("test %rax, %rax");
    } else {
        ins("cmp " + opnd + ", %rax");
    }
    return condCode(e->op);
}

// Emits a jump to `target` taken when the boolean expression equals `jumpIf`.
void CodeGen::genBranch(const Expr* e, const std::string& target, bool jumpIf) {
    if (e->kind == ExprKind::BoolLit) {
        if (as<BoolLitExpr>(e)->value == jumpIf) ins("jmp " + target);
        return;
    }
    if (e->kind == ExprKind::Unary && as<UnaryExpr>(e)->op == UnOp::Not) {
        genBranch(as<UnaryExpr>(e)->operand.get(), target, !jumpIf);
        return;
    }
    if (e->kind == ExprKind::Binary) {
        auto* b = as<BinaryExpr>(e);
        if (b->op == BinOp::And || b->op == BinOp::Or) {
            bool isAnd = b->op == BinOp::And;
            if (isAnd != jumpIf) {
                // and/false or or/true: either operand decides on its own.
                genBranch(b->lhs.get(), target, jumpIf);
                genBranch(b->rhs.get(), target, jumpIf);
            } else {
                std::string skip = newLabel();
                genBranch(b->lhs.get(), skip, !jumpIf);
                genBranch(b->rhs.get(), target, jumpIf);
                label(skip);
            }
            return;
        }
        if (isComparison(b->op) && !b->lhs->type->is(TypeKind::Str)) {
            std::string cc = genCompare(b);
            ins("j" + (jumpIf ? cc : invertCond(cc)) + " " + target);
            return;
        }
    }
    genExpr(e);
    ins("test %rax, %rax");
    ins((jumpIf ? "jne " : "je ") + target);
}

void CodeGen::genCall(const CallExpr* e) {
    if (e->builtin != Builtin::None) {
        genBuiltin(e);
        return;
    }
    std::string fn = "ef_" + e->callee;
    size_t n = e->args.size();
    size_t nstack = n > 6 ? n - 6 : 0;

    bool allSimple = nstack == 0;
    for (const auto& a : e->args) allSimple = allSimple && !simpleOperand(a.get()).empty();

    if (allSimple) {
        for (size_t i = 0; i < n; ++i) ins("mov " + simpleOperand(e->args[i].get()) + ", " + kArgRegs[i]);
        callRuntime(fn);
        return;
    }
    if (n == 1) {
        genExpr(e->args[0].get());
        ins("mov %rax, %rdi");
        callRuntime(fn);
        return;
    }

    // Evaluate arguments left to right onto the stack, then move the first
    // six into registers. Stack arguments are re-pushed in reverse so that
    // argument 7 ends up at the lowest address, as the ABI requires.
    int pad = static_cast<int>((depth_ + n + nstack) % 2);
    if (pad) {
        ins("sub $8, %rsp");
        ++depth_;
    }
    for (const auto& a : e->args) {
        genExpr(a.get());
        push();
    }
    for (size_t j = n; j-- > 6;) {
        ins(fmt("pushq {}(%rsp)", 16 * (n - 1 - j)));
        ++depth_;
    }
    for (size_t i = 0; i < n && i < 6; ++i) {
        ins(fmt("mov {}(%rsp), {}", 8 * (nstack + n - 1 - i), kArgRegs[i]));
    }
    ins("call " + fn);
    int total = static_cast<int>(n + nstack) + pad;
    ins(fmt("add ${}, %rsp", 8 * total));
    depth_ -= total;
}

void CodeGen::genPrint(const Expr* arg) {
    genExpr(arg);
    ins("mov %rax, %rdi");
    switch (arg->type->kind) {
        case TypeKind::Bool: callRuntime("__ember_print_bool"); break;
        case TypeKind::Str: callRuntime("__ember_print_str"); break;
        case TypeKind::Array:
            ins(fmt("mov ${}, %esi", typeCode(arg->type->elem)));
            callRuntime("__ember_print_array");
            break;
        default: callRuntime("__ember_print_int"); break;
    }
}

void CodeGen::genBuiltin(const CallExpr* e) {
    int line = e->loc.line;
    switch (e->builtin) {
        case Builtin::Print:
            genPrint(e->args[0].get());
            break;
        case Builtin::Println:
            if (!e->args.empty()) genPrint(e->args[0].get());
            callRuntime("__ember_newline");
            break;
        case Builtin::Len:
            genExpr(e->args[0].get());
            ins("mov -8(%rax), %rax");
            break;
        case Builtin::ReadInt:
            callRuntime("__ember_read_int");
            break;
        case Builtin::Assert: {
            std::string ok = newLabel();
            genBranch(e->args[0].get(), ok, true);
            if (e->args.size() == 2) {
                genExpr(e->args[1].get());
                ins("mov %rax, %rcx");
                ins("mov -8(%rax), %rdx");
                ins("lea .Lmsg_assert_msg(%rip), %rdi");
            } else {
                ins("lea .Lmsg_assert(%rip), %rdi");
            }
            ins(fmt("mov ${}, %esi", line));
            ins("call __ember_panic");
            label(ok);
            break;
        }
        case Builtin::Exit:
            genExpr(e->args[0].get());
            ins("mov %rax, %rdi");
            callRuntime("__ember_exit");
            break;
        case Builtin::PrintChar:
            genExpr(e->args[0].get());
            ins("mov %rax, %rdi");
            callRuntime("__ember_print_char");
            break;
        case Builtin::ToString: {
            const Expr* arg = e->args[0].get();
            genExpr(arg);
            if (arg->type->is(TypeKind::Int)) {
                ins("mov %rax, %rdi");
                callRuntime("__ember_int_to_string");
            } else if (arg->type->is(TypeKind::Bool)) {
                ins("test %rax, %rax");
                ins("lea .Lrt_true(%rip), %rax");
                ins("lea .Lrt_false(%rip), %rcx");
                ins("cmove %rcx, %rax");
            }
            break;
        }
        case Builtin::Chr: {
            genExpr(e->args[0].get());
            std::string bad = newLabel();
            ins("cmp $255, %rax");
            ins("ja " + bad);
            stubs_.push_back(fmt(
                "{}:\n\tlea .Lmsg_chr(%rip), %rdi\n\tmov ${}, %esi\n\tmov %rax, %rdx\n\tcall __ember_panic\n", bad,
                line));
            ins("mov %rax, %rdi");
            callRuntime("__ember_chr");
            break;
        }
        case Builtin::None:
            break;
    }
}

void CodeGen::genIndexBaseAndIndex(const IndexExpr* e) {
    std::string idxOp = simpleOperand(e->index.get());
    genExpr(e->base.get());
    if (idxOp.empty()) {
        push();
        genExpr(e->index.get());
        ins("mov %rax, %rcx");
        pop("%rax");
    } else {
        ins("mov " + idxOp + ", %rcx");
    }
    // Unsigned comparison also rejects negative indices.
    ins("cmp -8(%rax), %rcx");
    ins("jae " + boundsStub(e->loc.line));
}

void CodeGen::genIndex(const IndexExpr* e) {
    genIndexBaseAndIndex(e);
    if (e->base->type->is(TypeKind::Str)) {
        ins("movzbl (%rax,%rcx), %eax");
    } else {
        ins("mov (%rax,%rcx,8), %rax");
    }
}

}  // namespace ember
