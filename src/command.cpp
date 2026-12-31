// SPDX-License-Identifier: GPL-3.0-or-later
#include "command.h"

#include <algorithm>
#include <array>
#include <exception>
#include <functional>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>

#include <filesystem>
#else
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace rsu {
namespace {

// Feeds the program and reads both streams. Each function closes its end of the pipe, also when it fails. The
// program then ends on its own, because nobody reads what it writes. Returns false when memory or threads run out.
bool talk(const std::function<void()>& feed, const std::function<void()>& close_feed, const std::function<bool()>& read_errors,
          const std::function<void()>& close_errors, const std::function<bool()>& read_output, const std::function<void()>& close_output) {
    std::thread writer, errors;
    bool started = false, errors_fine = false, output_fine = false;
    try {
        writer = std::thread(feed);
        errors = std::thread([&] { errors_fine = read_errors(); });
        started = true;
    } catch (const std::exception&) {
        if (!writer.joinable()) close_feed();
        close_errors();
        close_output();
    }
    if (started) output_fine = read_output();
    if (writer.joinable()) writer.join();
    if (errors.joinable()) errors.join();
    return started && errors_fine && output_fine;
}

constexpr const char* kTooLittle = "not enough memory for what git prints";

}  // namespace

#ifdef _WIN32
namespace {

std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// Quoting that CommandLineToArgvW undoes.
std::wstring quote(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
    std::wstring r = L"\"";
    size_t slashes = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { ++slashes; continue; }
        r.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        r += c;
    }
    r.append(slashes * 2, L'\\');
    return r + L'"';
}

bool read_all(HANDLE h, std::string& to) {
    bool fine = true;
    try {
        std::array<char, 65536> buf;
        DWORD n = 0;
        while (ReadFile(h, buf.data(), DWORD(buf.size()), &n, nullptr) && n) to.append(buf.data(), n);
    } catch (const std::exception&) {
        fine = false;
    }
    CloseHandle(h);
    return fine;
}

// Windows looks for a program in the current folder before it looks in PATH, and that folder can come from
// somebody else. This looks only in the full paths of PATH. Returns nothing when it is not there.
std::wstring in_path(const std::wstring& name) {
    std::wstring all(GetEnvironmentVariableW(L"PATH", nullptr, 0), L'\0');
    all.resize(all.empty() ? 0 : GetEnvironmentVariableW(L"PATH", all.data(), DWORD(all.size())));
    for (size_t p = 0; p <= all.size();) {
        const size_t end = std::min(all.find(L';', p), all.size());
        std::wstring folder = all.substr(p, end - p);
        p = end + 1;
        std::erase(folder, L'"');
        const std::filesystem::path file = std::filesystem::path(folder) / (name + L".exe");
        std::error_code e;
        if (file.is_absolute() && std::filesystem::is_regular_file(file, e)) return file.wstring();
    }
    return {};
}

}  // namespace

