// Comparisons, boolean operators and short-circuit evaluation.
fn t(name: str, v: bool) -> bool {
    print(name);
    return v;
}

fn main() {
    println(t("a", false) && t("b", true));   // expect: afalse
    println(t("c", true) || t("d", true));    // expect: ctrue
    println(t("e", true) && t("f", false));   // expect: effalse
    println(t("g", false) || t("h", false));  // expect: ghfalse
    println(!t("i", false));                  // expect: itrue

    let x = 5;
    let y = 10;
    println(x < y);    // expect: true
    println(x > y);    // expect: false
    println(x <= 5);   // expect: true
    println(x >= 6);   // expect: false
    println(x == 5 && y != 5);  // expect: true
    println(true == false);     // expect: false
    let p = x < y;
    let q = !p;
    println(p == q);   // expect: false
    println(p != q);   // expect: true

    if x < y && (y < 20 || t("never", true)) {
        println("branch taken");  // expect: branch taken
    }
    if !(x == 5) {
        println("wrong");
    } else if y == 10 {
        println("else-if taken");  // expect: else-if taken
    } else {
        println("wrong");
    }
}
