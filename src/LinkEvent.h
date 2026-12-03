#ifndef MINI_NAD_CLION_LINKEVENT_H
#define MINI_NAD_CLION_LINKEVENT_H

#include <string>

enum class LinkEventType {
    Changed,
    Removed
};

struct LinkEvent{
    LinkEventType type;
    int ifIndex;
    std::string interfaceName;
    bool adminUp;
    bool running;
};



#endif

