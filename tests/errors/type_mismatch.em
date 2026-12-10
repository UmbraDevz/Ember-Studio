fn main() {
    let x: int = true;          // error@2: expected 'int', found 'bool'
    let s: str = 5;             // error@3: expected 'str', found 'int'
    var b = 1 + "two";          // error@4: cannot apply operator '+' to 'int' and 'str'
    if 1 { }                    // error@5: expected 'bool', found 'int' in 'if' condition
    let xs = [1, true];         // error@6: expected 'int', found 'bool' in array element 2
    let a = [1, 2] == [1, 2];   // error@7: arrays cannot be compared
    let n = -true;              // error@8: cannot apply unary operator '-'
}
