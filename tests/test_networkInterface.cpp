#include <gtest/gtest.h>
#include <fstream>
#include <NetworkInterface.h>


class  NetworkInterfaceTest : public ::testing::Test {
protected:
    std::filesystem::path tempRoot;
    void SetUp() override {
        tempRoot = std::filesystem::temp_directory_path() / "mini_nad_test";
        std::filesystem::create_directory(tempRoot);
    }

    void TearDown() override {
        std::filesystem::remove_all(tempRoot);
    }

    void createInterface(const std::string& name , const std::string& state) const {
        const auto interfaceDir = tempRoot / name;
        std::filesystem::create_directory(tempRoot / name );
        std::ofstream file(interfaceDir / "operstate");
        file << state << "\n";
    }
};

TEST_F(NetworkInterfaceTest, StoresName) {
    createInterface("wlan0", "up");
    const NetworkInterface itf("wlan0", tempRoot);
    EXPECT_EQ(itf.name(), "wlan0");

}

TEST_F(NetworkInterfaceTest, RejectsEmptyName) {
    createInterface("wlan0", "up");
    EXPECT_THROW( NetworkInterface(""), std::invalid_argument);
}

TEST_F(NetworkInterfaceTest, ExistingInterfaceReturnsTrue) {
    createInterface("wlan0", "up");
    const NetworkInterface itf("wlan0", tempRoot);
    EXPECT_TRUE(itf.exists());
}

TEST_F(NetworkInterfaceTest, NonExistingInterfaceOperStateThrows) {
    createInterface("docker0", "up");
    const NetworkInterface itf("wlan0", tempRoot);
    EXPECT_THROW(static_cast<void>(itf.operState()), std::runtime_error);
}

TEST_F(NetworkInterfaceTest, ExistingInterfaceReturnsOperState) {
    createInterface("wlan0", "down");
    const NetworkInterface itf("wlan0", tempRoot);
    EXPECT_EQ(itf.operState(), "down");

}