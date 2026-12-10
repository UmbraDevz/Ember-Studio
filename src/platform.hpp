// Operating-system services used by the compiler driver (POSIX and Windows).
#pragma once

#include <string>
#include <vector>

namespace ember::platform {

// Runs a program, searching PATH, and waits for it. Returns its exit status,
// or -1 if it could not be started (with a reason in *error).
int runProcess(const std::vector<std::string>& args, std::string* error);

// Creates a new, empty temporary file whose name ends in `suffix`.
// Returns its path, or "" on failure.
std::string makeTempFile(const std::string& suffix);

// True if diagnostics written to stderr can use ANSI colors (on Windows this
// also switches the console into VT mode).
bool stderrSupportsColor();

// True when the program owns its console window, i.e. it was started by
// double-clicking it or dropping a file onto it in Explorer rather than from
// a command prompt. Always false outside Windows.
bool startedFromExplorer();

// "Press Enter to close..." so a console window does not vanish immediately.
void waitForEnter();

// Suffix of executable files: ".exe" on Windows, "" elsewhere.
const char* exeSuffix();

// Directory separators accepted by the OS.
bool isPathSeparator(char c);

}  // namespace ember::platform
