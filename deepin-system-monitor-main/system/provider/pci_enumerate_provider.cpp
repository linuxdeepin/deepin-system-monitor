// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pci_enumerate_provider.h"
#include "provider_factory.h"
#include "ddlog.h"

#include <QDir>
#include <QHash>
#include <algorithm>
#include <QFile>
#include <QTextStream>

using namespace DDLog;

namespace core {
namespace system {

namespace {

// pci.ids is loaded once on demand (about 1.6 MB; collect() runs every second)
class PciIdsDatabase
{
public:
    static const PciIdsDatabase &instance()
    {
        static PciIdsDatabase db;
        return db;
    }

    // vendorId / deviceId look like "1002"
    QString vendorName(const QString &vendorId) const
    {
        return m_vendors.value(vendorId);
    }

    QString deviceName(const QString &vendorId, const QString &deviceId) const
    {
        return m_devices.value(vendorId + QLatin1Char(':') + deviceId);
    }

private:
    PciIdsDatabase()
    {
        // Debian ships /usr/share/misc/pci.ids; other distros mostly /usr/share/hwdata/pci.ids
        static const QStringList paths = { QStringLiteral("/usr/share/misc/pci.ids"),
                                           QStringLiteral("/usr/share/hwdata/pci.ids") };
        QString filePath;
        for (const QString &p : paths) {
            if (QFile::exists(p)) {
                filePath = p;
                break;
            }
        }
        if (filePath.isEmpty())
            return;

        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return;

        QTextStream in(&file);
        QString currentVendor;
        while (!in.atEnd()) {
            const QString line = in.readLine();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            if (line.startsWith(QLatin1Char('C')) || line.startsWith(QLatin1Char('S')))
                continue; // device class / subsystem entries, irrelevant to the device name

            if (line.startsWith(QLatin1Char('\t'))) {
                if (line.startsWith(QStringLiteral("\t\t")))
                    continue; // subdevice entry
                if (currentVendor.isEmpty())
                    continue;
                // "\t6779  Caicos [Radeon HD 6450/7450/8450 / R5 230 OEM]"
                const QString trimmed = line.mid(1).trimmed();
                const int sep = trimmed.indexOf(QLatin1Char(' '));
                if (sep != 4)
                    continue;
                const QString devId = trimmed.left(4).toLower();
                const QString name = trimmed.mid(sep + 1).trimmed();
                if (!devId.isEmpty() && !name.isEmpty())
                    m_devices.insert(currentVendor + QLatin1Char(':') + devId, name);
            } else {
                // "1002  Advanced Micro Devices, Inc. [AMD/ATI]"
                const int sep = line.indexOf(QLatin1Char(' '));
                if (sep != 4)
                    continue;
                currentVendor = line.left(4).toLower();
                m_vendors.insert(currentVendor, line.mid(sep + 1).trimmed());
            }
        }
    }

    QHash<QString, QString> m_vendors;
    QHash<QString, QString> m_devices;
};

// "0x1002" -> "1002"
QString normalizePciId(const QString &raw)
{
    QString id = raw.trimmed().toLower();
    if (id.startsWith(QStringLiteral("0x")))
        id = id.mid(2);
    return id;
}

} // namespace

#ifdef ENABLE_AUTO_UNIT_TEST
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

        // Prefer the real model name from pci.ids (e.g. "Caicos [Radeon HD 6450/7450/8450]"),
        // fall back to the placeholder name when not found
        const QString pciName = PciIdsDatabase::instance().deviceName(
                    normalizePciId(vendorId), normalizePciId(deviceIdStr));
        stat.productName = pciName.isEmpty()
                ? vendorName + " " + (m_type == GPU ? QStringLiteral("GPU") : QStringLiteral("NPU"))
                : pciName;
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

REGISTER_DEVICE_PROVIDER_FACTORY(PciEnumerateGpuRegistrar, 10,
    ([]() -> core::system::IDeviceDataProvider * {
        return new core::system::PciEnumerateProvider(core::system::GPU);
    }))

REGISTER_DEVICE_PROVIDER_FACTORY(PciEnumerateNpuRegistrar, 10,
    ([]() -> core::system::IDeviceDataProvider * {
        return new core::system::PciEnumerateProvider(core::system::NPU);
    }))
