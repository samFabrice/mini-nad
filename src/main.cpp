#include <iostream>
#include <NetworkInterface.h>
#include <NetworkMonitor.h>

int main() {
    try {
        const NetworkInterface itf("wlan0");

        std::cout << "Interface name : " << itf.name() << std::endl;

        std::string state = itf.operState();

        std::cout << "Interface " << itf.name() << " is " << state << std::endl;

        NetworkMonitor monitor;
        std::cout << "NetworkMonitor started\n";
        std::cout << "Wait for network event ... \n";

        monitor.waitForEvent();

        std::cout << "Network event received\n";
    }
    catch (const std::exception& e) {
        std::cerr << "mini-nad error" \
                  << e.what() \
                  << "\n";

        return 1;
    }
    return 0;
}