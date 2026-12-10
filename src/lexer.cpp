#include "lexer.hpp"

#include <cctype>
#include <unordered_map>

namespace ember {

const char* tokName(Tok kind) {
    switch (kind) {
        case Tok::Eof: return "end of file";
        case Tok::Error: return "invalid token";
        case Tok::Int: return "integer literal";
        case Tok::Str: return "string literal";
        case Tok::Ident: return "identifier";
        case Tok::KwFn: return "'fn'";
        case Tok::KwLet: return "'let'";
        case Tok::KwVar: return "'var'";
        case Tok::KwIf: return "'if'";
        case Tok::KwElse: return "'else'";
        case Tok::KwWhile: return "'while'";
        case Tok::KwFor: return "'for'";
        case Tok::KwIn: return "'in'";
        case Tok::KwReturn: return "'return'";
        case Tok::KwBreak: return "'break'";
        case Tok::KwContinue: return "'continue'";
        case Tok::KwTrue: return "'true'";
        case Tok::KwFalse: return "'false'";
        case Tok::KwInt: return "'int'";
        case Tok::KwBool: return "'bool'";
        case Tok::KwStr: return "'str'";
        case Tok::LParen: return "'('";
        case Tok::RParen: return "')'";
        case Tok::LBrace: return "'{'";
        case Tok::RBrace: return "'}'";
        case Tok::LBracket: return "'['";
        case Tok::RBracket: return "']'";
        case Tok::Comma: return "','";
        case Tok::Semi: return "';'";
        case Tok::Colon: return "':'";
        case Tok::Arrow: return "'->'";
        case Tok::DotDot: return "'..'";
        case Tok::DotDotEq: return "'..='";
        case Tok::Plus: return "'+'";
        case Tok::Minus: return "'-'";
        case Tok::Star: return "'*'";
        case Tok::Slash: return "'/'";
        case Tok::Percent: return "'%'";
        case Tok::Amp: return "'&'";
        case Tok::Pipe: return "'|'";
        case Tok::Caret: return "'^'";
        case Tok::Tilde: return "'~'";
        case Tok::Shl: return "'<<'";
        case Tok::Shr: return "'>>'";
        case Tok::Bang: return "'!'";
        case Tok::Eq: return "'='";
        case Tok::EqEq: return "'=='";
        case Tok::NotEq: return "'!='";
        case Tok::Lt: return "'<'";
        case Tok::Le: return "'<='";
        case Tok::Gt: return "'>'";
        case Tok::Ge: return "'>='";
        case Tok::AndAnd: return "'&&'";
        case Tok::OrOr: return "'||'";
        case Tok::PlusEq: return "'+='";
        case Tok::MinusEq: return "'-='";
        case Tok::StarEq: return "'*='";
        case Tok::SlashEq: return "'/='";
        case Tok::PercentEq: return "'%='";
        case Tok::AmpEq: return "'&='";
        case Tok::PipeEq: return "'|='";
        case Tok::CaretEq: return "'^='";
        case Tok::ShlEq: return "'<<='";
        case Tok::ShrEq: return "'>>='";
    }
    return "token";
}

static const std::unordered_map<std::string, Tok>& keywords() {
    static const std::unordered_map<std::string, Tok> map = {
        {"fn", Tok::KwFn},         {"let", Tok::KwLet},       {"var", Tok::KwVar},
        {"if", Tok::KwIf},         {"else", Tok::KwElse},     {"while", Tok::KwWhile},
        {"for", Tok::KwFor},       {"in", Tok::KwIn},         {"return", Tok::KwReturn},
        {"break", Tok::KwBreak},   {"continue", Tok::KwContinue},
        {"true", Tok::KwTrue},     {"false", Tok::KwFalse},   {"int", Tok::KwInt},
        {"bool", Tok::KwBool},     {"str", Tok::KwStr},
    };
    return map;
}

Lexer::Lexer(const SourceFile& src, Diagnostics& diag) : src_(src.text()), diag_(diag) {}

char Lexer::advance() {
    char c = src_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else {
        ++col_;
    }
    return c;
}

bool Lexer::match(char c) {
    if (peek() != c) return false;
    advance();
    return true;
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    for (;;) {
        Token t = next();
        bool eof = t.kind == Tok::Eof;
        tokens.push_back(std::move(t));
        if (eof) break;
    }
    return tokens;
}

void Lexer::skipTrivia() {
    for (;;) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!atEnd() && peek() != '\n') advance();
        } else if (c == '/' && peek(1) == '*') {
            SourceLoc start = here();
            advance();
            advance();
            int depth = 1;  // block comments nest
            while (depth > 0) {
                if (atEnd()) {
                    diag_.error(start, "unterminated block comment");
                    return;
                }
                if (peek() == '/' && peek(1) == '*') {
                    advance();
                    advance();
                    ++depth;
                } else if (peek() == '*' && peek(1) == '/') {
                    advance();
                    advance();
                    --depth;
                } else {
                    advance();
                }
            }
        } else {
            return;
        }
    }
}

