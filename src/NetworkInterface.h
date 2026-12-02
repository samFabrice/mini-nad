#ifndef MINI_NAD_CLION_NETWORKINTERFACE_H
#define MINI_NAD_CLION_NETWORKINTERFACE_H

/*==================================================================================================
*                         INCLUDES
==================================================================================================*/
#include <string>
#include <filesystem>
/*==================================================================================================
*                         CLASS DEFINITION AND OBJECT INSTANTIATION
==================================================================================================*/


class NetworkInterface {
public:
    explicit NetworkInterface(std::string name , std::filesystem::path sysfsRoot = "/sys/class/net");
    [[nodiscard]] const std::string& name() const;
    [[nodiscard]] bool exists() const;
    [[nodiscard]] std::string operState() const;
private:
    std::string name_;
    std::filesystem::path sysfsRoot_;
};


#endif /* MINI_NAD_CLION_NETWORKINTERFACE_H */

