// Sieve of Eratosthenes.
fn sieve(limit: int) -> [bool] {
    let composite = [false; limit + 1];
    composite[0] = true;
    composite[1] = true;
    var i = 2;
    while i * i <= limit {
        if !composite[i] {
            var j = i * i;
            while j <= limit {
                composite[j] = true;
                j += i;
            }
        }
        i += 1;
    }
    return composite;
}

fn main() {
    let limit = 1000000;
    let composite = sieve(limit);
    var count = 0;
    var first: [int] = [0; 10];
    for n in 0..=limit {
        if !composite[n] {
            if count < 10 { first[count] = n; }
            count += 1;
        }
    }
    println(first);  // expect: [2, 3, 5, 7, 11, 13, 17, 19, 23, 29]
    println("primes below one million: " + to_string(count));  // expect: primes below one million: 78498
}
