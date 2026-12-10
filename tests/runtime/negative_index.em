fn main() {
    let a = [1, 2, 3];
    let i = -1;
    a[i] = 0;
}
// runtime-error: negative_index.em:4: runtime error: index -1 out of bounds for length 3
