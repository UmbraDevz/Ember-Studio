fn sign(n: int) -> int {
    if n > 0 {
        return 1;
    } else if n < 0 {
        return -1;
    }
}                               // error@7: function 'sign' must return a value of type 'int' on every path

fn nothing() {
    return 5;                   // error@10: function 'nothing' does not return a value
}

fn needs() -> str {
    return;                     // error@14: must return a value of type 'str'
}

fn ok_loop() -> int {
    while true { }
}

fn main() {
    let v = nothing();          // error@22: does not produce a value
    sign(1);
    needs();
    ok_loop();
}
