// Legitimately deep (but bounded) recursion must work.
fn depth(n: int) -> int {
    if n == 0 { return 0; }
    return depth(n - 1) + 1;
}

fn main() {
    println(depth(100000));  // expect: 100000
}
