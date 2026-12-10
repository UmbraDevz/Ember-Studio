// Functions: recursion, mutual recursion, call-before-definition, many arguments.
fn is_even(n: int) -> bool {
    if n == 0 { return true; }
    return is_odd(n - 1);
}

fn is_odd(n: int) -> bool {
    if n == 0 { return false; }
    return is_even(n - 1);
}

fn ackermann(m: int, n: int) -> int {
    if m == 0 { return n + 1; }
    if n == 0 { return ackermann(m - 1, 1); }
    return ackermann(m - 1, ackermann(m, n - 1));
}

fn weighted(a: int, b: int, c: int, d: int, e: int, f: int, g: int, h: int, i: int, j: int) -> int {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j;
}

fn id(x: int) -> int { return x; }

// Printing (a libc call) inside an argument list checks stack alignment
// while other arguments are pending on the stack.
fn noisy(x: int) -> int {
    print("<");
    print(x);
    print(">");
    return x;
}

fn seven(a: int, b: int, c: int, d: int, e: int, f: int, g: int) -> int {
    return a * 1000000 + b * 100000 + c * 10000 + d * 1000 + e * 100 + f * 10 + g;
}

fn greet(name: str) {
    if name == "" {
        println("hello, stranger");
        return;
    }
    println("hello, " + name);
}

fn classify(n: int) -> str {
    if n < 0 {
        return "negative";
    } else if n == 0 {
        return "zero";
    }
    return "positive";
}

fn main() {
    println(is_even(10));    // expect: true
    println(is_odd(7));      // expect: true
    println(ackermann(2, 3));  // expect: 9
    println(weighted(1, 2, 3, 4, 5, 6, 7, 8, 9, 10));  // expect: 385
    println(weighted(id(1), id(2), id(3), id(4), id(5), id(6), id(7), id(8), id(9), id(10)));  // expect: 385
    println(seven(1, 2, 3, 4, 5, 6, noisy(7)));  // expect: <7>1234567
    println(seven(noisy(1), 2, 3, 4, 5, 6, 7));  // expect: <1>1234567
    println(weighted(noisy(1), 0, 0, 0, 0, 0, 0, 0, 0, noisy(2)));  // expect: <1><2>21
    greet("");     // expect: hello, stranger
    greet("ada");  // expect: hello, ada
    println(classify(-3) + " " + classify(0) + " " + classify(8));  // expect: negative zero positive
    var depth = 0;
    for k in 0..3 { depth += ackermann(1, k); }
    println(depth);  // expect: 9
}
