#include "platform/os.h"
#include "video_pipe.h"

namespace nfsu::app {

// _popen geht in Fensterprogrammen nicht zuverlässig, deshalb CreateProcess.
struct VideoPipe::Impl {
    HANDLE pipe = nullptr, process = nullptr;
};

namespace {

HANDLE run_ffmpeg(const std::string& args, HANDLE* input) {
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    HANDLE read = nullptr;
    if (input) {
        SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
        if (!CreatePipe(&read, input, &inherit, 1 << 22)) return nullptr;
        SetHandleInformation(*input, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = read;
    }
    std::string command = "ffmpeg -y -loglevel error " + args;
    PROCESS_INFORMATION pi = {};
    const BOOL ok = CreateProcessA(nullptr, command.data(), nullptr, nullptr, input != nullptr, CREATE_NO_WINDOW,
                                   nullptr, nullptr, &si, &pi);
    if (read) CloseHandle(read);
    if (!ok) return nullptr;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

bool wait_ok(HANDLE process) {
    DWORD code = 1;
    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &code);
    CloseHandle(process);
    return code == 0;
}

}  // namespace

VideoPipe::~VideoPipe() {
    close();
    delete impl_;
}

bool VideoPipe::start(const std::string& args) {
    if (!impl_) impl_ = new Impl;
    impl_->process = run_ffmpeg(args, &impl_->pipe);
    return impl_->process != nullptr;
}

bool VideoPipe::is_open() const {
    return impl_ && impl_->pipe;
}

bool VideoPipe::write(const void* data, size_t bytes) {
    DWORD written = 0;
    return impl_ && impl_->pipe && WriteFile(impl_->pipe, data, DWORD(bytes), &written, nullptr) && written == bytes;
}

bool VideoPipe::close() {
    if (!impl_) return true;
    if (impl_->pipe) CloseHandle(impl_->pipe);
    impl_->pipe = nullptr;
    const bool ok = !impl_->process || wait_ok(impl_->process);
    impl_->process = nullptr;
    return ok;
}

bool VideoPipe::run_and_wait(const std::string& args) {
    const HANDLE process = run_ffmpeg(args, nullptr);
    return process && wait_ok(process);
}

}  // namespace nfsu::app
