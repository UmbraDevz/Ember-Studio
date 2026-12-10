#include "runner.hpp"

#include <string>
#include <vector>

namespace studio {

std::wstring quoteArg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out += L'"';
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            out += c;
            backslashes = 0;
        }
    }
    out.append(backslashes * 2, L'\\');
    return out + L"\"";
}

Runner::~Runner() {
    stop();
    if (thread_) WaitForSingleObject(thread_, 2000);
    finished();
}

bool Runner::start(HWND notify, const std::wstring& command, const std::wstring& dir, std::wstring* error) {
    if (running()) return false;
    notify_ = notify;

    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE readEnd = nullptr, writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) {
        if (error) *error = L"could not create a pipe";
        return false;
    }
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = writeEnd;
    si.hStdError = writeEnd;

    // /s /c "..." makes cmd.exe strip exactly the outer quotes.
    wchar_t comspec[MAX_PATH] = L"cmd.exe";
    GetEnvironmentVariableW(L"ComSpec", comspec, MAX_PATH);
    std::wstring cmdline = quoteArg(comspec) + L" /d /s /c \"" + command + L"\"";
    std::vector<wchar_t> buf(cmdline.begin(), cmdline.end());
    buf.push_back(0);

    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, nullptr,
                             dir.empty() ? nullptr : dir.c_str(), &si, &pi);
    CloseHandle(writeEnd);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(readEnd);
        if (error) *error = L"could not start cmd.exe (error " + std::to_wstring(GetLastError()) + L")";
        return false;
    }

    // A job lets Stop terminate the whole process tree, not just cmd.exe.
    job_ = CreateJobObjectW(nullptr, nullptr);
    if (job_) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &info, sizeof info);
        AssignProcessToJobObject(job_, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    process_ = pi.hProcess;
    readPipe_ = readEnd;
    thread_ = CreateThread(nullptr, 0, readerThread, this, 0, nullptr);
    return true;
}

// Decodes compiler output: UTF-8 if it is valid UTF-8, else the OEM code page
// that console programs use. An incomplete UTF-8 sequence at the end of a
// chunk is kept for the next one.
static std::wstring decode(std::string& pending) {
    size_t cut = pending.size();
    for (size_t back = 1; back <= 3 && back <= pending.size(); ++back) {
        unsigned char c = static_cast<unsigned char>(pending[pending.size() - back]);
        if ((c & 0xC0) == 0x80) continue;  // continuation byte
        size_t need = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
        if (need > back) cut = pending.size() - back;
        break;
    }
    std::string chunk = pending.substr(0, cut);
    pending.erase(0, cut);
    if (chunk.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, chunk.data(), static_cast<int>(chunk.size()), nullptr, 0);
    UINT cp = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    if (n <= 0) {
        cp = GetOEMCP();
        flags = 0;
        n = MultiByteToWideChar(cp, 0, chunk.data(), static_cast<int>(chunk.size()), nullptr, 0);
    }
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(cp, flags, chunk.data(), static_cast<int>(chunk.size()), out.data(), n);
    return out;
}

DWORD WINAPI Runner::readerThread(void* param) {
    auto* self = static_cast<Runner*>(param);
    std::string pending;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(self->readPipe_, buf, sizeof buf, &got, nullptr) && got > 0) {
        pending.append(buf, got);
        std::wstring text = decode(pending);
        if (!text.empty()) PostMessageW(self->notify_, WM_RUNNER_OUTPUT, 0, reinterpret_cast<LPARAM>(new std::wstring(text)));
    }
    if (!pending.empty()) {
        std::wstring text = decode(pending);
        text += std::wstring(pending.begin(), pending.end());
        PostMessageW(self->notify_, WM_RUNNER_OUTPUT, 0, reinterpret_cast<LPARAM>(new std::wstring(text)));
    }
    WaitForSingleObject(self->process_, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(self->process_, &code);
    PostMessageW(self->notify_, WM_RUNNER_DONE, code, 0);
    return 0;
}

void Runner::stop() {
    if (!process_) return;
    if (job_) TerminateJobObject(job_, 1);
    else TerminateProcess(process_, 1);
}

void Runner::finished() {
    if (thread_) {
        WaitForSingleObject(thread_, INFINITE);
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    if (readPipe_) {
        CloseHandle(readPipe_);
        readPipe_ = nullptr;
    }
    if (process_) {
        CloseHandle(process_);
        process_ = nullptr;
    }
    if (job_) {
        CloseHandle(job_);
        job_ = nullptr;
    }
}

}  // namespace studio
