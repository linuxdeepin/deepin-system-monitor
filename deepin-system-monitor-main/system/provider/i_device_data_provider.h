// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef I_DEVICE_DATA_PROVIDER_H
#define I_DEVICE_DATA_PROVIDER_H

#include "device_stat.h"

#include <QString>
#include <QStringList>

namespace core {
namespace system {

class IDeviceDataProvider
{
public:
    virtual ~IDeviceDataProvider() = default;

    virtual QString name() const = 0;
    virtual DeviceType deviceType() const = 0;
    virtual QStringList discoverDevices() = 0;
    virtual bool match(const QString &deviceId) = 0;
    virtual MetricCaps capabilities(const QString &deviceId) = 0;
    virtual DeviceStat collect(const QString &deviceId) = 0;
    virtual bool isAvailable() = 0;
};

} // namespace system
} // namespace core

#endif // I_DEVICE_DATA_PROVIDER_H
