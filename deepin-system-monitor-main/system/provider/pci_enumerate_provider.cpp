// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pci_enumerate_provider.h"
#include "ddlog.h"

#include <QDir>
#include <algorithm>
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

QString PciEnumerateProvider::sysfsRoot()
{
    return QString::fromLatin1(kSysfsRoot);
}

PciEnumerateProvider::PciEnumerateProvider(DeviceType type)
    : m_type(type)
{
    probeDevices();
}

QString PciEnumerateProvider::name() const
{
    return m_type == GPU ? QStringLiteral("pci-enumerate-gpu") : QStringLiteral("pci-enumerate-npu");
}

void PciEnumerateProvider::probeDevices()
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
        QFile f(pciPath + "/" + bdf + "/class");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QString cls = QTextStream(&f).readAll().trimmed();
            f.close();
            if (m_type == GPU && cls.startsWith("0x03")) {
                m_devices.append(bdf);
            } else if (m_type == NPU && cls.startsWith("0x1200")) {
                m_devices.append(bdf);
            }
        }
    }
    std::sort(m_devices.begin(), m_devices.end());
    m_available = !m_devices.isEmpty();
}

bool PciEnumerateProvider::isAvailable()
{
    return m_available;
}

QStringList PciEnumerateProvider::discoverDevices()
{
    probeDevices();
    return m_devices;
}

bool PciEnumerateProvider::match(const QString &deviceId)
{
    return m_devices.contains(deviceId);
}

MetricCaps PciEnumerateProvider::capabilities(const QString &deviceId)
{
    Q_UNUSED(deviceId)
    return MetricCaps();
}

DeviceStat PciEnumerateProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;
    stat.caps = MetricCaps();
    stat.valid = false;

    // Read PCI vendor/device IDs for placeholder device name
    QString pciBase = sysfsRoot() + "/bus/pci/devices/" + deviceId;
    QString vendorId = readSysfsFile(pciBase + "/vendor");
    QString deviceIdStr = readSysfsFile(pciBase + "/device");

    if (!vendorId.isEmpty()) {
        static const QMap<QString, QString> vendorNames = {
            {"0x10de", "NVIDIA"},
            {"0x1002", "AMD"},
            {"0x8086", "Intel"},
            {"0x1ed5", "Metax"},
            {"0x10ee", "Xilinx"},
            {"0x102b", "Matrox"},
        };
        QString vendorName = vendorNames.value(vendorId.toLower(), vendorId);
        stat.vendorName = vendorName;
        stat.productName = vendorName + " " +
            (m_type == GPU ? QStringLiteral("GPU") : QStringLiteral("NPU"));
    }

    return stat;
}

QString PciEnumerateProvider::readSysfsFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QTextStream(&f).readAll().trimmed();
}

} // namespace system
} // namespace core
