// Runs a build command in the background and streams its output to a window.
#pragma once

#include <windows.h>

#include <string>

namespace studio {

// Posted to the notify window. WM_RUNNER_OUTPUT carries a heap-allocated
// std::wstring* in lParam that the receiver must delete. WM_RUNNER_DONE
// carries the exit code in wParam.
constexpr UINT WM_RUNNER_OUTPUT = WM_APP + 1;
constexpr UINT WM_RUNNER_DONE = WM_APP + 2;

class Runner {
public:
    ~Runner();

    // Runs `command` through cmd.exe in `dir`, without a console window and
    // with stdin connected to NUL. Returns false (with *error) if it could
    // not be started.
    bool start(HWND notify, const std::wstring& command, const std::wstring& dir, std::wstring* error);

    // Terminates the command and every process it started.
    void stop();

    bool running() const { return process_ != nullptr; }

    // Call when WM_RUNNER_DONE arrives, to release the handles.
    void finished();

private:
    static DWORD WINAPI readerThread(void* self);

    HWND notify_ = nullptr;
    HANDLE process_ = nullptr;
    HANDLE job_ = nullptr;
    HANDLE readPipe_ = nullptr;
    HANDLE thread_ = nullptr;
};

// Quotes one argument for CommandLineToArgvW / the C runtime.
std::wstring quoteArg(const std::wstring& arg);

}  // namespace studio
