// Arrays: literals, repetition, indexing, reference semantics, nesting.
fn sum(xs: [int]) -> int {
    var total = 0;
    for x in xs { total += x; }
    return total;
}

fn fill(xs: [int], v: int) {
    for i in 0..len(xs) { xs[i] = v; }
}

fn make_matrix(rows: int, cols: int) -> [[int]] {
    let m = [[0; cols]; rows];
    for r in 0..rows {
        for c in 0..cols { m[r][c] = r * cols + c; }
    }
    return m;
}

fn main() {
    var a = [1, 2, 3];
    a[0] = 10;
    a[1] += 5;
    a[2] *= a[1];
    println(a);        // expect: [10, 7, 21]
    println(len(a));   // expect: 3

    let b = a;         // arrays are references
    b[0] = 99;
    println(a[0]);     // expect: 99

    let empty: [int] = [];
    println(len(empty));  // expect: 0
    println(empty);       // expect: []
    var zeros: [int];
    println(len(zeros));  // expect: 0
    zeros = [0; 4];
    println(zeros);       // expect: [0, 0, 0, 0]

    println(["x", "y"]);       // expect: [x, y]
    println([true, false]);    // expect: [true, false]

    let grid = [[0; 3]; 2];    // each row is a distinct array
    grid[1][2] = 7;
    println(grid);             // expect: [[0, 0, 0], [0, 0, 7]]
    let row = [1, 1];
    let shared = [row; 2];     // the same array referenced twice
    shared[0][0] = 5;
    println(shared);           // expect: [[5, 1], [5, 1]]

    let big = [0; 100000];
    fill(big, 3);
    println(sum(big));         // expect: 300000

    let m = make_matrix(3, 4);
    println(m[2]);             // expect: [8, 9, 10, 11]
    println(m[1][3] + m[2][0]);  // expect: 15

    var i = 1;
    var data = [5, 6, 7, 8];
    data[i + 1] = data[i] * 10;
    data[i] -= 1;
    data[0] <<= 2;
    println(data);             // expect: [20, 5, 60, 8]

    let nested = [[[1, 2], [3]], [[4]]];
    println(nested);           // expect: [[[1, 2], [3]], [[4]]]
    println(len(nested[0][0]));  // expect: 2
    var count = 0;
    for layer in nested { for r in layer { count += len(r); } }
    println(count);            // expect: 4
}
