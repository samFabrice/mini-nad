#ifndef MINI_NAD_CLION_FILEDESCRIPTOR_H
#define MINI_NAD_CLION_FILEDESCRIPTOR_H

class FileDescriptor {
public:
    FileDescriptor() = default;
    explicit FileDescriptor(int fd) noexcept;

    ~FileDescriptor();

    FileDescriptor(const FileDescriptor&) = delete;
    auto operator=(const FileDescriptor&) -> FileDescriptor& = delete;

    FileDescriptor(FileDescriptor&& other) noexcept;
    auto operator=(FileDescriptor&& other) noexcept ->FileDescriptor&;

    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] int get() const noexcept;
    [[nodiscard]] int release() noexcept;
    void reset(int fd = -1) noexcept;
private:
    int fd_ {-1};
};
#endif
