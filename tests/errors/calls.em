fn add(a: int, b: int) -> int { return a + b; }

fn main() {
    add(1);                     // error@4: function 'add' takes 2 arguments but 1 was supplied
    add(1, "2");                // error@5: expected 'int', found 'str' in argument 2 ('b') of 'add'
    print();                    // error@6: built-in 'print' takes 1 argument but 0 were supplied
    len(5);                     // error@7: len() expects an array or a string
    to_string([1]);             // error@8: to_string() expects
}
