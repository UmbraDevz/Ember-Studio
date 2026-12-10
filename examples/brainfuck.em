// An interpreter for the Brainfuck esoteric language, running "Hello World!".
fn run(program: str) {
    let n = len(program);
    // Pre-compute matching brackets.
    let jump = [0; n];
    let stack = [0; n];
    var sp = 0;
    for i in 0..n {
        if program[i] == '[' {
            stack[sp] = i;
            sp += 1;
        } else if program[i] == ']' {
            sp -= 1;
            jump[i] = stack[sp];
            jump[stack[sp]] = i;
        }
    }

    let tape = [0; 30000];
    var ptr = 0;
    var pc = 0;
    while pc < n {
        let c = program[pc];
        if c == '>' { ptr += 1; }
        else if c == '<' { ptr -= 1; }
        else if c == '+' { tape[ptr] = (tape[ptr] + 1) & 255; }
        else if c == '-' { tape[ptr] = (tape[ptr] + 255) & 255; }
        else if c == '.' { print_char(tape[ptr]); }
        else if c == '[' && tape[ptr] == 0 { pc = jump[pc]; }
        else if c == ']' && tape[ptr] != 0 { pc = jump[pc]; }
        pc += 1;
    }
}

fn main() {
    run("++++++++[>++++[>++>+++>+++>+<<<<-]>+>+>->>+[<]<-]>>.>---.+++++++..+++.>>.<-.<.+++.------.--------.>>+.>++.");
    // expect: Hello World!
}
