#include <sys/wait.h>

#include <cstdio>
#include <cstdlib>

#include "video_pipe.h"

namespace nfsu::app {

struct VideoPipe::Impl {
    std::FILE* pipe = nullptr;
};

VideoPipe::~VideoPipe() {
    close();
    delete impl_;
}

bool VideoPipe::start(const std::string& args) {
    if (!impl_) impl_ = new Impl;
    impl_->pipe = popen(("ffmpeg -y -loglevel error " + args).c_str(), "w");
    return impl_->pipe != nullptr;
}

bool VideoPipe::is_open() const {
    return impl_ && impl_->pipe;
}

bool VideoPipe::write(const void* data, size_t bytes) {
    return impl_ && impl_->pipe && std::fwrite(data, 1, bytes, impl_->pipe) == bytes;
}

bool VideoPipe::close() {
    if (!impl_ || !impl_->pipe) return true;
    const int status = pclose(impl_->pipe);
    impl_->pipe = nullptr;
    return status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool VideoPipe::run_and_wait(const std::string& args) {
    const int status = std::system(("ffmpeg -y -loglevel error " + args).c_str());
    return status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

}  // namespace nfsu::app
