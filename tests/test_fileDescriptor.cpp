#include <gtest/gtest.h>
#include <fcntl.h>
#include <unistd.h>
#include <FileDescriptor.h>

namespace {
    bool isOpen(int fd) {
        return ::fcntl(fd, F_GETFD) != -1;
    }
}

TEST(FileDescriptorTest, DefaultIsInvalid) {
    const FileDescriptor fd;
    EXPECT_FALSE(fd.valid());
}

TEST(FileDescriptorTest, CloseOnDestruction) {
    const int raw = ::open("/dev/null", O_RDONLY);
    ASSERT_GE(raw, 0);
    {
        const FileDescriptor fd(raw);
        EXPECT_TRUE(isOpen(raw));
    }
    EXPECT_FALSE(isOpen(raw));
}

TEST(FileDescriptorTest, MoveConstructorTransfersOwnership) {
    const int raw = ::open("/dev/null", O_RDONLY);
    ASSERT_GE(raw, 0);
    FileDescriptor fd1(raw);
    const FileDescriptor fd2 = std::move(fd1);
    EXPECT_EQ(fd2.get(), raw);
    EXPECT_EQ(fd1.get(), -1);
}

TEST(FileDescriptorTest, ReleaseDoesNotClose) {
    const int raw = ::open("/dev/null", O_RDONLY);
    ASSERT_GE(raw, 0);
    {
        FileDescriptor fd(raw);
        EXPECT_EQ(fd.release(), raw);
    }
    EXPECT_TRUE(isOpen(raw));
    ::close(raw);
}

TEST(FileDescriptorTest, MoveAssignmentTransfersOwnership) {
    const int raw1 = ::open("/dev/null", O_RDONLY);
    const int raw2 = ::open("/dev/null", O_RDONLY);
    ASSERT_GE(raw2, 0);
    ASSERT_GE(raw1, 0);
    FileDescriptor fd1(raw1), fd2(raw2);
    fd1 = std::move(fd2);

    EXPECT_EQ(fd1.get(), raw2);
    EXPECT_EQ(fd2.get(), -1);
    EXPECT_FALSE(isOpen(raw1));
    EXPECT_TRUE(isOpen(raw2));

}