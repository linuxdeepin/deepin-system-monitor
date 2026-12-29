// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PROVIDER_FACTORY_H
#define PROVIDER_FACTORY_H

#include "i_device_data_provider.h"

#include <QList>

#include <functional>

namespace core {
namespace system {

class DataProviderRegistry;

/**
 * @brief Self-registration table for device data providers.
 *
 * A new vendor / driver adapter only needs one line in its own source file:
 * REGISTER_DEVICE_PROVIDER(XxxProvider, priority). Framework code stays untouched.
 * DeviceDB registers every provider in this table into DataProviderRegistry on init.
 */
class DeviceProviderFactory
{
public:
    using Factory = std::function<IDeviceDataProvider *()>;

    static DeviceProviderFactory *instance();

    void registerFactory(Factory factory, int priority);
    void registerAll(DataProviderRegistry *registry) const;

    int count() const { return m_entries.size(); }

private:
    struct Entry {
        Factory factory;
        int priority = 0;
    };

    QList<Entry> m_entries;
};

} // namespace system
} // namespace core

#define REGISTER_DEVICE_PROVIDER_FACTORY(RegistrarName, Priority, FactoryExpr) \
    namespace {                                                                \
    struct RegistrarName {                                                     \
        RegistrarName()                                                        \
        {                                                                      \
            core::system::DeviceProviderFactory::instance()                     \
                ->registerFactory(FactoryExpr, Priority);                      \
        }                                                                      \
    };                                                                         \
    const RegistrarName RegistrarName##Instance;                               \
    }

// For default-constructible providers: REGISTER_DEVICE_PROVIDER(SysfsGpuProvider, 50);
#define REGISTER_DEVICE_PROVIDER(ProviderClass, Priority)                          \
    REGISTER_DEVICE_PROVIDER_FACTORY(                                              \
        ProviderClass##Registrar, Priority,                                        \
        ([]() -> core::system::IDeviceDataProvider * { return new core::system::ProviderClass(); }))

#endif // PROVIDER_FACTORY_H
