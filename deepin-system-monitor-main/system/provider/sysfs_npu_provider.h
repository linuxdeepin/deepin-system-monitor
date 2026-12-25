// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SYSFS_NPU_PROVIDER_H
#define SYSFS_NPU_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

class SysfsNpuProvider : public IDeviceDataProvider
{
public:
    SysfsNpuProvider();
    ~SysfsNpuProvider() override = default;

    QString name() const override { return QStringLiteral("sysfs-npu"); }
    DeviceType deviceType() const override { return NPU; }
    QStringList discoverDevices() override;
    bool match(const QString &deviceId) override;
    MetricCaps capabilities(const QString &deviceId) override;
    DeviceStat collect(const QString &deviceId) override;
    bool isAvailable() override;

    static QString sysfsRoot();

private:
    QStringList m_devices;
    bool m_available = false;
    void probeDevices();
    QString readSysfsFile(const QString &path) const;
    qint64 readSysfsInt(const QString &path) const;
};

} // namespace system
} // namespace core

#endif // SYSFS_NPU_PROVIDER_H
