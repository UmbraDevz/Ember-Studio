// Finds the start below 100000 with the longest Collatz sequence, using a cache.
fn main() {
    let limit = 100000;
    let cache = [0; limit];
    cache[1] = 1;
    var best = 1;
    var best_len = 1;
    for start in 2..limit {
        var n = start;
        var steps = 0;
        while n >= limit || cache[n] == 0 {
            if n % 2 == 0 { n /= 2; } else { n = 3 * n + 1; }
            steps += 1;
        }
        let length = steps + cache[n];
        cache[start] = length;
        if length > best_len {
            best = start;
            best_len = length;
        }
    }
    println(to_string(best) + " has a chain of " + to_string(best_len) + " numbers");  // expect: 77031 has a chain of 351 numbers
}
