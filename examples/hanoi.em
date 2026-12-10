// Towers of Hanoi.
var moves = 0;

fn hanoi(n: int, from: str, to: str, via: str, show: bool) {
    if n == 0 { return; }
    hanoi(n - 1, from, via, to, show);
    moves += 1;
    if show { println("move disk " + to_string(n) + " from " + from + " to " + to); }
    hanoi(n - 1, via, to, from, show);
}

fn main() {
    hanoi(3, "A", "C", "B", true);
    // expect: move disk 1 from A to C
    // expect: move disk 2 from A to B
    // expect: move disk 1 from C to B
    // expect: move disk 3 from A to C
    // expect: move disk 1 from B to A
    // expect: move disk 2 from B to C
    // expect: move disk 1 from A to C
    moves = 0;
    hanoi(20, "A", "C", "B", false);
    println(moves);  // expect: 1048575
}