static bool isIdentStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
static bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

Token Lexer::next() {
    skipTrivia();
    SourceLoc loc = here();
    size_t start = pos_;
    auto make = [&](Tok kind) {
        Token t;
        t.kind = kind;
        t.loc = loc;
        t.length = static_cast<int>(pos_ - start);
        return t;
    };
    if (atEnd()) return make(Tok::Eof);

    char c = peek();
    if (isIdentStart(c)) {
        while (isIdentChar(peek())) advance();
        std::string word = src_.substr(start, pos_ - start);
        auto it = keywords().find(word);
        Token t = make(it != keywords().end() ? it->second : Tok::Ident);
        t.text = std::move(word);
        return t;
    }
    if (std::isdigit(static_cast<unsigned char>(c))) return lexNumber(loc, start);
    if (c == '"') return lexString(loc, start);
    if (c == '\'') return lexChar(loc, start);

    advance();
    switch (c) {
        case '(': return make(Tok::LParen);
        case ')': return make(Tok::RParen);
        case '{': return make(Tok::LBrace);
        case '}': return make(Tok::RBrace);
        case '[': return make(Tok::LBracket);
        case ']': return make(Tok::RBracket);
        case ',': return make(Tok::Comma);
        case ';': return make(Tok::Semi);
        case ':': return make(Tok::Colon);
        case '~': return make(Tok::Tilde);
        case '.':
            if (match('.')) return make(match('=') ? Tok::DotDotEq : Tok::DotDot);
            break;
        case '+': return make(match('=') ? Tok::PlusEq : Tok::Plus);
        case '-':
            if (match('>')) return make(Tok::Arrow);
            return make(match('=') ? Tok::MinusEq : Tok::Minus);
        case '*': return make(match('=') ? Tok::StarEq : Tok::Star);
        case '/': return make(match('=') ? Tok::SlashEq : Tok::Slash);
        case '%': return make(match('=') ? Tok::PercentEq : Tok::Percent);
        case '^': return make(match('=') ? Tok::CaretEq : Tok::Caret);
        case '=': return make(match('=') ? Tok::EqEq : Tok::Eq);
        case '!': return make(match('=') ? Tok::NotEq : Tok::Bang);
        case '&':
            if (match('&')) return make(Tok::AndAnd);
            return make(match('=') ? Tok::AmpEq : Tok::Amp);
        case '|':
            if (match('|')) return make(Tok::OrOr);
            return make(match('=') ? Tok::PipeEq : Tok::Pipe);
        case '<':
            if (match('<')) return make(match('=') ? Tok::ShlEq : Tok::Shl);
            return make(match('=') ? Tok::Le : Tok::Lt);
        case '>':
            if (match('>')) return make(match('=') ? Tok::ShrEq : Tok::Shr);
            return make(match('=') ? Tok::Ge : Tok::Gt);
        default: break;
    }
    if (static_cast<unsigned char>(c) >= 0x20 && static_cast<unsigned char>(c) < 0x7f) {
        diag_.error(loc, std::string("unexpected character '") + c + "'");
    } else {
        char buf[32];
        snprintf(buf, sizeof buf, "unexpected byte 0x%02x", static_cast<unsigned char>(c));
        diag_.error(loc, buf);
    }
    return make(Tok::Error);
}

