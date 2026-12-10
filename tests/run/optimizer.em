// Constructs that the optimizer folds or removes; results must not change.
fn side(x: int) -> int {
    print("[side]");
    return x;
}

fn main() {
    let k = 3 * 4 + 2;
    println(k);                       // expect: 14
    println(side(5) * 0);             // expect: [side]0
    println(side(5) + 0);             // expect: [side]5
    println(false && side(1) == 1);   // expect: false
    println(true || side(1) == 1);    // expect: true
    println(side(1) == 1 && true);    // expect: [side]true
    println("ab" + "cd");             // expect: abcd
    println("ab" == "ab");            // expect: true
    println(len("four"));             // expect: 4
    println(to_string(99) + chr(33)); // expect: 99!
    println(!!true);                  // expect: true
    if false { println("dead"); } else { println("live"); }  // expect: live
    while false { println("dead"); }
    var x = side(2);
    x = x * 1;
    x = x / 1;
    x = 0 + x;
    println(x);                       // expect: [side]2
    println("xyz"[1]);                // expect: 121
}
