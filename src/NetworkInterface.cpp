#include <stdexcept>
#include <filesystem>
#include <fstream>
#include "NetworkInterface.h"


NetworkInterface::NetworkInterface(std::string name, std::filesystem::path sysfsRoot) :
                            name_(std::move(name)), sysfsRoot_(std::move(sysfsRoot)) {
    if (name_.empty()) {
        throw std::invalid_argument("NetWorkInterface :  name must not be empty");
    }
}

const std::string& NetworkInterface::name() const {
    return name_;
}

bool NetworkInterface::exists() const {

    const auto interfacePath = sysfsRoot_/ name_;

    return std::filesystem::exists(interfacePath);
}

std::string NetworkInterface::operState() const {
    std::string state;
    const auto interfaceStatePath = sysfsRoot_/ name_ / "operstate";

    std::ifstream file(interfaceStatePath);

    if (!file.is_open()) {
        throw std::runtime_error("Unable to open operstate file");
    }

    if (!(file >> state)) {
        throw std::runtime_error("Unable to read operstate contains");
    }
    return state;
}
