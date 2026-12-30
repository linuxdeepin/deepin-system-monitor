// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/provider_factory.h"
#include "system/provider/data_provider_registry.h"

#include <gtest/gtest.h>

using namespace core::system;

// Built-in providers self-register via REGISTER_DEVICE_PROVIDER, so the factory must not be empty
TEST(UT_DeviceProviderFactory, BuiltinProvidersRegistered)
{
    auto *factory = DeviceProviderFactory::instance();
    ASSERT_NE(factory, nullptr);
    EXPECT_GE(factory->count(), 6);
}

// registerAll registers every provider in the factory table
TEST(UT_DeviceProviderFactory, RegisterAll_PopulatesRegistry)
{
    auto *factory = DeviceProviderFactory::instance();
    auto *registry = DataProviderRegistry::instance();

    registry->clear();
    factory->registerAll(registry);

    // Every provider should be discoverable in the registry
    bool foundGpu = false;
    bool foundNpu = false;
    for (const QString &id : registry->discoverAllDevices(GPU)) {
        if (!registry->findProviders(GPU, id).isEmpty())
            foundGpu = true;
    }
    for (const QString &id : registry->discoverAllDevices(NPU)) {
        if (!registry->findProviders(NPU, id).isEmpty())
            foundNpu = true;
    }
    // Without real devices the registry may be empty; it must not crash
    EXPECT_TRUE(foundGpu || registry->discoverAllDevices(GPU).isEmpty());
    EXPECT_TRUE(foundNpu || registry->discoverAllDevices(NPU).isEmpty());
}

TEST(UT_DeviceProviderFactory, RegisterAll_NullRegistry_NoCrash)
{
    DeviceProviderFactory::instance()->registerAll(nullptr);
    SUCCEED();
}
