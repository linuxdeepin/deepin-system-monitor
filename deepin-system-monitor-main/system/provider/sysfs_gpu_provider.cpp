// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sysfs_gpu_provider.h"
#include "system/hwmon_reader.h"
#include "ddlog.h"

#include <QDir>
#include <QFile>
#include <QTextStream>

using namespace DDLog;

namespace core {
namespace system {

#ifdef QT_DEBUG
static const char *kSysfsRoot = "/tmp/sys";
#else
static const char *kSysfsRoot = "/sys";
#endif

QString SysfsGpuProvider::sysfsRoot()
{
    return QString::fromLatin1(kSysfsRoot);
}

SysfsGpuProvider::SysfsGpuProvider()
    : m_hwmonReader(new HwmonReader())
{
    probeDevices();
}

SysfsGpuProvider::~SysfsGpuProvider()
{
    delete m_hwmonReader;
}

void SysfsGpuProvider::probeDevices()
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
        QString drmPath = pciPath + "/" + bdf + "/drm";
        QDir drmDir(drmPath);
        if (drmDir.exists()) {
            QStringList drmEntries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString &entry : drmEntries) {
                if (entry.startsWith("card") && !entry.contains("-")) {
                    m_devices.append(bdf);
                    break;
                }
            }
        }
        if (!m_devices.contains(bdf)) {
            QString classFile = pciPath + "/" + bdf + "/class";
            QFile f(classFile);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString cls = QTextStream(&f).readAll().trimmed();
                f.close();
                if (cls.startsWith("0x03")) {
                    m_devices.append(bdf);
                }
            }
        }
    }
    m_available = !m_devices.isEmpty();
}

bool SysfsGpuProvider::isAvailable()
{
    return m_available;
}

QStringList SysfsGpuProvider::discoverDevices()
{
    probeDevices();
    return m_devices;
}

bool SysfsGpuProvider::match(const QString &deviceId)
{
    return m_devices.contains(deviceId);
}

MetricCaps SysfsGpuProvider::capabilities(const QString &deviceId)
{
    MetricCaps caps;
    caps |= CapTemperature;
    caps |= CapPcieLink;

    QString cardPath = findDrmCardPath(deviceId);
    if (!cardPath.isEmpty()) {
        // amdgpu: gpu_busy_percent
        qint64 busyVal = readSysfsInt(cardPath + "/gpu_busy_percent");
        if (busyVal != DeviceStat::NaN_INT64 && busyVal >= 0 && busyVal <= 100)
            caps |= CapUtilization;

        // amdgpu: VRAM memory info
        qint64 vramUsed = readSysfsInt(cardPath + "/device/mem_info_vram_used");
        qint64 vramTotal = readSysfsInt(cardPath + "/device/mem_info_vram_total");
        if (vramUsed != DeviceStat::NaN_INT64 && vramUsed >= 0)
            caps |= CapMemUsed;
        if (vramTotal != DeviceStat::NaN_INT64 && vramTotal > 0) {
            caps |= CapMemTotal;
            if (caps.testFlag(CapMemUsed))
                caps |= CapMemUsage;
            qint64 vramFree = readSysfsInt(cardPath + "/device/mem_info_vis_vram_used");
            if (vramFree != DeviceStat::NaN_INT64)
                caps |= CapMemAvailable;
        }

        // i915: gt_cur_freq_mhz
        qint64 freqVal = readSysfsInt(cardPath + "/gt_cur_freq_mhz");
        if (freqVal != DeviceStat::NaN_INT64 && freqVal > 0)
            caps |= CapCoreFreq;
    }

    return caps;
}

QString SysfsGpuProvider::findDrmCardPath(const QString &deviceId) const
{
    QString drmPath = sysfsRoot() + "/bus/pci/devices/" + deviceId + "/drm";
    QDir drmDir(drmPath);
    if (!drmDir.exists())
        return {};
    QStringList entries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        if (entry.startsWith("card") && !entry.contains("-"))
            return drmPath + "/" + entry;
    }
    return {};
}

QString SysfsGpuProvider::readSysfsFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QTextStream(&f).readAll().trimmed();
}

qint64 SysfsGpuProvider::readSysfsInt(const QString &path) const
{
    QString val = readSysfsFile(path);
    bool ok = false;
    qint64 result = val.toLongLong(&ok);
    return ok ? result : DeviceStat::NaN_INT64;
}

DeviceStat SysfsGpuProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;

    QString pciBase = sysfsRoot() + "/bus/pci/devices/" + deviceId;

    stat.linkSpeed = readSysfsFile(pciBase + "/current_link_speed");
    stat.linkWidth = readSysfsFile(pciBase + "/current_link_width");

    double temp = m_hwmonReader->readDeviceTemperature(deviceId);
    if (!std::isnan(temp))
        stat.temperature = temp;

    // Read DRM-based GPU metrics (amdgpu / i915)
    QString cardPath = findDrmCardPath(deviceId);
    if (!cardPath.isEmpty()) {
        // amdgpu: gpu_busy_percent
        qint64 busyVal = readSysfsInt(cardPath + "/gpu_busy_percent");
        if (busyVal != DeviceStat::NaN_INT64 && busyVal >= 0 && busyVal <= 100)
            stat.utilization = static_cast<int>(busyVal);

        // amdgpu: VRAM memory info
        qint64 vramUsed = readSysfsInt(cardPath + "/device/mem_info_vram_used");
        qint64 vramTotal = readSysfsInt(cardPath + "/device/mem_info_vram_total");
        if (vramUsed != DeviceStat::NaN_INT64 && vramUsed >= 0)
            stat.memUsed = vramUsed;
        if (vramTotal != DeviceStat::NaN_INT64 && vramTotal > 0)
            stat.memTotal = vramTotal;
        if (!DeviceStat::isNaN(stat.memUsed) && !DeviceStat::isNaN(stat.memTotal) && stat.memTotal > 0)
            stat.memUsage = static_cast<int>((stat.memUsed * 100) / stat.memTotal);

        // i915: gt_cur_freq_mhz
        qint64 freqVal = readSysfsInt(cardPath + "/gt_cur_freq_mhz");
        if (freqVal != DeviceStat::NaN_INT64 && freqVal > 0)
            stat.coreFrequency = static_cast<int>(freqVal);
    }

    stat.caps = capabilities(deviceId);
    stat.valid = true;

    return stat;
}

} // namespace system
} // namespace core