ProcessResult run_process(const std::vector<std::string>& args, const std::string& input) {
    ProcessResult r;
    std::wstring line;
    for (const auto& a : args) line += (line.empty() ? L"" : L" ") + quote(widen(a));
    std::wstring program = widen(args[0]);
    if (program.find_first_of(L"/\\:") == std::wstring::npos) program = in_path(program);
    if (program.empty()) {
        r.err = "cannot start " + args[0];
        return r;
    }

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE in_r, in_w, out_r, out_w, err_r, err_w;
    if (!CreatePipe(&in_r, &in_w, &sa, 0) || !CreatePipe(&out_r, &out_w, &sa, 0) || !CreatePipe(&err_r, &err_w, &sa, 0)) {
        r.err = "cannot create a pipe";
        return r;
    }
    SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(err_r, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in_r;
    si.hStdOutput = out_w;
    si.hStdError = err_w;
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(in_r);
    CloseHandle(out_w);
    CloseHandle(err_w);
    if (!ok) {
        CloseHandle(in_w);
        CloseHandle(out_r);
        CloseHandle(err_r);
        r.err = "cannot start " + args[0];
        return r;
    }
    const bool fine = talk(
        [&] {
            size_t done = 0;
            DWORD n = 0;
            while (done < input.size() &&
                   WriteFile(in_w, input.data() + done, DWORD(std::min<size_t>(input.size() - done, 1 << 20)), &n, nullptr))
                done += n;
            CloseHandle(in_w);
        },
        [&] { CloseHandle(in_w); }, [&] { return read_all(err_r, r.err); }, [&] { CloseHandle(err_r); },
        [&] { return read_all(out_r, r.out); }, [&] { CloseHandle(out_r); });
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (fine) r.status = int(code);
    else r.err = kTooLittle;
    return r;
}

void print(std::FILE* to, const std::string& text) {
    const HANDLE h = _fileno(to) < 0 ? INVALID_HANDLE_VALUE : HANDLE(_get_osfhandle(_fileno(to)));
    DWORD mode = 0;
    if (!GetConsoleMode(h, &mode)) {
        std::fwrite(text.data(), 1, text.size(), to);
        return;
    }
    const std::wstring w = widen(text);
    for (size_t p = 0; p < w.size();) {
        size_t n = std::min<size_t>(w.size() - p, 8000);
        if (n > 1 && w[p + n - 1] >= 0xD800 && w[p + n - 1] <= 0xDBFF) --n;  // the other half comes with the next part
        DWORD done = 0;
        if (!WriteConsoleW(h, w.data() + p, DWORD(n), &done, nullptr) || !done) {
            std::fwrite(text.data(), 1, text.size(), to);  // this fails too, and main() then sees the error
            return;
        }
        p += done;
    }
}

#else
namespace {

bool read_all(int fd, std::string& to) {
    bool fine = true;
    try {
        std::array<char, 65536> buf;
        for (;;) {
            ssize_t n = read(fd, buf.data(), buf.size());
            if (n > 0) to.append(buf.data(), size_t(n));
            else if (n == 0 || errno != EINTR) break;
        }
    } catch (const std::exception&) {
        fine = false;
    }
    close(fd);
    return fine;
}

}  // namespace

ProcessResult run_process(const std::vector<std::string>& args, const std::string& input) {
    ProcessResult r;
    int in[2], out[2], err[2], failed[2];
    if (pipe(in) || pipe(out) || pipe(err) || pipe(failed)) {
        r.err = "cannot create a pipe";
        return r;
    }
    // A program that stops reading early must not kill us.
    signal(SIGPIPE, SIG_IGN);

    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    pid_t pid = fork();
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        dup2(in[0], 0);
        dup2(out[1], 1);
        dup2(err[1], 2);
        for (int* p : {in, out, err}) close(p[0]), close(p[1]);
        close(failed[0]);
        fcntl(failed[1], F_SETFD, FD_CLOEXEC);
        execvp(argv[0], argv.data());
        int e = errno;
        ssize_t w = write(failed[1], &e, sizeof e);
        (void)w;
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    close(err[1]);
    close(failed[1]);
    if (pid < 0) {
        for (int fd : {in[1], out[0], err[0], failed[0]}) close(fd);
        r.err = "cannot start " + args[0];
        return r;
    }
    const bool fine = talk(
        [&] {
            size_t done = 0;
            while (done < input.size()) {
                ssize_t n = write(in[1], input.data() + done, input.size() - done);
                if (n > 0) done += size_t(n);
                else if (errno != EINTR) break;
            }
            close(in[1]);
        },
        [&] { close(in[1]); }, [&] { return read_all(err[0], r.err); }, [&] { close(err[0]); },
        [&] { return read_all(out[0], r.out); }, [&] { close(out[0]); });
    int e = 0;
    bool not_started = read(failed[0], &e, sizeof e) == sizeof e;
    close(failed[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (not_started) r.err = "cannot start " + args[0] + ": " + std::strerror(e);
    else if (!fine) r.err = kTooLittle;
    else r.status = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
    return r;
}

void print(std::FILE* to, const std::string& text) { std::fwrite(text.data(), 1, text.size(), to); }
#endif

}  // namespace rsu
