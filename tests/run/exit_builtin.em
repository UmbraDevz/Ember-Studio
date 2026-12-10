// exit() terminates immediately, flushing output; it also counts as a
// terminating statement for return analysis.
// exit: 3
fn fail(code: int) -> int {
    print("bye");
    exit(code);
}

fn main() {
    println("start");  // expect: start
    fail(3);           // expect: bye
    println("unreachable");
}
