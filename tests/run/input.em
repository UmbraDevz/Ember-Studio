// Reading integers from standard input.
// stdin: 3
// stdin: 10 20 -5
fn main() {
    let n = read_int();
    var sum = 0;
    for _ in 0..n { sum += read_int(); }
    println(sum);  // expect: 25
}
