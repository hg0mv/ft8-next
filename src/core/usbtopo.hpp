// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - USB topology helpers: tell whether two devices (a CAT serial
// port and a sound card) sit behind the same USB hub, as they do inside
// radios with a built-in USB codec or on a shared interface box.
#pragma once

#include <string>
#include <vector>

namespace ft8 {

struct UsbLocation {
    int bus = -1;
    std::vector<int> ports;   // "1-2.3.1" -> bus 1, ports {2, 3, 1}
    bool valid() const { return bus >= 0 && !ports.empty(); }
};

// Parse the USB device location out of a resolved sysfs path such as
// /sys/devices/pci0000:00/0000:00:14.0/usb1/1-2/1-2.3/1-2.3:1.0/ttyUSB0.
UsbLocation usbLocationFromSysfs(const std::string& path);

// Parse a Windows device location path (DEVPKEY_Device_LocationPaths) such as
// PCIROOT(0)#PCI(1400)#USBROOT(0)#USB(2)#USB(3)#USBMI(0). The bus is a number
// derived from the host controller part, so it is only comparable between
// paths parsed in the same run.
UsbLocation usbLocationFromWindowsPath(const std::string& path);

// Number of hub levels two devices share below the root hub: 0 means they
// only meet at the computer's own port, -1 that they are on different buses.
// Devices on the same external or built-in hub give >= 1.
int sharedHubDepth(const UsbLocation& a, const UsbLocation& b);

} // namespace ft8
