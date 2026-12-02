#include <FileDescriptor.h>
#include <unistd.h>
#include <utility>

FileDescriptor::FileDescriptor(const int fd) noexcept : fd_(fd) {

}

FileDescriptor::FileDescriptor(FileDescriptor &&other) noexcept : fd_(other.release()){

}

FileDescriptor::~FileDescriptor(){
    reset();
}

auto FileDescriptor::operator=(FileDescriptor &&other) noexcept -> FileDescriptor & {
    if (this != &other) {
        reset(other.release());
    }
    return *this;
}

int FileDescriptor::release() noexcept {
    return std::exchange(fd_, -1);
}

void FileDescriptor::reset(const int fd) noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
    }
    fd_ = fd;
}

bool FileDescriptor::valid() const noexcept {
    return fd_ >=0;
}

int FileDescriptor::get() const noexcept {
    return fd_;
}
