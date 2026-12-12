// SPDX-License-Identifier: GPL-3.0-or-later
#include "Devices.h"

#include "audio/AudioEngine.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

#ifdef Q_OS_WIN
#include <QSettings>

#include <windows.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <mmdeviceapi.h>
#include <devicetopology.h>

#include <vector>

#ifndef CM_DRP_LOCATION_PATHS
#define CM_DRP_LOCATION_PATHS 0x00000024
#endif
#endif

#ifdef Q_OS_WIN

namespace {

// Ports device setup class {4D36E978-E325-11CE-BFC1-08002BE10318}
const GUID kClassPorts = {0x4d36e978, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};
const GUID kClsidMMDeviceEnumerator = {0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
const GUID kIidIMMDeviceEnumerator = {0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
const GUID kIidIDeviceTopology = {0x2a07407e, 0x6497, 0x4a18, {0x97, 0x87, 0x32, 0xf7, 0x9b, 0xd0, 0xd9, 0x8f}};
const GUID kIidIPart = {0xae2de0e4, 0x5bca, 0x4f2d, {0xaa, 0x46, 0x5d, 0x13, 0xf8, 0xfd, 0xb3, 0xa9}};

template <typename T>
struct ComPtr {
    T* p = nullptr;
    ~ComPtr()
    {
        if (p)
            p->Release();
    }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

struct PortEntry {
    QString name;    // COM3
    QString label;   // friendly name
    DEVINST inst = 0;
};

int comNumber(const QString& name)
{
    return name.mid(3).toInt();
}

std::vector<PortEntry> enumeratePorts()
{
    std::vector<PortEntry> out;
    HDEVINFO set = SetupDiGetClassDevsW(&kClassPorts, nullptr, nullptr, DIGCF_PRESENT);
    if (set != INVALID_HANDLE_VALUE) {
        SP_DEVINFO_DATA data{};
        data.cbSize = sizeof data;
        for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &data); ++i) {
            HKEY key = SetupDiOpenDevRegKey(set, &data, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
            if (key == INVALID_HANDLE_VALUE)
                continue;
            wchar_t name[64] = {};
            DWORD size = sizeof(name) - sizeof(wchar_t);
            DWORD type = 0;
            const bool ok = RegQueryValueExW(key, L"PortName", nullptr, &type, reinterpret_cast<BYTE*>(name), &size) ==
                                ERROR_SUCCESS && type == REG_SZ;
            RegCloseKey(key);
            if (!ok)
                continue;
            PortEntry e;
            e.name = QString::fromWCharArray(name).toUpper();
            if (!e.name.startsWith("COM"))
                continue;   // LPT1 and the like
            wchar_t friendly[256] = {};
            if (SetupDiGetDeviceRegistryPropertyW(set, &data, SPDRP_FRIENDLYNAME, nullptr, reinterpret_cast<BYTE*>(friendly),
                                                  sizeof(friendly) - sizeof(wchar_t), nullptr))
                e.label = QString::fromWCharArray(friendly);
            e.inst = data.DevInst;
            out.push_back(e);
        }
        SetupDiDestroyDeviceInfoList(set);
    }
    // Ports outside the Ports class (virtual pairs, some Bluetooth stacks) are still in SERIALCOMM.
    QSettings comm(QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DEVICEMAP\\SERIALCOMM"), QSettings::NativeFormat);
    for (const QString& k : comm.allKeys()) {
        const QString name = comm.value(k).toString().toUpper();
        if (name.startsWith("COM") &&
            std::none_of(out.begin(), out.end(), [&](const PortEntry& e) { return e.name == name; }))
            out.push_back({name, QString(), 0});
    }
    std::sort(out.begin(), out.end(), [](const PortEntry& a, const PortEntry& b) { return comNumber(a.name) < comNumber(b.name); });
    return out;
}

QStringList locationPaths(DEVINST inst)
{
    ULONG type = 0, size = 0;
    if (CM_Get_DevNode_Registry_PropertyW(inst, CM_DRP_LOCATION_PATHS, &type, nullptr, &size, 0) != CR_BUFFER_SMALL ||
        size == 0)
        return {};
    std::vector<wchar_t> buf(size / sizeof(wchar_t) + 2, 0);
    if (CM_Get_DevNode_Registry_PropertyW(inst, CM_DRP_LOCATION_PATHS, &type, buf.data(), &size, 0) != CR_SUCCESS)
        return {};
    QStringList out;   // REG_MULTI_SZ
    for (const wchar_t* p = buf.data(); *p; p += wcslen(p) + 1)
        out << QString::fromWCharArray(p);
    return out;
}

// The location of the nearest USB device at or above a device node (the COM port
// itself has none; its USB interface or the composite device has).
ft8::UsbLocation usbLocationOfNode(DEVINST inst)
{
    for (int depth = 0; inst && depth < 8; ++depth) {
        for (const QString& path : locationPaths(inst)) {
            const auto loc = ft8::usbLocationFromWindowsPath(path.toUpper().toStdString());
            if (loc.valid())
                return loc;
        }
        DEVINST parent = 0;
        if (CM_Get_Parent(&parent, inst, 0) != CR_SUCCESS)
            break;
        inst = parent;
    }
    return {};
}

ft8::UsbLocation usbLocationOfInstanceId(const QString& id)
{
    DEVINST inst = 0;
    std::wstring w = id.toStdWString();
    if (CM_Locate_DevNodeW(&inst, w.data(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS)
        return {};
    return usbLocationOfNode(inst);
}

// IPart::GetTopologyObject is misspelt GetTopologyObjects in MinGW-w64's devicetopology.h.
#ifdef __MINGW32__
HRESULT getTopologyObject(IPart* part, IDeviceTopology** out) { return part->GetTopologyObjects(out); }
#else
HRESULT getTopologyObject(IPart* part, IDeviceTopology** out) { return part->GetTopologyObject(out); }
#endif

// The adapter behind a WASAPI endpoint, through its device topology:
// "{2}.\\?\usb#vid_0d8c&pid_0012&mi_00#6&2b1d9d8a&0&0000#{6994ad04-...}\global"
// -> instance id "usb\vid_0d8c&pid_0012&mi_00\6&2b1d9d8a&0&0000".
QString adapterInstanceId(const QString& endpointId)
{
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    QString result;
    {
        ComPtr<IMMDeviceEnumerator> en;
        ComPtr<IMMDevice> dev;
        ComPtr<IDeviceTopology> topo;
        ComPtr<IConnector> conn;
        ComPtr<IConnector> to;
        ComPtr<IPart> part;
        ComPtr<IDeviceTopology> adapter;
        LPWSTR devId = nullptr;
        const std::wstring id = endpointId.toStdWString();
        if (SUCCEEDED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL, kIidIMMDeviceEnumerator,
                                       reinterpret_cast<void**>(&en))) &&
            SUCCEEDED(en->GetDevice(id.c_str(), &dev)) &&
            SUCCEEDED(dev->Activate(kIidIDeviceTopology, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&topo))) &&
            SUCCEEDED(topo->GetConnector(0, &conn)) && SUCCEEDED(conn->GetConnectedTo(&to)) &&
            SUCCEEDED(to->QueryInterface(kIidIPart, reinterpret_cast<void**>(&part))) &&
            SUCCEEDED(getTopologyObject(part.p, &adapter)) && SUCCEEDED(adapter->GetDeviceId(&devId)) && devId) {
            const QString s = QString::fromWCharArray(devId);
            CoTaskMemFree(devId);
            const int at = s.indexOf(QLatin1String("\\\\?\\"));
            if (at >= 0) {
                const QStringList parts = s.mid(at + 4).split('#');
                if (parts.size() >= 3)
                    result = parts[0] + '\\' + parts[1] + '\\' + parts[2];
            }
        }
    }
    if (SUCCEEDED(init))
        CoUninitialize();
    return result;
}

} // namespace

QVector<SerialPortInfo> listSerialPorts()
{
    QVector<SerialPortInfo> out;
    for (const PortEntry& e : enumeratePorts()) {
        QString label = e.label.isEmpty() ? e.name : e.label;
        if (!label.contains(e.name))
            label += QString("  (%1)").arg(e.name);
        out.push_back({e.name, e.name, label});
    }
    return out;
}

ft8::UsbLocation usbLocationOfSerialPort(const QString& port)
{
    QString name = port.trimmed().toUpper();
    if (name.startsWith(QLatin1String("\\\\.\\")))
        name = name.mid(4);
    for (const PortEntry& e : enumeratePorts())
        if (e.name == name && e.inst)
            return usbLocationOfNode(e.inst);
    return {};
}

ft8::UsbLocation usbLocationOfAudioDevice(const AudioDevice& device)
{
    if (device.name.isEmpty())
        return {};
    const QString adapter = adapterInstanceId(device.name);
    return adapter.isEmpty() ? ft8::UsbLocation{} : usbLocationOfInstanceId(adapter);
}

#else // Linux

QVector<SerialPortInfo> listSerialPorts()
{
    QVector<SerialPortInfo> out;
    QDir byId("/dev/serial/by-id");
    for (const QFileInfo& fi : byId.entryInfoList(QDir::System | QDir::Files | QDir::NoDotAndDotDot)) {
        SerialPortInfo p;
        p.stablePath = fi.absoluteFilePath();
        p.devicePath = fi.symLinkTarget();
        QString label = fi.fileName();
        label.remove(QRegularExpression("^usb-"));
        p.label = QString("%1  (%2)").arg(label, QFileInfo(p.devicePath).fileName());
        out.push_back(p);
    }
    // Ports without a by-id entry (built-in UARTs, Bluetooth, ...)
    QDir dev("/dev");
    for (const QFileInfo& fi : dev.entryInfoList({"ttyUSB*", "ttyACM*", "ttyS[0-3]", "rfcomm*"}, QDir::System)) {
        const QString path = fi.absoluteFilePath();
        const bool covered = std::any_of(out.begin(), out.end(), [&](const SerialPortInfo& p) { return p.devicePath == path; });
        if (!covered)
            out.push_back({path, path, path});
    }
    return out;
}

ft8::UsbLocation usbLocationOfSerialPort(const QString& port)
{
    // /dev/serial/by-id/... -> /dev/ttyUSB0 -> /sys/class/tty/ttyUSB0/device -> real sysfs path
    const QString dev = QFileInfo(port).canonicalFilePath();
    if (dev.isEmpty())
        return {};
    const QString sys = QFileInfo("/sys/class/tty/" + QFileInfo(dev).fileName() + "/device").canonicalFilePath();
    return ft8::usbLocationFromSysfs(sys.toStdString());
}

ft8::UsbLocation usbLocationOfAudioDevice(const AudioDevice& device)
{
    if (device.alsaCard < 0)
        return {};
    const QString sys = QFileInfo(QString("/sys/class/sound/card%1/device").arg(device.alsaCard)).canonicalFilePath();
    return ft8::usbLocationFromSysfs(sys.toStdString());
}

#endif
