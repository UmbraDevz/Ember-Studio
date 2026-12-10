fn main() {
    let a = [1, 2, 3];
    var i = 0;
    while true {
        print(a[i]);  // expect: 123
        i += 1;
    }
}
// runtime-error: bounds.em:5: runtime error: index 3 out of bounds for length 3
