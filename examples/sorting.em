// Quicksort and merge sort on pseudo-random data.
var seed = 12345;

fn next_random() -> int {
    // Linear congruential generator (constants from Numerical Recipes).
    seed = (seed * 1664525 + 1013904223) % 4294967296;
    return seed;
}

fn swap(xs: [int], i: int, j: int) {
    let t = xs[i];
    xs[i] = xs[j];
    xs[j] = t;
}

fn quicksort(xs: [int], lo: int, hi: int) {
    if lo >= hi { return; }
    let pivot = xs[(lo + hi) / 2];
    var i = lo;
    var j = hi;
    while i <= j {
        while xs[i] < pivot { i += 1; }
        while xs[j] > pivot { j -= 1; }
        if i <= j {
            swap(xs, i, j);
            i += 1;
            j -= 1;
        }
    }
    quicksort(xs, lo, j);
    quicksort(xs, i, hi);
}

fn merge_sort(xs: [int]) -> [int] {
    let n = len(xs);
    if n <= 1 { return xs; }
    let mid = n / 2;
    let left = [0; mid];
    let right = [0; n - mid];
    for i in 0..mid { left[i] = xs[i]; }
    for i in mid..n { right[i - mid] = xs[i]; }
    let a = merge_sort(left);
    let b = merge_sort(right);
    let out = [0; n];
    var i = 0;
    var j = 0;
    for k in 0..n {
        if j >= len(b) || (i < len(a) && a[i] <= b[j]) {
            out[k] = a[i];
            i += 1;
        } else {
            out[k] = b[j];
            j += 1;
        }
    }
    return out;
}

fn is_sorted(xs: [int]) -> bool {
    for i in 1..len(xs) {
        if xs[i - 1] > xs[i] { return false; }
    }
    return true;
}

fn main() {
    let n = 200000;
    let data = [0; n];
    for i in 0..n { data[i] = next_random() % 1000000; }
    let copy = [0; n];
    for i in 0..n { copy[i] = data[i]; }

    quicksort(data, 0, n - 1);
    let merged = merge_sort(copy);
    println(is_sorted(data));    // expect: true
    println(is_sorted(merged));  // expect: true
    var same = true;
    for i in 0..n {
        if data[i] != merged[i] { same = false; }
    }
    println(same);               // expect: true
    println([data[0], data[n / 2], data[n - 1]]);  // expect: [7, 500156, 999991]
}
