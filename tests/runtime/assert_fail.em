fn main() {
    println("checking");  // expect: checking
    let total = 2 + 2;
    assert(total == 5, "math is broken: " + to_string(total));
}
// runtime-error: assert_fail.em:4: assertion failed: math is broken: 4
