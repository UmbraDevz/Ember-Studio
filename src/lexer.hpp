// Tokenizer for Ember source text.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "source.hpp"

namespace ember {

enum class Tok {
    Eof,
    Error,
    Int,
    Str,
    Ident,
    // keywords
    KwFn, KwLet, KwVar, KwIf, KwElse, KwWhile, KwFor, KwIn, KwReturn, KwBreak, KwContinue,
    KwTrue, KwFalse, KwInt, KwBool, KwStr,
    // punctuation
    LParen, RParen, LBrace, RBrace, LBracket, RBracket,
    Comma, Semi, Colon, Arrow, DotDot, DotDotEq,
    // operators
    Plus, Minus, Star, Slash, Percent, Amp, Pipe, Caret, Tilde, Shl, Shr, Bang,
    Eq, EqEq, NotEq, Lt, Le, Gt, Ge, AndAnd, OrOr,
    PlusEq, MinusEq, StarEq, SlashEq, PercentEq, AmpEq, PipeEq, CaretEq, ShlEq, ShrEq,
};

// Human-readable spelling of a token kind, e.g. "';'" or "identifier".
const char* tokName(Tok kind);

struct Token {
    Tok kind = Tok::Eof;
    std::string text;       // identifier name or decoded string literal
    uint64_t intValue = 0;  // integer / character literal value (may be 2^63, see parser)
    SourceLoc loc;
    int length = 0;         // length in bytes of the token in the source
};

class Lexer {
public:
    Lexer(const SourceFile& src, Diagnostics& diag);
    std::vector<Token> tokenize();

private:
    Token next();
    void skipTrivia();
    Token lexNumber(SourceLoc loc, size_t start);
    Token lexString(SourceLoc loc, size_t start);
    Token lexChar(SourceLoc loc, size_t start);
    int lexEscape();  // returns byte value, or -1 after reporting an error

    bool atEnd() const { return pos_ >= src_.size(); }
    char peek(size_t k = 0) const { return pos_ + k < src_.size() ? src_[pos_ + k] : '\0'; }
    char advance();
    bool match(char c);
    SourceLoc here() const { return {line_, col_}; }

    const std::string& src_;
    Diagnostics& diag_;
    size_t pos_ = 0;
    int line_ = 1;
    int col_ = 1;
};

}  // namespace ember
