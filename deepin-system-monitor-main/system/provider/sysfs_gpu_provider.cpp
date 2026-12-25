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
    Q_UNUSED(deviceId)
    MetricCaps caps;
    caps |= CapTemperature;
    caps |= CapPcieLink;
    return caps;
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

    stat.caps = capabilities(deviceId);
    stat.valid = true;

    return stat;
}

} // namespace system
} // namespace core
