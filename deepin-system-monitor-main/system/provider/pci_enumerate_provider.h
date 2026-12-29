// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PCI_ENUMERATE_PROVIDER_H
#define PCI_ENUMERATE_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

class PciEnumerateProvider : public IDeviceDataProvider
{
public:
    explicit PciEnumerateProvider(DeviceType type);
    ~PciEnumerateProvider() override = default;

    QString name() const override;
    DeviceType deviceType() const override { return m_type; }
    QStringList discoverDevices() override;
    bool match(const QString &deviceId) override;
    MetricCaps capabilities(const QString &deviceId) override;
    DeviceStat collect(const QString &deviceId) override;
    bool isAvailable() override;

    static QString sysfsRoot();

private:
    DeviceType m_type;
    QStringList m_devices;
    bool m_available = false;
    void probeDevices();
    QString readSysfsFile(const QString &path) const;
};

} // namespace system
} // namespace core

#endif // PCI_ENUMERATE_PROVIDER_H
