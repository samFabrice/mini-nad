#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <stdexcept>
#include <array>
#include <iostream>

#include "NetworkMonitor.h"
#include "net/if.h"

NetworkMonitor::NetworkMonitor() : socket_(::socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE)) {
    if (!socket_.valid()) {
        throw std::runtime_error("Failed to create NETLINK_ROUTE socket");
    }

    sockaddr_nl address {};
    address.nl_family = AF_NETLINK;
    address.nl_groups = RTMGRP_LINK;
    if (::bind(socket_.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address) ) < 0) {
        throw std::runtime_error("Failed to bind NETLINK_ROUTE socket");
    }

}

bool NetworkMonitor::valid() const noexcept {
    return socket_.valid();
}

void NetworkMonitor::waitForEvent() const {
    std::array<char, 8192> buffer {};

    const auto bytesRcv =  ::recv(socket_.get(), buffer.data(), buffer.size(), 0);

    if (bytesRcv < 0) {
        throw std::runtime_error("Failed to receive Netlink message");
    }

    std::cout << "Received " << bytesRcv << " bytes from Netlink \n";

    const auto *header = reinterpret_cast<nlmsghdr*>(buffer.data());

    std::cout << "Message length : "\
              << header->nlmsg_len \
              << '\n';
    if (header->nlmsg_type == RTM_NEWLINK) {
        std::cout << "RTM_NEWLINK received\n";
        const auto *interfaceInfo = static_cast<ifinfomsg*>(NLMSG_DATA(header));

        std::cout << "Interface index "\
                  << interfaceInfo->ifi_index \
                  << '\n';
        std::cout << "Interface flags "\
                  << interfaceInfo->ifi_flags \
                  << '\n';

        std::array<char, IF_NAMESIZE> interfaceName{};

        if (::if_indextoname(static_cast<unsigned int>(interfaceInfo->ifi_index),
                                        interfaceName.data()) == nullptr) {
            throw std::runtime_error("Failed to resolve interface name");
        }

        std::cout << "Interface Name : " << interfaceName.data() << '\n';

        const bool isAdminUp = interfaceInfo->ifi_flags & IFF_RUNNING;
        const bool isRunning = interfaceInfo->ifi_flags & IFF_UP;

        std::cout << "Admin UP: " << std::boolalpha << isAdminUp << '\n';
        std::cout << "Running: " << isRunning << '\n';
    }
    else if (header->nlmsg_type == RTM_DELLINK) {
        std::cout << "RTM_DELLINK received\n";
    }
}
