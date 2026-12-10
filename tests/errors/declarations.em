fn twice() {}
fn twice() {}                   // error@2: function 'twice' is already defined
fn print(x: int) {}             // error@3: it is a built-in function

fn main() -> bool {             // error@5: 'main' must return 'int' or nothing
    let a = 1;
    let a = 2;                  // error@7: 'a' is already declared in this scope
    let e = [];                 // error@8: cannot infer the element type of an empty array literal
    var u;                      // error@9: needs a type annotation or an initializer
    twice();
    return true;
}