static int digitValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return -1;
}

Token Lexer::lexNumber(SourceLoc loc, size_t start) {
    int base = 10;
    if (peek() == '0' && (peek(1) == 'x' || peek(1) == 'X')) base = 16;
    else if (peek() == '0' && (peek(1) == 'b' || peek(1) == 'B')) base = 2;
    else if (peek() == '0' && (peek(1) == 'o' || peek(1) == 'O')) base = 8;
    if (base != 10) {
        advance();
        advance();
    }

    uint64_t value = 0;
    bool overflow = false;
    int digits = 0;
    for (;;) {
        char c = peek();
        if (c == '_') {
            advance();
            continue;
        }
        int d = digitValue(c);
        if (d < 0 || d >= base) break;
        if (value > (UINT64_MAX - static_cast<uint64_t>(d)) / static_cast<uint64_t>(base)) {
            overflow = true;
        } else {
            value = value * base + d;
        }
        ++digits;
        advance();
    }

    Token t;
    t.kind = Tok::Int;
    t.loc = loc;
    if (isIdentChar(peek())) {
        SourceLoc bad = here();
        while (isIdentChar(peek())) advance();
        diag_.error(bad, "invalid digit or suffix in integer literal");
        t.kind = Tok::Error;
    } else if (digits == 0) {
        diag_.error(loc, "expected digits after base prefix");
        t.kind = Tok::Error;
    } else if (overflow || value > (uint64_t{1} << 63)) {
        diag_.error(loc, "integer literal is too large (maximum is 9223372036854775807)");
        t.kind = Tok::Error;
    }
    t.intValue = value;
    t.length = static_cast<int>(pos_ - start);
    return t;
}

int Lexer::lexEscape() {
    SourceLoc loc = here();
    if (atEnd()) return -1;
    char c = advance();
    switch (c) {
        case 'n': return '\n';
        case 't': return '\t';
        case 'r': return '\r';
        case '0': return 0;
        case '\\': return '\\';
        case '"': return '"';
        case '\'': return '\'';
        case 'x': {
            int hi = digitValue(peek());
            int lo = digitValue(peek(1));
            if (hi < 0 || hi > 15 || lo < 0 || lo > 15) {
                diag_.error(loc, "'\\x' escape needs exactly two hex digits");
                return -1;
            }
            advance();
            advance();
            return hi * 16 + lo;
        }
        default:
            diag_.error(SourceLoc{loc.line, loc.col - 1},
                        std::string("unknown escape sequence '\\") + c + "'");
            return -1;
    }
}

Token Lexer::lexString(SourceLoc loc, size_t start) {
    advance();  // opening quote
    std::string out;
    for (;;) {
        if (atEnd() || peek() == '\n') {
            diag_.error(loc, "unterminated string literal");
            break;
        }
        char c = advance();
        if (c == '"') break;
        if (c == '\\') {
            int v = lexEscape();
            if (v >= 0) out.push_back(static_cast<char>(v));
        } else {
            out.push_back(c);
        }
    }
    Token t;
    t.kind = Tok::Str;
    t.text = std::move(out);
    t.loc = loc;
    t.length = static_cast<int>(pos_ - start);
    return t;
}

Token Lexer::lexChar(SourceLoc loc, size_t start) {
    advance();  // opening quote
    Token t;
    t.kind = Tok::Int;
    t.loc = loc;
    int value = -1;
    if (peek() == '\'' || peek() == '\n' || atEnd()) {
        diag_.error(loc, "empty character literal");
        t.kind = Tok::Error;
    } else {
        char c = advance();
        value = c == '\\' ? lexEscape() : static_cast<unsigned char>(c);
        if (value < 0) t.kind = Tok::Error;
    }
    if (!match('\'')) {
        if (t.kind != Tok::Error) {
            diag_.error(loc, "character literal must contain exactly one character");
        }
        while (!atEnd() && peek() != '\'' && peek() != '\n') advance();
        match('\'');
        t.kind = Tok::Error;
    }
    t.intValue = value < 0 ? 0 : static_cast<uint64_t>(value);
    t.length = static_cast<int>(pos_ - start);
    return t;
}

}  // namespace ember
