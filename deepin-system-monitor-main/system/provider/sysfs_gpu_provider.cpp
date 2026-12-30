// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sysfs_gpu_provider.h"
#include "provider_factory.h"
#include "system/hwmon_reader.h"

#include <cmath>
#include <limits>
#include "ddlog.h"

#include <QDir>
#include <QFile>
#include <QTextStream>

#include <limits>

using namespace DDLog;

namespace core {
namespace system {

#ifdef ENABLE_AUTO_UNIT_TEST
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
    // Capabilities derive from the collected values so they match what collect() shows
    return collect(deviceId).caps;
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

void SysfsGpuProvider::readHwmonMetrics(const QString &deviceId, DeviceStat &stat) const
{
    QDir hwmonDir(sysfsRoot() + "/bus/pci/devices/" + deviceId + "/hwmon");
    if (!hwmonDir.exists())
        return;

    const QStringList entries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        const QString base = hwmonDir.absolutePath() + "/" + entry;

        // amdgpu labels the die temp as "edge" and the VRAM as "mem"; older
        // drivers have no labels, where temp1 is the edge sensor
        if (std::isnan(stat.temperature)) {
            const QStringList temps = QDir(base).entryList(QStringList() << "temp*_input", QDir::Files, QDir::Name);
            double edge = std::numeric_limits<double>::quiet_NaN();
            double hotspot = std::numeric_limits<double>::quiet_NaN();
            for (const QString &tempInput : temps) {
                const QString labelPath = base + "/" + tempInput.left(tempInput.indexOf('_')) + "_label";
                const QString label = readSysfsFile(labelPath);
                const double value = readSysfsInt(base + "/" + tempInput) / 1000.0;
                if (DeviceStat::isNaN(value) || value <= 0)
                    continue;
                // Older hwmon implementations have no labels, where temp1 is the edge sensor
                if (label.isEmpty())
                    edge = value;
                else if (label.contains(QStringLiteral("edge"), Qt::CaseInsensitive))
                    edge = value;
                else if (label.contains(QStringLiteral("junction"), Qt::CaseInsensitive)
                         || label.contains(QStringLiteral("hotspot"), Qt::CaseInsensitive))
                    hotspot = value;
            }
            // The die temperature is the useful one: junction/hotspot only as fallback
            if (!DeviceStat::isNaN(edge))
                stat.temperature = edge;
            else if (!DeviceStat::isNaN(hotspot))
                stat.temperature = hotspot;
        }

        // freq1_input: core frequency (Hz), common to radeon / amdgpu / i915
        if (DeviceStat::isNaN(stat.coreFrequency)) {
            const qint64 freq = readSysfsInt(base + "/freq1_input");
            if (!DeviceStat::isNaN(freq) && freq > 0)
                stat.coreFrequency = static_cast<int>(freq / 1000000);
        }

        // freq2_input: memory frequency (Hz), provided by some drivers (amdgpu)
        if (DeviceStat::isNaN(stat.memFrequency)) {
            const qint64 freq = readSysfsInt(base + "/freq2_input");
            if (!DeviceStat::isNaN(freq) && freq > 0)
                stat.memFrequency = static_cast<int>(freq / 1000000);
        }

        // power1_average: power draw (microwatt); some drivers only expose power1_input
        if (DeviceStat::isNaN(stat.power)) {
            qint64 power = readSysfsInt(base + "/power1_average");
            if (DeviceStat::isNaN(power))
                power = readSysfsInt(base + "/power1_input");
            if (!DeviceStat::isNaN(power) && power >= 0)
                stat.power = power;
        }

        // Fan speed in percent of the max RPM; amdgpu exposes pwm1(_max), nouveau fan1_input
        if (!stat.extras.contains(QStringLiteral("fan_speed"))) {
            qint64 fan = readSysfsInt(base + "/pwm1");
            qint64 fanMax = readSysfsInt(base + "/pwm1_max");
            if (DeviceStat::isNaN(fan)) {
                fan = readSysfsInt(base + "/fan1_input");
                fanMax = readSysfsInt(base + "/fan1_max");
            }
            if (!DeviceStat::isNaN(fan) && fan >= 0 && !DeviceStat::isNaN(fanMax) && fanMax > 0) {
                const int percent = static_cast<int>(qBound(static_cast<qint64>(0), fan * 100 / fanMax, static_cast<qint64>(100)));
                stat.extras.insert(QStringLiteral("fan_speed"), percent);
            }
        }

        // Hotspot ("junction") and VRAM temperatures, amdgpu hwmon labels
        const QStringList tempInputs = QDir(base).entryList(QStringList() << "temp*_input", QDir::Files, QDir::Name);
        for (const QString &tempInput : tempInputs) {
            const QString stem = tempInput.left(tempInput.indexOf('_'));
            const QString label = readSysfsFile(base + "/" + stem + "_label");
            const double value = readSysfsInt(base + "/" + tempInput) / 1000.0;
            if (DeviceStat::isNaN(value) || value <= 0)
                continue;
            if (label.contains(QStringLiteral("junction"), Qt::CaseInsensitive)
                || label.contains(QStringLiteral("hotspot"), Qt::CaseInsensitive)) {
                if (!stat.extras.contains(QStringLiteral("hotspot_temp")))
                    stat.extras.insert(QStringLiteral("hotspot_temp"), value);
            } else if (label.contains(QStringLiteral("mem"), Qt::CaseInsensitive)
                       || label.contains(QStringLiteral("hbm"), Qt::CaseInsensitive)) {
                if (!stat.extras.contains(QStringLiteral("mem_temp")))
                    stat.extras.insert(QStringLiteral("mem_temp"), value);
            }
        }
    }
}

MetricCaps SysfsGpuProvider::deriveCaps(const DeviceStat &stat)
{
    MetricCaps caps;

    // Temperature comes from hwmon; a missing sensor is just a missing value, so declare the cap
    caps |= CapTemperature;
    if (!DeviceStat::isNaN(stat.utilization))
        caps |= CapUtilization;
    if (!DeviceStat::isNaN(stat.memUsed))
        caps |= CapMemUsed;
    if (!DeviceStat::isNaN(stat.memTotal))
        caps |= CapMemTotal;
    if (!DeviceStat::isNaN(stat.memUsage))
        caps |= CapMemUsage;
    if (!DeviceStat::isNaN(stat.memAvailable))
        caps |= CapMemAvailable;
    if (!DeviceStat::isNaN(stat.coreFrequency))
        caps |= CapCoreFreq;
    if (!DeviceStat::isNaN(stat.memFrequency))
        caps |= CapMemFreq;
    if (!DeviceStat::isNaN(stat.power))
        caps |= CapPower;
    // Declare the PCIe link cap only when link data exists, otherwise the UI would render " × "
    if (!stat.linkSpeed.isEmpty() && !stat.linkWidth.isEmpty())
        caps |= CapPcieLink;
    if (stat.extras.contains(QStringLiteral("fan_speed")))
        caps |= CapFanSpeed;
    if (stat.extras.contains(QStringLiteral("hotspot_temp")))
        caps |= CapHotspotTemp;
    if (stat.extras.contains(QStringLiteral("mem_temp")))
        caps |= CapMemTemp;

    return caps;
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

        // i915: gt_cur_freq_mhz
        qint64 freqVal = readSysfsInt(cardPath + "/gt_cur_freq_mhz");
        if (freqVal != DeviceStat::NaN_INT64 && freqVal > 0)
            stat.coreFrequency = static_cast<int>(freqVal);
    }

    // Frequency / power from hwmon (radeon and amdgpu both expose freq1_input; amdgpu also power1_average)
    readHwmonMetrics(deviceId, stat);

    if (!DeviceStat::isNaN(stat.memUsed) && !DeviceStat::isNaN(stat.memTotal) && stat.memTotal > 0) {
        stat.memUsage = static_cast<int>((stat.memUsed * 100) / stat.memTotal);
        stat.memAvailable = stat.memTotal - stat.memUsed;
    }

    stat.caps = deriveCaps(stat);
    stat.valid = true;

    return stat;
}

} // namespace system
} // namespace core

REGISTER_DEVICE_PROVIDER(SysfsGpuProvider, 50);
