// A recursive-descent parser and evaluator for integer arithmetic.
//
//   expr    := term (('+' | '-') term)*
//   term    := unary (('*' | '/' | '%') unary)*
//   unary   := '-' unary | primary
//   primary := number | '(' expr ')'
var src = "";
var pos = 0;
var failed = false;

fn peek() -> int {
    while pos < len(src) && src[pos] == ' ' { pos += 1; }
    if pos < len(src) { return src[pos]; }
    return 0;
}

fn fail(msg: str) -> int {
    if !failed { println("  error at column " + to_string(pos + 1) + ": " + msg); }
    failed = true;
    return 0;
}

fn primary() -> int {
    let c = peek();
    if c == '(' {
        pos += 1;
        let v = expr();
        if peek() != ')' { return fail("expected ')'"); }
        pos += 1;
        return v;
    }
    if c < '0' || c > '9' { return fail("expected a number"); }
    var value = 0;
    while pos < len(src) && src[pos] >= '0' && src[pos] <= '9' {
        value = value * 10 + (src[pos] - '0');
        pos += 1;
    }
    return value;
}

fn unary() -> int {
    if peek() == '-' {
        pos += 1;
        return -unary();
    }
    return primary();
}

fn term() -> int {
    var v = unary();
    while true {
        let op = peek();
        if op != '*' && op != '/' && op != '%' { return v; }
        pos += 1;
        let rhs = unary();
        if op == '*' {
            v *= rhs;
        } else if rhs == 0 {
            return fail("division by zero");
        } else if op == '/' {
            v /= rhs;
        } else {
            v %= rhs;
        }
    }
}

fn expr() -> int {
    var v = term();
    while true {
        let op = peek();
        if op == '+' {
            pos += 1;
            v += term();
        } else if op == '-' {
            pos += 1;
            v -= term();
        } else {
            return v;
        }
    }
}

fn evaluate(text: str) {
    src = text;
    pos = 0;
    failed = false;
    let v = expr();
    if !failed && peek() != 0 { fail("unexpected character '" + chr(peek()) + "'"); }
    if !failed { println(text + " = " + to_string(v)); }
}

fn main() {
    evaluate("1 + 2 * 3");                  // expect: 1 + 2 * 3 = 7
    evaluate("(1 + 2) * 3");                // expect: (1 + 2) * 3 = 9
    evaluate("2 * (3 + 4) * 5 - 10 / 3");   // expect: 2 * (3 + 4) * 5 - 10 / 3 = 67
    evaluate("-(4 - 10) % 4");              // expect: -(4 - 10) % 4 = 2
    evaluate("100 / 7 / 2");                // expect: 100 / 7 / 2 = 7
    evaluate("((((42))))");                 // expect: ((((42)))) = 42
    evaluate("1 + * 2");                    // expect:   error at column 5: expected a number
    evaluate("8 / (2 - 2)");                // expect:   error at column 12: division by zero
    evaluate("(1 + 2");                     // expect:   error at column 7: expected ')'
    evaluate("3 $ 4");                      // expect:   error at column 3: unexpected character '$'
}
