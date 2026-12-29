// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SYSFS_GPU_PROVIDER_H
#define SYSFS_GPU_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

class HwmonReader;

class SysfsGpuProvider : public IDeviceDataProvider
{
public:
    SysfsGpuProvider();
    ~SysfsGpuProvider() override;

    QString name() const override { return QStringLiteral("sysfs-gpu"); }
    DeviceType deviceType() const override { return GPU; }
    QStringList discoverDevices() override;
    bool match(const QString &deviceId) override;
    MetricCaps capabilities(const QString &deviceId) override;
    DeviceStat collect(const QString &deviceId) override;
    bool isAvailable() override;

    static QString sysfsRoot();

private:
    QStringList m_devices;
    bool m_available = false;
    HwmonReader *m_hwmonReader = nullptr;
    void probeDevices();
    QString readSysfsFile(const QString &path) const;
    qint64 readSysfsInt(const QString &path) const;
    QString findDrmCardPath(const QString &deviceId) const;
    qint64 readRadeonVramSize(const QString &deviceId) const;
    void readHwmonMetrics(const QString &deviceId, DeviceStat &stat) const;
    static MetricCaps deriveCaps(const DeviceStat &stat);
};

} // namespace system
} // namespace core

#endif // SYSFS_GPU_PROVIDER_H
