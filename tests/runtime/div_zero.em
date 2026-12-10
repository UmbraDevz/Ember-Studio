fn divide(a: int, b: int) -> int { return a / b; }
fn main() {
    println(divide(10, 2));  // expect: 5
    println(divide(1, 0));
}
// runtime-error: div_zero.em:1: runtime error: division by zero
