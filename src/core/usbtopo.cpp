// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/usbtopo.hpp"

#include <cctype>
#include <functional>
#include <sstream>

namespace ft8 {

static bool parseDeviceComponent(const std::string& c, UsbLocation& out)
{
    // "<bus>-<port>[.<port>...]" with no interface suffix (":1.0").
    const auto dash = c.find('-');
    if (dash == std::string::npos || dash == 0 || c.find(':') != std::string::npos)
        return false;
    for (size_t i = 0; i < dash; ++i)
        if (!std::isdigit(static_cast<unsigned char>(c[i])))
            return false;
    UsbLocation loc;
    loc.bus = std::stoi(c.substr(0, dash));
    std::stringstream ss(c.substr(dash + 1));
    std::string p;
    while (std::getline(ss, p, '.')) {
        if (p.empty())
            return false;
        for (char ch : p)
            if (!std::isdigit(static_cast<unsigned char>(ch)))
                return false;
        loc.ports.push_back(std::stoi(p));
    }
    if (loc.ports.empty())
        return false;
    out = loc;
    return true;
}

UsbLocation usbLocationFromSysfs(const std::string& path)
{
    // The last USB device component on the path is the device itself.
    UsbLocation best;
    std::stringstream ss(path);
    std::string comp;
    while (std::getline(ss, comp, '/')) {
        UsbLocation l;
        if (parseDeviceComponent(comp, l))
            best = l;
    }
    return best;
}

UsbLocation usbLocationFromWindowsPath(const std::string& path)
{
    UsbLocation loc;
    std::string controller;   // everything up to and including USBROOT(n)
    std::stringstream ss(path);
    std::string comp;
    bool inUsb = false;
    while (std::getline(ss, comp, '#')) {
        if (!inUsb) {
            controller += comp + "#";
            if (comp.rfind("USBROOT(", 0) == 0)
                inUsb = true;
            continue;
        }
        if (comp.rfind("USB(", 0) != 0 || comp.size() < 6 || comp.back() != ')')
            break;   // USBMI(n): an interface of the device, the location is complete
        const std::string num = comp.substr(4, comp.size() - 5);
        if (num.empty() || num.size() > 4)
            return {};
        for (char ch : num)
            if (!std::isdigit(static_cast<unsigned char>(ch)))
                return {};
        loc.ports.push_back(std::stoi(num));
    }
    if (!inUsb || loc.ports.empty())
        return {};
    loc.bus = static_cast<int>(std::hash<std::string>{}(controller) & 0x7fffffff);
    return loc;
}

int sharedHubDepth(const UsbLocation& a, const UsbLocation& b)
{
    if (!a.valid() || !b.valid() || a.bus != b.bus)
        return -1;
    // The hub a device hangs off is its port chain minus the last port.
    // Count how many hub levels below the root the two parents share.
    const size_t na = a.ports.size() - 1, nb = b.ports.size() - 1;
    size_t k = 0;
    while (k < na && k < nb && a.ports[k] == b.ports[k])
        ++k;
    // Same physical device (composite: serial + audio interfaces) counts as
    // the deepest possible match.
    if (a.ports == b.ports)
        return static_cast<int>(a.ports.size());
    return static_cast<int>(k);
}

} // namespace ft8
