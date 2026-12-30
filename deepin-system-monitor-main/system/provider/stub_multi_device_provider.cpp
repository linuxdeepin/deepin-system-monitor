// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stub_multi_device_provider.h"
#include "provider_factory.h"
#include "ddlog.h"

#include <QByteArray>
#include <QDateTime>
#include <qglobal.h>

using namespace DDLog;

namespace core {
namespace system {

namespace {

// Vary the metrics over time so the charts visibly move, but keep each stub
// device distinguishable: device i hovers around (20 + i * 20) percent
constexpr int kBasePercent = 20;
constexpr int kPercentStep = 20;

int sinePercent(int index)
{
    const qint64 seconds = QDateTime::currentDateTime().toSecsSinceEpoch();
    const int wobble = static_cast<int>((seconds % 4) - 1); // -1..2
    return qBound(0, kBasePercent + index * kPercentStep + wobble, 100);
}

QString stubModelName(DeviceType type, int index)
{
    return type == GPU
            ? QStringLiteral("Stub GPU %1 (test card)").arg(index)
            : QStringLiteral("Stub NPU %1 (test accelerator)").arg(index);
}

} // namespace

int StubMultiDeviceProvider::parseEnvCount(const char *envName)
{
    bool ok = false;
    const int count = qEnvironmentVariableIntValue(envName, &ok);
    return ok ? qMax(0, qMin(count, 16)) : 0;
}

int StubMultiDeviceProvider::stubDeviceCount(DeviceType type)
{
    return parseEnvCount(type == GPU ? "DSM_STUB_GPUS" : "DSM_STUB_NPUS");
}

QString StubMultiDeviceProvider::stubDeviceId(DeviceType type, int index)
{
    Q_UNUSED(type)
    // Reserved BDF space: bus 0xf0 + index on domain 0000.
    // User space cannot own a real PCI BDF; these ids only ever live in the
    // stub provider, never in /sys/bus/pci/devices
    return QStringLiteral("0000:%1:00.0").arg(0xf0 + index, 2, 16, QChar('0'));
}

StubMultiDeviceProvider::StubMultiDeviceProvider(DeviceType type)
    : m_type(type)
{
    discoverDevices();
}

QString StubMultiDeviceProvider::name() const
{
    return m_type == GPU ? QStringLiteral("stub-multi-gpu") : QStringLiteral("stub-multi-npu");
}

DeviceType StubMultiDeviceProvider::deviceType() const
{
    return m_type;
}

QStringList StubMultiDeviceProvider::discoverDevices()
{
    m_devices.clear();
    const int count = stubDeviceCount(m_type);
    for (int i = 0; i < count; ++i)
        m_devices.append(stubDeviceId(m_type, i));
    m_available = !m_devices.isEmpty();
    return m_devices;
}

bool StubMultiDeviceProvider::isAvailable()
{
    return m_available;
}

bool StubMultiDeviceProvider::match(const QString &deviceId)
{
    return m_devices.contains(deviceId);
}

int StubMultiDeviceProvider::deviceIndex(const QString &deviceId) const
{
    return m_devices.indexOf(deviceId);
}

MetricCaps StubMultiDeviceProvider::capabilities(const QString &deviceId)
{
    return collect(deviceId).caps;
}

DeviceStat StubMultiDeviceProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;

    const int index = deviceIndex(deviceId);
    if (index < 0) {
        stat.valid = false;
        return stat;
    }

    const qint64 totalBytes = 8LL * 1024 * 1024 * 1024;             // 8 GB
    const qint64 usedBytes = totalBytes * (index + 1) / 10;          // 10%..60% by index

    stat.vendorName = m_type == GPU ? QStringLiteral("StubVendor") : QStringLiteral("StubVendor");
    stat.productName = stubModelName(m_type, index);
    stat.utilization = sinePercent(index);
    stat.memTotal = totalBytes;
    stat.memUsed = usedBytes;
    stat.memAvailable = totalBytes - usedBytes;
    stat.memUsage = static_cast<int>(usedBytes * 100 / totalBytes);
    stat.coreFrequency = 500 + index * 250;                          // MHz
    stat.memFrequency = 1000 + index * 250;                           // MHz
    stat.temperature = 40.0 + index * 7.5;                           // degC
    stat.power = (30 + index * 15) * 1000000LL;                      // microwatt
    stat.linkSpeed = QStringLiteral("Gen%1").arg(qMin(4, 1 + index));
    stat.linkWidth = QStringLiteral("x16");
    stat.extras.insert(QStringLiteral("fan_speed"), qBound(0, 20 + index * 12, 100));
    stat.extras.insert(QStringLiteral("hotspot_temp"), stat.temperature + 12.0);
    stat.extras.insert(QStringLiteral("mem_temp"), stat.temperature + 4.0);

    stat.caps = CapUtilization | CapMemUsage | CapMemTotal | CapMemUsed | CapMemAvailable
            | CapCoreFreq | CapMemFreq | CapTemperature | CapPower | CapPcieLink
            | CapFanSpeed | CapHotspotTemp | CapMemTemp;
    stat.valid = true;
    return stat;
}

} // namespace system
} // namespace core

// Two registrations: one for the GPU variant, one for the NPU variant.
// Lowest priority so real hardware providers always win on overlapping data.
REGISTER_DEVICE_PROVIDER_FACTORY(StubMultiGpuRegistrar, 1,
    ([]() -> core::system::IDeviceDataProvider * {
        return new core::system::StubMultiDeviceProvider(core::system::GPU);
    }))

REGISTER_DEVICE_PROVIDER_FACTORY(StubMultiNpuRegistrar, 1,
    ([]() -> core::system::IDeviceDataProvider * {
        return new core::system::StubMultiDeviceProvider(core::system::NPU);
    }))
