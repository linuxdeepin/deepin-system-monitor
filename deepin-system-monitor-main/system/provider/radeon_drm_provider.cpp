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

// Struct and ioctl number come from the kernel uapi (drm/radeon_drm.h); defined locally to avoid a libdrm build dependency
struct RadeonGemInfo {
    quint64 gartSize;
    quint64 vramSize;
    quint64 vramVisible;
};

constexpr int kDrmIoctlBase = 'd';
constexpr int kDrmCommandBase = 0x40;
constexpr int kRadeonGemInfo = 0x1c;
constexpr unsigned long kIoctlRadeonGemInfo =
        _IOWR(kDrmIoctlBase, kDrmCommandBase + kRadeonGemInfo, struct RadeonGemInfo);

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

qint64 RadeonDrmProvider::readVramSize(const QString &deviceId) const
{
    const QString drmPath = sysfsRoot() + "/bus/pci/devices/" + deviceId + "/drm";
    QDir drmDir(drmPath);
    if (!drmDir.exists())
        return DeviceStat::NaN_INT64;

    const QStringList entries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        if (!entry.startsWith("renderD"))
            continue;
        // Use the render node: /dev/dri/cardN needs DRM master, which regular users lack
        const QByteArray devPath = QStringLiteral("/dev/dri/").append(entry).toLocal8Bit();
        const int fd = ::open(devPath.constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;

        RadeonGemInfo info {};
        const int ret = ::ioctl(fd, kIoctlRadeonGemInfo, &info);
        ::close(fd);
        if (ret == 0 && info.vramSize > 0)
            return static_cast<qint64>(info.vramSize);
    }
    return DeviceStat::NaN_INT64;
}

MetricCaps RadeonDrmProvider::capabilities(const QString &deviceId)
{
    return collect(deviceId).caps;
}

DeviceStat RadeonDrmProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;

    const qint64 vram = readVramSize(deviceId);
    if (!DeviceStat::isNaN(vram) && vram > 0) {
        stat.memTotal = vram;
        stat.caps |= CapMemTotal;
    }
    stat.valid = true;
    return stat;
}

} // namespace system
} // namespace core

REGISTER_DEVICE_PROVIDER(RadeonDrmProvider, 40);
