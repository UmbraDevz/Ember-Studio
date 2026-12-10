// Integer arithmetic, both constant-folded and computed at runtime.
fn id(x: int) -> int { return x; }

fn main() {
    println(1 + 2 * 3);          // expect: 7
    println((1 + 2) * 3);        // expect: 9
    println(10 - 3 - 2);         // expect: 5
    println(100 / 7);            // expect: 14
    println(100 % 7);            // expect: 2
    println(-100 / 7);           // expect: -14
    println(-100 % 7);           // expect: -2
    println(7 / -2);             // expect: -3
    println(2 << 10);            // expect: 2048
    println(-16 >> 2);           // expect: -4
    println(0xff & 0x0f);        // expect: 15
    println(0xf0 | 0x0f);        // expect: 255
    println(0xff ^ 0x0f);        // expect: 240
    println(~0);                 // expect: -1
    println(1_000_000 * 1_000);  // expect: 1000000000
    println(0b1010 + 0o17);      // expect: 25
    println(9223372036854775807);        // expect: 9223372036854775807
    println(-9223372036854775808);       // expect: -9223372036854775808
    println(9223372036854775807 + 1);    // expect: -9223372036854775808
    println('a');                // expect: 97
    println('\n');               // expect: 10

    // The same operations on values only known at runtime.
    let a = id(-100);
    let b = id(7);
    println(a / b);              // expect: -14
    println(a % b);              // expect: -2
    println(a / 8);              // expect: -12
    println(a % 8);              // expect: -4
    println(a / 4);              // expect: -25
    println(a % 16);             // expect: -4
    println(id(100) / 8);        // expect: 12
    println(id(100) % 16);       // expect: 4
    println(a * 8);              // expect: -800
    println(a * 10);             // expect: -1000
    println(a * b);              // expect: -700
    println(a - b - b);          // expect: -114
    println(-a);                 // expect: 100
    println(~a);                 // expect: 99
    println(id(1) << id(65));    // expect: 2
    println(a >> id(2));         // expect: -25
    let m = id(-9223372036854775807 - 1);
    println(m / id(-1));         // expect: -9223372036854775808
    println(m % id(-1));         // expect: 0
    println(m - 1);              // expect: 9223372036854775807
    println(id(3) * id(4) + id(5) * id(6));  // expect: 42
    println(id(17) % id(5) * id(3));         // expect: 6
}
