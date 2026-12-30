// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radeon_drm_provider.h"
#include "provider_factory.h"
#include "ddlog.h"

#include <QDir>
#include <QFile>
#include <QTextStream>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

using namespace DDLog;

namespace core {
namespace system {

#ifdef ENABLE_AUTO_UNIT_TEST
static const char *kSysfsRoot = "/tmp/sys";
#else
static const char *kSysfsRoot = "/sys";
#endif

namespace {

// Structs and ioctl numbers come from the kernel uapi (drm/radeon_drm.h)
struct RadeonGemInfo {
    quint64 gartSize;
    quint64 vramSize;
    quint64 vramVisible;
};

struct RadeonInfo {
    quint32 request;
    quint32 pad;
    quint64 value;
};

constexpr int kDrmIoctlBase = 'd';
constexpr int kDrmCommandBase = 0x40;
constexpr int kRadeonGemInfo = 0x1c;
constexpr int kRadeonInfo = 0x27;
constexpr unsigned long kIoctlRadeonGemInfo =
        _IOWR(kDrmIoctlBase, kDrmCommandBase + kRadeonGemInfo, struct RadeonGemInfo);
constexpr unsigned long kIoctlRadeonInfo =
        _IOWR(kDrmIoctlBase, kDrmCommandBase + kRadeonInfo, struct RadeonInfo);

// RADEON_INFO requests
constexpr quint32 kInfoVramUsage = 0x1e;
constexpr quint32 kInfoCurrentGpuTemp = 0x21;
constexpr quint32 kInfoCurrentGpuSclk = 0x22;
constexpr quint32 kInfoCurrentGpuMclk = 0x23;
constexpr quint32 kInfoReadReg = 0x24;

// GRBM_STATUS register and the busy bits used to estimate GPU utilization,
// following the same heuristic as nvtop (radeontop style register sampling)
constexpr quint32 kGrbmStatus = 0x8010;
constexpr quint32 kGuiActive = 1u << 31;
constexpr quint32 kCbBusy = 1u << 30;
constexpr quint32 kCpBusy = 1u << 29;
constexpr quint32 kDbBusy = 1u << 26;
constexpr quint32 kPaBusy = 1u << 25;
constexpr quint32 kScBusy = 1u << 24;
constexpr quint32 kSiCikBciBusy = 1u << 23;
constexpr quint32 kSpiBusy = 1u << 22;
constexpr quint32 kEvergreenNiShBusy = 1u << 21;
constexpr quint32 kCikWdBusy = 1u << 21;
constexpr quint32 kSxBusy = 1u << 20;
constexpr quint32 kNiSiCikIaBusy = 1u << 19;
constexpr quint32 kNiSiCikIaBusyNoDma = 1u << 18;
constexpr quint32 kVgtBusy = 1u << 17;
constexpr quint32 kEvergreenNiVgtBusyNoDma = 1u << 16;
constexpr quint32 kCikWdBusyNoDma = 1u << 16;
constexpr quint32 kNiSiCikGdsBusy = 1u << 15;
constexpr quint32 kTaBusy = 1u << 14;
constexpr quint32 kEvergreenNiSiGrbmEeBusy = 1u << 10;

// Chipset family ordering matches libdrm's r600_pci_ids.h table
enum RadeonChipsetFamily {
    UNKNOWN = 0,
    R600, RV610, RV620, RV630, RV635, RV670,
    RV710, RV730, RV740, RV770,
    RS780, RS880,
    CEDAR, REDWOOD, JUNIPER, CYPRESS, HEMLOCK,
    PALM, SUMO, SUMO2,
    CAYMAN, BARTS, TURKS, CAICOS,
    ARUBA,
    TAHITI, PITCAIRN, VERDE, OLAND, HAINAN,
    BONAIRE, KABINI, MULLINS, KAVERI, HAWAII,
};

RadeonChipsetFamily chipsetFamily(quint16 deviceId)
{
    switch (deviceId) {
#define CHIPSET(id, name, family) \
    case id: return family;
#include <libdrm/r600_pci_ids.h>
#undef CHIPSET
    default:
        return UNKNOWN;
    }
}

// Busy bits that are meaningful for the given chipset family
quint32 wantedGrbmBits(RadeonChipsetFamily family)
{
    quint32 wanted = kGuiActive | kSpiBusy | kSxBusy | kDbBusy | kCbBusy;

    if (family >= RV770)
        wanted |= kTaBusy;

    if (family >= CEDAR) {
        wanted |= kEvergreenNiSiGrbmEeBusy;
        wanted |= kEvergreenNiShBusy;
        wanted |= kEvergreenNiVgtBusyNoDma;
    }

    if (family >= CAYMAN) {
        wanted |= kNiSiCikGdsBusy;
        wanted |= kNiSiCikIaBusyNoDma;
        wanted |= kNiSiCikIaBusy;
    }

    if (family >= TAHITI)
        wanted |= kSiCikBciBusy;

    if (family >= BONAIRE) {
        wanted |= kCikWdBusyNoDma;
        wanted |= kCikWdBusy;
    }

    return wanted;
}

} // namespace

QString RadeonDrmProvider::sysfsRoot()
{
    return QString::fromLatin1(kSysfsRoot);
}

RadeonDrmProvider::RadeonDrmProvider()
{
    // VRAM size is static: probe once instead of rescanning every second
    discoverDevices();
}

QStringList RadeonDrmProvider::discoverDevices()
{
    m_devices.clear();
    const QString pciPath = sysfsRoot() + "/bus/pci/devices";
    QDir pciDir(pciPath);
    if (!pciDir.exists()) {
        m_available = false;
        return m_devices;
    }

    const QStringList bdfs = pciDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &bdf : bdfs) {
        // Only devices with a render node can be queried via ioctl
        QDir drmDir(pciPath + "/" + bdf + "/drm");
        if (!drmDir.exists())
            continue;
        const QStringList entries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &entry : entries) {
            if (entry.startsWith("renderD")) {
                m_devices.append(bdf);
                break;
            }
        }
    }
    m_available = !m_devices.isEmpty();
    return m_devices;
}

