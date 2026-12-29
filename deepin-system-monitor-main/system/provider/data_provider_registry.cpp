// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "data_provider_registry.h"

#include <algorithm>
#include <QSet>

namespace core {
namespace system {

DataProviderRegistry *DataProviderRegistry::instance()
{
    static DataProviderRegistry inst;
    return &inst;
}

DataProviderRegistry::~DataProviderRegistry()
{
    for (auto &entry : m_providers) {
        delete entry.provider;
    }
    m_providers.clear();
}

void DataProviderRegistry::registerProvider(IDeviceDataProvider *provider, int priority)
{
    QMutexLocker locker(&m_mutex);
    m_providers.append({provider, priority});
    std::sort(m_providers.begin(), m_providers.end(),
              [](const ProviderEntry &a, const ProviderEntry &b) {
                  return a.priority > b.priority;
              });
    m_cacheTime.clear();
}

QList<IDeviceDataProvider *> DataProviderRegistry::findProviders(DeviceType type, const QString &deviceId)
{
    QMutexLocker locker(&m_mutex);
    QList<IDeviceDataProvider *> result;
    for (const auto &entry : m_providers) {
        if (entry.provider->deviceType() == type && entry.provider->isAvailable()) {
            if (entry.provider->match(deviceId)) {
                result.append(entry.provider);
            }
        }
    }
    return result;
}

bool DataProviderRegistry::isCacheValid(DeviceType type) const
{
    auto it = m_cacheTime.find(type);
    if (it == m_cacheTime.end())
        return false;
    return it.value().msecsTo(QDateTime::currentDateTime()) < CACHE_TTL_MS;
}

void DataProviderRegistry::refreshCache(DeviceType type)
{
    QSet<QString> devices;
    for (const auto &entry : m_providers) {
        if (entry.provider->deviceType() == type && entry.provider->isAvailable()) {
            auto discovered = entry.provider->discoverDevices();
            for (const auto &d : discovered) {
                devices.insert(d);
            }
        }
    }
    m_deviceCache[type] = QStringList(devices.begin(), devices.end());
    std::sort(m_deviceCache[type].begin(), m_deviceCache[type].end());
    m_cacheTime[type] = QDateTime::currentDateTime();
}

QStringList DataProviderRegistry::discoverAllDevices(DeviceType type)
{
    QMutexLocker locker(&m_mutex);
    if (!isCacheValid(type)) {
        refreshCache(type);
    }
    return m_deviceCache.value(type);
}

bool DataProviderRegistry::match(DeviceType type, const QString &deviceId)
{
    QMutexLocker locker(&m_mutex);
    if (!isCacheValid(type)) {
        refreshCache(type);
    }
    return m_deviceCache.value(type).contains(deviceId);
}

void DataProviderRegistry::clear()
{
    QMutexLocker locker(&m_mutex);
    for (auto &entry : m_providers) {
        delete entry.provider;
    }
    m_providers.clear();
    m_deviceCache.clear();
    m_cacheTime.clear();
}

} // namespace system
} // namespace core
