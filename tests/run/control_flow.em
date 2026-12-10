// Loops, break, continue and nested control flow.
fn main() {
    var i = 0;
    var total = 0;
    while i < 10 {
        i += 1;
        if i % 2 == 0 { continue; }
        total += i;
    }
    println(total);  // expect: 25

    var n = 0;
    while true {
        n += 1;
        if n == 7 { break; }
    }
    println(n);  // expect: 7

    var s = 0;
    for k in 1..=10 { s += k; }
    println(s);  // expect: 55

    for k in 0..3 { print(k); }
    println();  // expect: 012

    for k in 5..2 { println("never"); }

    // Nested loops with break/continue affecting only the inner loop.
    var pairs = 0;
    for a in 0..5 {
        for b in 0..5 {
            if b > a { break; }
            if b == 1 { continue; }
            pairs += 1;
        }
    }
    println(pairs);  // expect: 11

    // The range end is evaluated once.
    var limit = 3;
    var iters = 0;
    for _ in 0..limit {
        limit += 1;
        iters += 1;
    }
    println(iters);  // expect: 3

    // Loop over the characters of a string.
    for c in "hey" { print(c); print(" "); }
    println();  // expect: 104 101 121 
    {
        let shadow = 1;
        {
            let shadow = 2;
            println(shadow);  // expect: 2
        }
        println(shadow);  // expect: 1
    }
}
