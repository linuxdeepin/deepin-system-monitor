// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sysfs_npu_provider.h"
#include "provider_factory.h"
#include "ddlog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

using namespace DDLog;

namespace core {
namespace system {

#ifdef ENABLE_AUTO_UNIT_TEST
static const char *kSysfsRoot = "/tmp/sys";
#else
static const char *kSysfsRoot = "/sys";
#endif

QString SysfsNpuProvider::sysfsRoot()
{
    return QString::fromLatin1(kSysfsRoot);
}

SysfsNpuProvider::SysfsNpuProvider()
{
    probeDevices();
}

void SysfsNpuProvider::probeDevices()
{
    m_devices.clear();
    QString pciPath = sysfsRoot() + "/bus/pci/devices";
    QDir pciDir(pciPath);
    if (!pciDir.exists()) {
        m_available = false;
        return;
    }
    QStringList bdfs = pciDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &bdf : bdfs) {
        QString npuInfoPath = pciPath + "/" + bdf + "/npuinfo/npu_info_version";
        QFile f(npuInfoPath);
        if (f.exists() && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_devices.append(bdf);
            f.close();
        }
    }
    m_available = !m_devices.isEmpty();
}

bool SysfsNpuProvider::isAvailable()
{
    return m_available;
}

QStringList SysfsNpuProvider::discoverDevices()
{
    probeDevices();
    return m_devices;
}

bool SysfsNpuProvider::match(const QString &deviceId)
{
    return m_devices.contains(deviceId);
}

MetricCaps SysfsNpuProvider::capabilities(const QString &deviceId)
{
    Q_UNUSED(deviceId)
    MetricCaps caps;
    caps |= CapUtilization;
    caps |= CapMemUsage;
    caps |= CapMemTotal;
    caps |= CapMemUsed;
    caps |= CapMemAvailable;
    caps |= CapCoreFreq;
    caps |= CapPcieLink;
    caps |= CapPower;
    return caps;
}

QString SysfsNpuProvider::readSysfsFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QTextStream(&f).readAll().trimmed();
}

qint64 SysfsNpuProvider::readSysfsInt(const QString &path) const
{
    QString val = readSysfsFile(path);
    bool ok = false;
    qint64 result = val.toLongLong(&ok);
    return ok ? result : DeviceStat::NaN_INT64;
}

DeviceStat SysfsNpuProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;

    QString base = sysfsRoot() + "/bus/pci/devices/" + deviceId + "/npuinfo";

    stat.vendorName = readSysfsFile(base + "/vendor_name");
    stat.productName = readSysfsFile(base + "/product_name");

    qint64 usageVal = readSysfsInt(base + "/npu_usage");
    if (!DeviceStat::isNaN(usageVal)) {
        stat.utilization = static_cast<int>(usageVal / 100);
    }

    qint64 memUsageVal = readSysfsInt(base + "/memory_usage");
    if (!DeviceStat::isNaN(memUsageVal)) {
        stat.memUsage = static_cast<int>(memUsageVal / 100);
    }

    stat.memUsed = readSysfsInt(base + "/memory_used");
    stat.memAvailable = readSysfsInt(base + "/memory_available");
    stat.memTotal = readSysfsInt(base + "/memory_physical_size");

    qint64 freqVal = readSysfsInt(base + "/npu_realtime_frequency");
    if (!DeviceStat::isNaN(freqVal)) {
        stat.coreFrequency = static_cast<int>(freqVal / 1000000);
    }

    QString memType = readSysfsFile(base + "/memory_type");
    if (!memType.isEmpty())
        stat.extras["memory_type"] = memType;

    qint64 memBw = readSysfsInt(base + "/memory_bandwidth");
    if (!DeviceStat::isNaN(memBw))
        stat.extras["memory_bandwidth"] = memBw;

    QString linkSpeed = readSysfsFile(sysfsRoot() + "/bus/pci/devices/" + deviceId + "/current_link_speed");
    QString linkWidth = readSysfsFile(sysfsRoot() + "/bus/pci/devices/" + deviceId + "/current_link_width");
    if (!linkSpeed.isEmpty())
        stat.linkSpeed = linkSpeed;
    if (!linkWidth.isEmpty())
        stat.linkWidth = linkWidth;

    QString hwmonBase = sysfsRoot() + "/bus/pci/devices/" + deviceId + "/hwmon";
    QDir hwmonDir(hwmonBase);
    if (hwmonDir.exists()) {
        QStringList hwmonEntries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &hwmonX : hwmonEntries) {
            QString hwmonPath = hwmonBase + "/" + hwmonX;
            for (int i = 1; i <= 10; ++i) {
                QString powerFile = hwmonPath + QString("/power%1_input").arg(i);
                if (QFile::exists(powerFile)) {
                    qint64 powerVal = readSysfsInt(powerFile);
                    if (!DeviceStat::isNaN(powerVal)) {
                        stat.power = powerVal;
                    }
                    break;
                }
            }
        }
    }

    stat.caps = capabilities(deviceId);

    if (DeviceStat::isNaN(usageVal) || usageVal == -2 || usageVal == -3
        || DeviceStat::isNaN(memUsageVal) || memUsageVal == -2 || memUsageVal == -3) {
        stat.valid = false;
    } else {
        stat.valid = true;
    }

    return stat;
}

} // namespace system
} // namespace core

REGISTER_DEVICE_PROVIDER(SysfsNpuProvider, 50);
