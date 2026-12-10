// Global variables and initialization order.
let LIMIT = 10;
var total = 0;
var names: [str] = ["a"];
let derived = LIMIT * 2 + helper();
var message: str;
let table = [LIMIT, derived];

fn helper() -> int { return 1; }

fn bump() { total += 1; }

fn main() -> int {
    for _ in 0..LIMIT { bump(); }
    println(total);     // expect: 10
    println(derived);   // expect: 21
    names[0] = "z";
    println(names);     // expect: [z]
    println(len(message));  // expect: 0
    message = "set";
    println(message);   // expect: set
    println(table);     // expect: [10, 21]
    return 0;
}
