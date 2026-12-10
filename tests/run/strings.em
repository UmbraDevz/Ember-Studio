// String operations.
fn reverse(s: str) -> str {
    var out = "";
    for c in s { out = chr(c) + out; }
    return out;
}

fn repeat(s: str, n: int) -> str {
    var out = "";
    for _ in 0..n { out += s; }
    return out;
}

fn main() {
    let s = "hello";
    println(len(s));                 // expect: 5
    println(s[1]);                   // expect: 101
    println(s + ", " + "world");     // expect: hello, world
    println(s == "hello");           // expect: true
    println(s != "hello");           // expect: false
    println("abc" == "abd");         // expect: false
    println(reverse(s) == "olleh");  // expect: true
    println(reverse("stressed"));    // expect: desserts
    println(repeat("ab", 3));        // expect: ababab
    println(to_string(123) + to_string(true));      // expect: 123true
    println(to_string(-9223372036854775807 - 1));   // expect: -9223372036854775808
    println("quote\"s and \\backslash");            // expect: quote"s and \backslash
    println(len(""));                // expect: 0
    var t = "x";
    t += "y";
    t = t + t;
    println(t);                      // expect: xyxy
    println(chr(72) + chr('i'));     // expect: Hi
    println("caf\xc3\xa9");          // expect: café
    println(len("café"));            // expect: 5
    let words = ["alpha", "beta"];
    println(words[0] + words[1]);    // expect: alphabeta
    var digits = "";
    for d in 0..10 { digits += to_string(d); }
    println(digits);                 // expect: 0123456789
    print_char('o');
    print_char('k');
    println();                       // expect: ok
}
