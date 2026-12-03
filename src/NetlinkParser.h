#ifndef MINI_NAD_CLION_NETLINKPARSER_H
#define MINI_NAD_CLION_NETLINKPARSER_H

#include <stdint.h>
#include <vector>

#include "LinkEvent.h"

class NetlinkParser {
public:
    static std::vector<LinkEvent> parse(const std::uint8_t *data, std::size_t size);
};
#endif
