#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <stdexcept>
#include <array>
#include <iostream>

#include "NetworkMonitor.h"
#include "net/if.h"

NetworkMonitor::NetworkMonitor() : socket_(::socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE)){
    if (!socket_.valid()) {
        throw std::runtime_error("Failed to create NETLINK socket");
    }

    sockaddr_nl address{};
    address.nl_family = AF_NETLINK;
    address.nl_groups = RTMGRP_LINK;

    if (::bind(socket_.get(), reinterpret_cast<sockaddr*>(&address),sizeof(address)) < 0) {
        throw std::runtime_error("Failed to bind to NETLINK socket");
    }
}


void NetworkMonitor::waitForEvent() const {
    std::array<char, 8192> buffer{};
    const auto bytesRcv = ::recv(socket_.get(), buffer.data(), buffer.size(), 0);
    if (bytesRcv < 0) {
        throw std::runtime_error("Failed to receive netlink event ");
    }

    auto *header  = reinterpret_cast<nlmsghdr*>(buffer.data());

    if (header ->nlmsg_type == RTM_NEWLINK ) {
        const auto * linkInfo  = static_cast<ifinfomsg*>(NLMSG_DATA(header));
        std::array<char, IF_NAMESIZE> interfaceName{};

        if (::if_indextoname(static_cast<unsigned int>(linkInfo->ifi_index), interfaceName.data()) == nullptr) {
            throw std::runtime_error("Failed to resolve network interface name");
        }
        const bool isAdminUp = (linkInfo->ifi_flags & IFF_UP) != 0;
        const bool isRunning =(linkInfo->ifi_flags & IFF_RUNNING) !=0;
        std::cout << "Link event received\n"
              << "  Interface : " << interfaceName.data() << '\n'
              << "  Index     : " << linkInfo->ifi_index << '\n'
              << "  Admin UP  : " << std::boolalpha << isAdminUp << '\n'
              << "  Running   : " << std::boolalpha << isRunning << '\n';
    }
    else if (header ->nlmsg_type == RTM_DELLINK ) {

    }
}