bool RadeonDrmProvider::isAvailable()
{
    return m_available;
}

bool RadeonDrmProvider::match(const QString &deviceId)
{
    return m_devices.contains(deviceId);
}

QString RadeonDrmProvider::renderNodePath(const QString &deviceId) const
{
    const QString drmPath = sysfsRoot() + "/bus/pci/devices/" + deviceId + "/drm";
    QDir drmDir(drmPath);
    if (!drmDir.exists())
        return {};

    const QStringList entries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        if (entry.startsWith("renderD"))
            return QStringLiteral("/dev/dri/") + entry;
    }
    return {};
}

bool RadeonDrmProvider::radeonInfo(int fd, quint32 request, quint32 *value) const
{
    RadeonInfo info {};
    info.request = request;
    info.value = reinterpret_cast<quint64>(value);
    return ::ioctl(fd, kIoctlRadeonInfo, &info) == 0;
}

quint16 RadeonDrmProvider::pciDeviceId(const QString &deviceId) const
{
    QFile file(sysfsRoot() + "/bus/pci/devices/" + deviceId + "/device");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0;
    const QString text = QTextStream(&file).readAll().trimmed();
    bool ok = false;
    const uint value = text.toUInt(&ok, 16);
    return ok ? static_cast<quint16>(value) : 0;
}

DeviceStat RadeonDrmProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;

    const QString node = renderNodePath(deviceId);
    if (node.isEmpty()) {
        stat.valid = true;
        return stat;
    }

    // Use the render node: /dev/dri/cardN needs DRM master, which regular users lack
    const int fd = ::open(node.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        stat.valid = true;
        return stat;
    }

    RadeonGemInfo gem {};
    if (::ioctl(fd, kIoctlRadeonGemInfo, &gem) == 0 && gem.vramSize > 0) {
        stat.memTotal = static_cast<qint64>(gem.vramSize);
        stat.caps |= CapMemTotal;
    }

    quint32 vramUsed = 0;
    if (radeonInfo(fd, kInfoVramUsage, &vramUsed) && vramUsed > 0) {
        stat.memUsed = static_cast<qint64>(vramUsed);
        stat.caps |= CapMemUsed;
        if (!DeviceStat::isNaN(stat.memTotal) && stat.memTotal > 0) {
            stat.memUsage = static_cast<int>(stat.memUsed * 100 / stat.memTotal);
            stat.memAvailable = stat.memTotal - stat.memUsed;
            stat.caps |= CapMemUsage | CapMemAvailable;
        }
    }

    quint32 tempMilli = 0;
    if (radeonInfo(fd, kInfoCurrentGpuTemp, &tempMilli) && tempMilli > 0) {
        stat.temperature = tempMilli / 1000.0;
        stat.caps |= CapTemperature;
    }

    quint32 sclk = 0;
    if (radeonInfo(fd, kInfoCurrentGpuSclk, &sclk) && sclk > 0) {
        stat.coreFrequency = static_cast<int>(sclk);
        stat.caps |= CapCoreFreq;
    }

    quint32 mclk = 0;
    if (radeonInfo(fd, kInfoCurrentGpuMclk, &mclk) && mclk > 0) {
        stat.memFrequency = static_cast<int>(mclk);
        stat.caps |= CapMemFreq;
    }

    // GPU utilization from the GRBM_STATUS busy bits (same heuristic as nvtop)
    quint32 grbm = kGrbmStatus;
    if (radeonInfo(fd, kInfoReadReg, &grbm)) {
        const quint32 wanted = wantedGrbmBits(chipsetFamily(pciDeviceId(deviceId)));
        const int wantedBits = __builtin_popcount(wanted);
        if (wantedBits > 0) {
            const int busyBits = __builtin_popcount(grbm & wanted);
            stat.utilization = busyBits * 100 / wantedBits;
            stat.caps |= CapUtilization;
        }
    }

    ::close(fd);
    stat.valid = true;
    return stat;
}

MetricCaps RadeonDrmProvider::capabilities(const QString &deviceId)
{
    return collect(deviceId).caps;
}

} // namespace system
} // namespace core

REGISTER_DEVICE_PROVIDER(RadeonDrmProvider, 40);
