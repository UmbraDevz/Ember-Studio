fn main() {
    break;                      // error@2: 'break' outside of a loop
    for x in 5 { }              // error@3: cannot iterate over a value of type 'int'
    while true { continue; }
}
fn helper() {
    continue;                   // error@7: 'continue' outside of a loop
}
