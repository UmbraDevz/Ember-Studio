// Counts the solutions of the N-queens puzzle with bitmask backtracking.
fn solve(n: int, row: int, cols: int, diag1: int, diag2: int) -> int {
    if row == n { return 1; }
    var count = 0;
    var free = ~(cols | diag1 | diag2) & ((1 << n) - 1);
    while free != 0 {
        let bit = free & -free;
        free ^= bit;
        count += solve(n, row + 1, cols | bit, (diag1 | bit) << 1, (diag2 | bit) >> 1);
    }
    return count;
}

fn main() {
    for n in 1..=10 {
        print(solve(n, 0, 0, 0, 0));
        print(" ");
    }
    println();  // expect: 1 0 0 2 10 4 40 92 352 724 
}
