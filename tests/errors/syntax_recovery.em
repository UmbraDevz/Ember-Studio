// Several independent syntax errors are all reported.
fn main() {
    let = 5;                    // error@3: expected variable name, found '='
    println((1 + 2);            // error@4: expected ')'
    let ok = 3;
    if ok > 1 { println(ok) }   // error@6: expected ';' after expression
    else println(ok);           // error@7: expected '{'
}

fn other( {                     // error@10: expected parameter name
}
