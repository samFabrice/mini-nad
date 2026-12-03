#include "NetlinkParser.h"

#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <array>
#include <utility>

std::vector<LinkEvent> NetlinkParser::parse(const std::uint8_t *data, std::size_t size) {
    if (data == nullptr) {
        throw std::invalid_argument("NetlinkParser: data is null");
    }
    if (size < sizeof(nlmsghdr)) {
        throw std::runtime_error("NetlinkParser : buffer too small for nlmsghdr");
    }

    auto *header  = reinterpret_cast<const nlmsghdr*>(data);
    std::size_t remaining = size;
    std::vector<LinkEvent> events {};

    while (NLMSG_OK(header, remaining)) {
        switch (header->nlmsg_type) {
            case RTM_NEWLINK:
            case RTM_DELLINK: {
                if (header->nlmsg_len < NLMSG_LENGTH(sizeof(ifinfomsg))) {
                    throw  std::runtime_error(
                                "NetlinkParser : Invalid link messag length"
                                              );
                }
                const auto *linkInfo = static_cast<const ifinfomsg *>(NLMSG_DATA(header));
                LinkEvent event{};
                event.type = (header->nlmsg_type ==RTM_NEWLINK) ? LinkEventType::Changed : LinkEventType::Removed;
                event.ifIndex = linkInfo->ifi_index;
                const bool isAdminUp = (linkInfo->ifi_flags & IFF_UP) != 0;
                const bool isRunning =(linkInfo->ifi_flags & IFF_RUNNING) !=0;
                event.adminUp = isAdminUp;
                event.running = isRunning;
                /*
                 * Attributes begin immediately after ifinfomsg.
                 *
                 * Examples:
                 *
                 * IFLA_IFNAME      -> "wlan0"
                 * IFLA_MTU         -> MTU
                 * IFLA_OPERSTATE   -> operational state
                 * IFLA_CARRIER     -> carrier state
                 */
                auto attributeLength = static_cast<int>(IFLA_PAYLOAD(header));
                auto *attribute = IFLA_RTA(linkInfo);

                while (RTA_OK(attribute, attributeLength)) {
                    switch (attribute->rta_type) {
                        case IFLA_IFNAME: {
                            event.interfaceName = static_cast<const char *>(RTA_DATA(attribute));
                            break;
                        }

                        default: {
                            break;
                        }
                    }
                    attribute = RTA_NEXT(attribute, attributeLength);
                }
                events.push_back(std::move(event));
                break;
            }
            case NLMSG_ERROR : {
                throw std::runtime_error("NetlinkParser: NLMSG_ERROR received");
            }
            case NLMSG_DONE: {
                return events;
            }
            default:{
                break;
            }

        }
        header = NLMSG_NEXT(header, remaining);
    }

    return events;
}
