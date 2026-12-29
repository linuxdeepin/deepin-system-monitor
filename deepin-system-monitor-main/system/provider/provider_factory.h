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
 * @brief provider 自注册表。
 *
 * 新增厂商/驱动适配器只需在自己的实现文件里写一行
 * REGISTER_DEVICE_PROVIDER(XxxProvider, 优先级)，框架代码不需要改动。
 * DeviceDB 初始化时把工厂表里的 provider 全部注册到 DataProviderRegistry。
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

// 默认构造的 provider：REGISTER_DEVICE_PROVIDER(SysfsGpuProvider, 50);
#define REGISTER_DEVICE_PROVIDER(ProviderClass, Priority)                          \
    REGISTER_DEVICE_PROVIDER_FACTORY(                                              \
        ProviderClass##Registrar, Priority,                                        \
        ([]() -> core::system::IDeviceDataProvider * { return new core::system::ProviderClass(); }))

#endif // PROVIDER_FACTORY_H
