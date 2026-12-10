fn compute(value: int) -> int { return value * 2; }

fn main() {
    let counter = 1;
    println(countr);            // error@5: cannot find variable 'countr' in this scope; did you mean 'counter'?
    println(compte(3));         // error@6: cannot find function 'compte'; did you mean 'compute'?
    let f = compute;            // error@7: 'compute' is a function
    counter(1);                 // error@8: 'counter' is a variable, not a function
    { let inner = 1; }
    println(inner);             // error@10: cannot find variable 'inner'
}
