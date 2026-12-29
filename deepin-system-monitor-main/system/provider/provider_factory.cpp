// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "provider_factory.h"
#include "data_provider_registry.h"

namespace core {
namespace system {

DeviceProviderFactory *DeviceProviderFactory::instance()
{
    static DeviceProviderFactory inst;
    return &inst;
}

void DeviceProviderFactory::registerFactory(Factory factory, int priority)
{
    m_entries.append({ std::move(factory), priority });
}

void DeviceProviderFactory::registerAll(DataProviderRegistry *registry) const
{
    if (!registry)
        return;
    for (const Entry &entry : m_entries)
        registry->registerProvider(entry.factory(), entry.priority);
}

} // namespace system
} // namespace core
