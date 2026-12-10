// ASCII-art Mandelbrot set using 16.16 fixed-point arithmetic.
fn main() {
    let one = 65536;
    let palette = " .:-=+*#%@";
    let width = 64;
    let height = 24;
    var inside = 0;
    for row in 0..height {
        var line = "";
        let ci = (row * 2 * one) / height - one;               // -1.0 .. 1.0
        for col in 0..width {
            let cr = (col * 3 * one) / width - 2 * one;        // -2.0 .. 1.0
            var zr = 0;
            var zi = 0;
            var iter = 0;
            while iter < 50 && zr * zr + zi * zi <= 4 * one * one {
                let t = (zr * zr - zi * zi) / one + cr;
                zi = (2 * zr * zi) / one + ci;
                zr = t;
                iter += 1;
            }
            if iter == 50 { inside += 1; }
            line += chr(palette[iter * (len(palette) - 1) / 50]);
        }
        println(line);
    }
    println(to_string(inside) + " points inside the set");
}

// Expected output (verified against an independent Python implementation):
// expect:                                       ..:.:.                    
// expect:                                      ...::..                    
// expect:                                   ...:-@@#::.                   
// expect:                                ......=@@@@@:....                
// expect:                             ..--...-::-@@@-::::.....            
// expect:                            ....+@-@@@@@@@@@@@@@:*@=:.           
// expect:                          ....::@@@@@@@@@@@@@@@@@@@-..           
// expect:                .............:@@@@@@@@@@@@@@@@@@@@@@...          
// expect:               ..-.-..:......@@@@@@@@@@@@@@@@@@@@@@@@*.          
// expect:              ....:@@@@@@=::@@@@@@@@@@@@@@@@@@@@@@@@::.          
// expect:             ....*@@@@@@@@@-@@@@@@@@@@@@@@@@@@@@@@@@:.           
// expect:       .......:--+@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@..           
// expect: @@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@:...           
// expect:       .......:--+@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@..           
// expect:             ....+@@@@@@@@@-@@@@@@@@@@@@@@@@@@@@@@@@:.           
// expect:              ....:@@@@@@=::@@@@@@@@@@@@@@@@@@@@@@@@::.          
// expect:               ..-.-..:......@@@@@@@@@@@@@@@@@@@@@@@@*.          
// expect:                .............:@@@@@@@@@@@@@@@@@@@@@@...          
// expect:                          ....::@@@@@@@@@@@@@@@@@@@-..           
// expect:                            ....+@-@@@@@@@@@@@@@:*@=:.           
// expect:                             ..-=...-::-@@@-::::.....            
// expect:                                ......=@@@@@:....                
// expect:                                   ...:-@@%::.                   
// expect:                                      ...::..                    
// expect: 423 points inside the set
