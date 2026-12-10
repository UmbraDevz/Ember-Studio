fn bump(n: int) {
    n += 1;                     // error@2: cannot assign to parameter 'n'
}

fn main() {
    let fixed = 1;
    fixed = 2;                  // error@7: cannot assign twice to immutable variable 'fixed'
    let s = "abc";
    s[0] = 65;                  // error@9: strings are immutable
    for i in 0..3 { i = 5; }    // error@10: cannot assign twice to immutable variable 'i'
    let xs = [1, 2];
    xs[0] = 5;                  // fine: the array contents are mutable
    bump(xs[0]);
}
