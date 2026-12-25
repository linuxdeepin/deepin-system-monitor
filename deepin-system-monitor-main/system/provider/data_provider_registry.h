// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DATA_PROVIDER_REGISTRY_H
#define DATA_PROVIDER_REGISTRY_H

#include "device_stat.h"
#include "i_device_data_provider.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QMutex>
#include <QDateTime>

namespace core {
namespace system {

struct ProviderEntry {
    IDeviceDataProvider *provider;
    int priority;
};

class DataProviderRegistry
{
public:
    static DataProviderRegistry *instance();

    void registerProvider(IDeviceDataProvider *provider, int priority = 0);
    QList<IDeviceDataProvider *> findProviders(DeviceType type, const QString &deviceId);
    QStringList discoverAllDevices(DeviceType type);
    bool match(DeviceType type, const QString &deviceId);
    void clear();

private:
    DataProviderRegistry() = default;
    ~DataProviderRegistry();

    QList<ProviderEntry> m_providers;
    QMap<DeviceType, QStringList> m_deviceCache;
    QMap<DeviceType, QDateTime> m_cacheTime;
    QMutex m_mutex;

    static constexpr int CACHE_TTL_MS = 5000;
    bool isCacheValid(DeviceType type) const;
    void refreshCache(DeviceType type);
};

} // namespace system
} // namespace core

#endif // DATA_PROVIDER_REGISTRY_H
