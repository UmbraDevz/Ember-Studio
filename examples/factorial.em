// Exact factorials with arbitrary-precision arithmetic on digit arrays.
fn big_factorial(n: int) -> str {
    let digits = [0; 200];    // little-endian base-10 digits
    digits[0] = 1;
    var size = 1;
    for k in 2..=n {
        var carry = 0;
        for i in 0..size {
            let v = digits[i] * k + carry;
            digits[i] = v % 10;
            carry = v / 10;
        }
        while carry > 0 {
            digits[size] = carry % 10;
            carry /= 10;
            size += 1;
        }
    }
    var out = "";
    var i = size - 1;
    while i >= 0 {
        out += chr('0' + digits[i]);
        i -= 1;
    }
    return out;
}

fn main() {
    println(big_factorial(20));  // expect: 2432902008176640000
    println(big_factorial(100));  // expect: 93326215443944152681699238856266700490715968264381621468592963895217599993229915608941463976156518286253697920827223758251185210916864000000000000000000000000
}
