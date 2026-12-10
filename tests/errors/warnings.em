// Warnings do not stop compilation.
fn unused_helper() {}           // warning@2: function 'unused_helper' is never called

fn main() {
    let unused = 5;             // warning@5: unused variable 'unused'
    let _quiet = 6;
    let x = 1;
    x == 2;                     // warning@8: result of '==' comparison is unused
    println(x);                 // expect: 1
    return;
    println("never");           // warning@11: unreachable code
}
