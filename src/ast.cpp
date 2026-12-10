#include "ast.hpp"

#include <map>

namespace ember {

std::string Type::toString() const {
    switch (kind) {
        case TypeKind::Error: return "<error>";
        case TypeKind::Void: return "void";
        case TypeKind::Int: return "int";
        case TypeKind::Bool: return "bool";
        case TypeKind::Str: return "str";
        case TypeKind::Array: return "[" + elem->toString() + "]";
    }
    return "?";
}

const Type* Type::error() {
    static const Type t{TypeKind::Error};
    return &t;
}
const Type* Type::voidType() {
    static const Type t{TypeKind::Void};
    return &t;
}
const Type* Type::intType() {
    static const Type t{TypeKind::Int};
    return &t;
}
const Type* Type::boolType() {
    static const Type t{TypeKind::Bool};
    return &t;
}
const Type* Type::strType() {
    static const Type t{TypeKind::Str};
    return &t;
}
const Type* Type::arrayOf(const Type* elem) {
    if (elem->isError()) return error();
    static std::map<const Type*, std::unique_ptr<Type>> interned;
    auto& slot = interned[elem];
    if (!slot) slot = std::make_unique<Type>(Type{TypeKind::Array, elem});
    return slot.get();
}

const char* binOpSpelling(BinOp op) {
    switch (op) {
        case BinOp::Add: return "+";
        case BinOp::Sub: return "-";
        case BinOp::Mul: return "*";
        case BinOp::Div: return "/";
        case BinOp::Mod: return "%";
        case BinOp::BitAnd: return "&";
        case BinOp::BitOr: return "|";
        case BinOp::BitXor: return "^";
        case BinOp::Shl: return "<<";
        case BinOp::Shr: return ">>";
        case BinOp::Eq: return "==";
        case BinOp::Ne: return "!=";
        case BinOp::Lt: return "<";
        case BinOp::Le: return "<=";
        case BinOp::Gt: return ">";
        case BinOp::Ge: return ">=";
        case BinOp::And: return "&&";
        case BinOp::Or: return "||";
    }
    return "?";
}

const char* unOpSpelling(UnOp op) {
    switch (op) {
        case UnOp::Neg: return "-";
        case UnOp::Not: return "!";
        case UnOp::BitNot: return "~";
    }
    return "?";
}

bool isComparison(BinOp op) {
    switch (op) {
        case BinOp::Eq:
        case BinOp::Ne:
        case BinOp::Lt:
        case BinOp::Le:
        case BinOp::Gt:
        case BinOp::Ge:
            return true;
        default:
            return false;
    }
}

}  // namespace ember
