fn forever(n: int) -> int {
    return forever(n + 1) + 1;
}

fn main() {
    println("going deep");  // expect: going deep
    println(forever(0));
}
// runtime-error: runtime error: stack overflow
