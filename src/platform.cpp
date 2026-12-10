#include "platform.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace ember::platform {

#ifdef _WIN32

namespace {

// Quotes one argument so that the C runtime of the child process parses it
// back unchanged (the rules of CommandLineToArgvW).
std::string quoteArg(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) return arg;
    std::string out = "\"";
    size_t backslashes = 0;
    for (char c : arg) {
        if (c == '\\') {
            ++backslashes;
        } else if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out += '"';
            backslashes = 0;
        } else {
            out.append(backslashes, '\\');
            out += c;
            backslashes = 0;
        }
    }
    out.append(backslashes * 2, '\\');
    return out + "\"";
}

std::string lastErrorMessage() {
    DWORD code = GetLastError();
    char* buf = nullptr;
    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, code, 0, reinterpret_cast<LPSTR>(&buf), 0, nullptr);
    std::string msg = buf ? buf : "error " + std::to_string(code);
    if (buf) LocalFree(buf);
    while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r' || msg.back() == '.')) msg.pop_back();
    return msg;
}

}  // namespace

int runProcess(const std::vector<std::string>& args, std::string* error) {
    std::string cmdline;
    for (const auto& a : args) {
        if (!cmdline.empty()) cmdline += ' ';
        cmdline += quoteArg(a);
    }
    std::vector<char> buf(cmdline.begin(), cmdline.end());
    buf.push_back('\0');

    // Pass our standard handles on explicitly: when emberc runs inside a GUI
    // program (Ember Studio) they are pipes, and there is no console to share.
    STARTUPINFOA si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    DWORD flags = GetConsoleWindow() ? 0 : CREATE_NO_WINDOW;
    PROCESS_INFORMATION pi{};
    std::fflush(stdout);
    std::fflush(stderr);
    if (!CreateProcessA(nullptr, buf.data(), nullptr, nullptr, TRUE, flags, nullptr, nullptr, &si, &pi)) {
        if (error) *error = lastErrorMessage();
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}

std::string makeTempFile(const std::string& suffix) {
    char dir[MAX_PATH + 1];
    DWORD n = GetTempPathA(sizeof dir, dir);
    if (n == 0 || n > MAX_PATH) return "";
    for (unsigned attempt = 0; attempt < 100; ++attempt) {
        std::string path = std::string(dir) + "emberc-" + std::to_string(GetCurrentProcessId()) + "-" +
                           std::to_string(GetTickCount() % 100000) + "-" + std::to_string(attempt) + suffix;
        HANDLE h = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            return path;
        }
        if (GetLastError() != ERROR_FILE_EXISTS) return "";
    }
    return "";
}

bool stderrSupportsColor() {
    if (!_isatty(_fileno(stderr))) return false;
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(h, &mode)) return false;
    return SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
}

bool startedFromExplorer() {
    DWORD pids[2];
    return GetConsoleProcessList(pids, 2) == 1;
}

const char* exeSuffix() { return ".exe"; }

bool isPathSeparator(char c) { return c == '/' || c == '\\' || c == ':'; }

#else  // POSIX

int runProcess(const std::vector<std::string>& args, std::string* error) {
    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid;
    int rc = posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ);
    if (rc != 0) {
        if (error) *error = std::strerror(rc);
        return -1;
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        if (error) *error = std::strerror(errno);
        return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

std::string makeTempFile(const std::string& suffix) {
    const char* dir = std::getenv("TMPDIR");
    std::string tmpl = std::string(dir && *dir ? dir : "/tmp") + "/emberc-XXXXXX" + suffix;
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    int fd = mkstemps(buf.data(), static_cast<int>(suffix.size()));
    if (fd < 0) return "";
    close(fd);
    return buf.data();
}

bool stderrSupportsColor() { return isatty(STDERR_FILENO) != 0; }

bool startedFromExplorer() { return false; }

const char* exeSuffix() { return ""; }

bool isPathSeparator(char c) { return c == '/'; }

#endif

void waitForEnter() {
    std::cout << "\nPress Enter to close this window..." << std::flush;
    std::string line;
    std::getline(std::cin, line);
}

}  // namespace ember::platform
