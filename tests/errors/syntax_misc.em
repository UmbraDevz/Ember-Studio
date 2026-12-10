fn main() {
    let a = 1 < 2 < 3;          // error@2: comparison operators cannot be chained
}
fn f() -> int {
    return 99999999999999999999;  // error@5: integer literal is too large
}
