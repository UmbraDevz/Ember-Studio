// emberc: the Ember compiler driver.
//
//   source --(Lexer)--> tokens --(Parser)--> AST --(Sema)--> typed AST
//          --(Optimizer)--> AST --(CodeGen)--> x86-64 assembly --(gcc/cc)--> executable
//
// On Windows, emberc.exe also works as a small desktop app: double-clicking
// it opens an interactive prompt, and dropping an .em file onto it compiles
// the file to an .exe next to it and runs it.

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "codegen.hpp"
#include "lexer.hpp"
#include "optimize.hpp"
#include "parser.hpp"
#include "platform.hpp"
#include "sema.hpp"

namespace {

constexpr const char* kVersion = "emberc 1.1.0";

struct Options {
    std::string input;
    std::string output;
    bool emitAsm = false;    // -S
    bool checkOnly = false;  // --check
    bool run = false;        // --run
    bool optimize = true;    // -O0 disables
    bool warnings = true;    // -w disables
    bool werror = false;     // -Werror
    std::string color = "auto";
    std::string cc;
    ember::Target target = ember::hostTarget();
};

const char* defaultCC(ember::Target target) {
    if (target == ember::hostTarget()) return ember::hostTarget() == ember::Target::Windows ? "gcc" : "cc";
    return target == ember::Target::Windows ? "x86_64-w64-mingw32-gcc" : "x86_64-linux-gnu-gcc";
}

void usage(std::ostream& os) {
    os << "Usage: emberc [options] <file.em>\n"
          "\n"
          "Compiles an Ember program to a native x86-64 executable.\n"
          "\n"
          "Options:\n"
          "  -o <file>          Write output to <file>\n"
          "  -S                 Emit assembly (.s) instead of an executable\n"
          "  -r, --run          Compile and immediately run the program\n"
          "  --check            Only check the program for errors; produce no output\n"
          "  -O0                Disable optimizations\n"
          "  -O, -O1            Enable optimizations (default)\n"
          "  -w                 Suppress warnings\n"
          "  -Werror            Treat warnings as errors\n"
          "  --color=<when>     Colorize diagnostics: auto, always, never\n"
          "  --target=<os>      Generate code for 'windows' or 'linux' (default: "
       << (ember::hostTarget() == ember::Target::Windows ? "windows" : "linux")
       << ")\n"
          "  --cc <path>        Compiler used to assemble and link (default: $CC or "
       << defaultCC(ember::hostTarget())
       << ")\n"
          "  -h, --help         Show this help\n"
          "  --version          Show version information\n";
}

bool parseArgs(int argc, char** argv, Options& opt) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto needValue = [&](const char* flag) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "emberc: error: missing value after '" << flag << "'\n";
                return nullptr;
            }
            return argv[++i];
        };
        if (a == "-h" || a == "--help" || a == "/?") {
            usage(std::cout);
            std::exit(0);
        } else if (a == "--version") {
            std::cout << kVersion << "\n";
            std::exit(0);
        } else if (a == "-o") {
            const char* v = needValue("-o");
            if (!v) return false;
            opt.output = v;
        } else if (a == "-S") {
            opt.emitAsm = true;
        } else if (a == "-r" || a == "--run") {
            opt.run = true;
        } else if (a == "--check") {
            opt.checkOnly = true;
        } else if (a == "-O0") {
            opt.optimize = false;
        } else if (a == "-O" || a == "-O1" || a == "-O2") {
            opt.optimize = true;
        } else if (a == "-w") {
            opt.warnings = false;
        } else if (a == "-Werror") {
            opt.werror = true;
        } else if (a.rfind("--color=", 0) == 0) {
            opt.color = a.substr(8);
            if (opt.color != "auto" && opt.color != "always" && opt.color != "never") {
                std::cerr << "emberc: error: invalid --color value '" << opt.color << "'\n";
                return false;
            }
        } else if (a.rfind("--target=", 0) == 0) {
            std::string t = a.substr(9);
            if (t == "windows" || t == "win64" || t == "x86_64-w64-mingw32") {
                opt.target = ember::Target::Windows;
            } else if (t == "linux" || t == "x86_64-linux-gnu") {
                opt.target = ember::Target::Linux;
            } else {
                std::cerr << "emberc: error: unknown target '" << t << "' (expected 'windows' or 'linux')\n";
                return false;
            }
        } else if (a == "--cc") {
            const char* v = needValue("--cc");
            if (!v) return false;
            opt.cc = v;
        } else if (!a.empty() && a[0] == '-' && a != "-") {
            std::cerr << "emberc: error: unknown option '" << a << "' (see --help)\n";
            return false;
        } else if (opt.input.empty()) {
            opt.input = a;
        } else {
            std::cerr << "emberc: error: multiple input files given ('" << opt.input << "' and '" << a << "')\n";
            return false;
        }
    }
    if (opt.input.empty()) {
        std::cerr << "emberc: error: no input file (see --help)\n";
        return false;
    }
    if (opt.run && opt.emitAsm) {
        std::cerr << "emberc: error: --run cannot be combined with -S\n";
        return false;
    }
    return true;
}

