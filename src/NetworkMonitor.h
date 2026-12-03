#ifndef MINI_NAD_CLION_NETWORMONITOR_H
#define MINI_NAD_CLION_NETWORMONITOR_H

#include "FileDescriptor.h"

class NetworkMonitor {
public:
    NetworkMonitor();
    void waitForEvent() const;
private:
    FileDescriptor socket_;

};
#endif