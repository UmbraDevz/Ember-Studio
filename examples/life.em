// Conway's Game of Life on a small torus: a glider travelling diagonally.
fn show(board: [[bool]]) {
    for row in board {
        var line = "";
        for cell in row {
            if cell { line += "#"; } else { line += "."; }
        }
        println(line);
    }
}

fn step(board: [[bool]]) -> [[bool]] {
    let h = len(board);
    let w = len(board[0]);
    let next = [[false; w]; h];
    for r in 0..h {
        for c in 0..w {
            var neighbours = 0;
            for dr in -1..=1 {
                for dc in -1..=1 {
                    if (dr != 0 || dc != 0) && board[(r + dr + h) % h][(c + dc + w) % w] {
                        neighbours += 1;
                    }
                }
            }
            next[r][c] = neighbours == 3 || (neighbours == 2 && board[r][c]);
        }
    }
    return next;
}

fn main() {
    var board = [[false; 6]; 6];
    board[0][1] = true;
    board[1][2] = true;
    board[2][0] = true;
    board[2][1] = true;
    board[2][2] = true;
    for _ in 0..4 { board = step(board); }
    show(board);
    // expect: ......
    // expect: ..#...
    // expect: ...#..
    // expect: .###..
    // expect: ......
    // expect: ......
    for _ in 0..20 { board = step(board); }
    var alive = 0;
    for row in board { for cell in row { if cell { alive += 1; } } }
    println(alive);  // expect: 5
}
