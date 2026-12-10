fn main() {
    let s = "unterminated;      // error@2: unterminated string literal
    let c = '';                 // error@3: empty character literal
    let e = "bad \q escape";    // error@4: unknown escape sequence '\q'
    let h = 0x;                 // error@5: expected digits after base prefix
    let d = 12abc;              // error@6: invalid digit or suffix in integer literal
    let at = 1 @ 2;             // error@7: unexpected character '@'
}