bool readFile(const std::string& path, std::string& out) {
    if (path == "-") {
        std::ostringstream ss;
        ss << std::cin.rdbuf();
        out = ss.str();
        return true;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool writeFile(const std::string& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary);
    out << data;
    return static_cast<bool>(out);
}

size_t lastSeparator(const std::string& path) {
    for (size_t i = path.size(); i-- > 0;) {
        if (ember::platform::isPathSeparator(path[i])) return i;
    }
    return std::string::npos;
}

// "dir/prog.em" -> "prog"
std::string stem(const std::string& path) {
    size_t sep = lastSeparator(path);
    std::string base = sep == std::string::npos ? path : path.substr(sep + 1);
    size_t dot = base.find_last_of('.');
    if (dot != std::string::npos && dot > 0) base = base.substr(0, dot);
    return base.empty() || base == "-" ? "a" : base;
}

// "dir/prog.em" -> "dir/prog"
std::string withoutExtension(const std::string& path) {
    size_t sep = lastSeparator(path);
    size_t dot = path.find_last_of('.');
    if (dot != std::string::npos && (sep == std::string::npos || dot > sep + 1)) return path.substr(0, dot);
    return path;
}

bool endsWithIgnoreCase(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    for (size_t i = 0; i < suffix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[s.size() - suffix.size() + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

void printSummary(const ember::Diagnostics& diag) {
    int e = diag.errorCount(), w = diag.warningCount();
    if (e == 0) return;
    std::cerr << e << (e == 1 ? " error" : " errors");
    if (w > 0) std::cerr << " and " << w << (w == 1 ? " warning" : " warnings");
    std::cerr << " generated.\n";
}

// Compiles (and with --run, runs) one program. Returns the process exit code.
int compile(const Options& opt) {
    std::string text;
    if (!readFile(opt.input, text)) {
        std::cerr << "emberc: error: cannot read '" << opt.input << "': " << std::strerror(errno) << "\n";
        return 2;
    }

    std::string displayName = opt.input == "-" ? "<stdin>" : opt.input;
    ember::SourceFile source(displayName, std::move(text));
    ember::Diagnostics diag(source);
    diag.setColor(opt.color == "auto" ? ember::platform::stderrSupportsColor() : opt.color == "always");
    diag.setWarningsEnabled(opt.warnings);
    diag.setWarningsAsErrors(opt.werror);

    // Front end.
    ember::Lexer lexer(source, diag);
    std::vector<ember::Token> tokens = lexer.tokenize();
    ember::Parser parser(std::move(tokens), diag);
    std::unique_ptr<ember::Program> program = parser.parseProgram();
    if (diag.hasErrors()) {
        printSummary(diag);
        return 1;
    }
    ember::Sema sema(*program, diag);
    sema.run();
    if (diag.hasErrors()) {
        printSummary(diag);
        return 1;
    }

    // Middle and back end.
    if (opt.checkOnly) return 0;
    if (opt.optimize) ember::optimizeProgram(*program);
    ember::CodeGen codegen(*program, displayName, opt.target);
    std::string assembly = codegen.generate();

    if (opt.emitAsm) {
        std::string out = opt.output.empty() ? stem(opt.input) + ".s" : opt.output;
        if (out == "-") {
            std::cout << assembly;
            return 0;
        }
        if (!writeFile(out, assembly)) {
            std::cerr << "emberc: error: cannot write '" << out << "'\n";
            return 2;
        }
        return 0;
    }

    std::string asmPath = ember::platform::makeTempFile(".s");
    if (asmPath.empty() || !writeFile(asmPath, assembly)) {
        std::cerr << "emberc: error: cannot create a temporary file\n";
        if (!asmPath.empty()) std::remove(asmPath.c_str());
        return 2;
    }

    const std::string exeExt = opt.target == ember::Target::Windows ? ".exe" : "";
    std::string exePath = opt.output;
    bool tempExe = false;
    if (exePath.empty()) {
        if (opt.run) {
            exePath = ember::platform::makeTempFile(exeExt);
            tempExe = true;
        } else {
            exePath = stem(opt.input) + exeExt;
        }
    } else if (!exeExt.empty() && !endsWithIgnoreCase(exePath, exeExt)) {
        exePath += exeExt;  // the linker would add it anyway; keep track of the real name
    }

    std::string cc = opt.cc;
    if (cc.empty()) {
        const char* envCC = std::getenv("CC");
        cc = envCC && *envCC ? envCC : defaultCC(opt.target);
    }
    std::string why;
    std::vector<std::string> link{cc, "-o", exePath, asmPath};
    if (opt.target == ember::Target::Windows) {
        // Windows gives a program 1 MB of stack by default; reserve 8 MB as on Linux.
        link.push_back("-Wl,--stack,8388608");
    }
    int status = ember::platform::runProcess(link, &why);
    std::remove(asmPath.c_str());
    if (status != 0) {
        if (status < 0) {
            std::cerr << "emberc: error: could not run '" << cc << "': " << why << "\n";
            std::cerr << "emberc: note: Ember uses " << (opt.target == ember::Target::Windows ? "MinGW-w64 gcc" : "a C compiler")
                      << " to assemble and link programs; install it and make sure it is on PATH, or pass --cc <path>\n";
        } else {
            std::cerr << "emberc: error: assembling/linking with '" << cc << "' failed\n";
        }
        if (tempExe) std::remove(exePath.c_str());
        return 1;
    }

    if (!opt.run) return 0;
    std::string runPath = exePath;
    if (lastSeparator(runPath) == std::string::npos) runPath = (exeExt.empty() ? "./" : ".\\") + runPath;
    int code = ember::platform::runProcess({runPath}, &why);
    if (code < 0) std::cerr << "emberc: error: could not run '" << exePath << "': " << why << "\n";
    if (tempExe) std::remove(exePath.c_str());
    return code < 0 ? 1 : code;
}

std::string trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    s.erase(0, i);
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    return s;
}

// Compiles `path` to an executable next to it, then runs it.
int compileAndRunBeside(const std::string& path) {
    Options opt;
    opt.input = path;
    opt.output = withoutExtension(path) + ember::platform::exeSuffix();
    opt.run = true;
    std::cout << "Compiling " << path << " -> " << opt.output << "\n";
    std::cout << "----------------------------------------------------------------\n" << std::flush;
    int code = compile(opt);
    std::cout << "\n----------------------------------------------------------------\n";
    std::cout << "Finished with exit code " << code << "\n";
    return code;
}

// Started by double-clicking emberc.exe: a small interactive front end.
int interactive() {
    std::cout << kVersion << " - the Ember compiler\n\n"
              << "Type the path of an Ember source file (.em) and press Enter, or drag the\n"
              << "file onto this window. It is compiled to an .exe next to the source file\n"
              << "and run. Press Enter on an empty line to quit.\n"
              << "\nFrom a command prompt, run 'emberc --help' for all options.\n";
    for (;;) {
        std::cout << "\nember> " << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) return 0;
        line = trim(line);
        if (line.empty()) return 0;
        compileAndRunBeside(line);
    }
}

}  // namespace

#ifdef EMBER_EMBEDDED
// Built into Ember Studio, which calls this for "EmberStudio.exe --emberc ...".
int emberc_main(int argc, char** argv) {
#else
int main(int argc, char** argv) {
#endif
    // EMBERC_APP_MODE=1 forces the Explorer behaviour (used for testing).
    const char* appMode = std::getenv("EMBERC_APP_MODE");
    if (ember::platform::startedFromExplorer() || (appMode && std::strcmp(appMode, "1") == 0)) {
        if (argc == 1) return interactive();
        if (argc == 2 && argv[1][0] != '-') {  // a file dropped onto emberc.exe
            int code = compileAndRunBeside(argv[1]);
            ember::platform::waitForEnter();
            return code;
        }
    }
    Options opt;
    if (!parseArgs(argc, argv, opt)) return 2;
    return compile(opt);
}
