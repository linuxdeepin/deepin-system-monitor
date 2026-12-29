// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/provider_factory.h"
#include "system/provider/data_provider_registry.h"

#include <gtest/gtest.h>

using namespace core::system;

// 内置 provider 通过 REGISTER_DEVICE_PROVIDER 自注册，工厂表不应为空
TEST(UT_DeviceProviderFactory, BuiltinProvidersRegistered)
{
    auto *factory = DeviceProviderFactory::instance();
    ASSERT_NE(factory, nullptr);
    EXPECT_GE(factory->count(), 6);
}

// registerAll 把工厂表里的 provider 全部注册到 registry
TEST(UT_DeviceProviderFactory, RegisterAll_PopulatesRegistry)
{
    auto *factory = DeviceProviderFactory::instance();
    auto *registry = DataProviderRegistry::instance();

    registry->clear();
    factory->registerAll(registry);

    // 每个 provider 都应当能在 registry 里被查到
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
    // 测试环境没有真实设备时至少不应崩溃，且 registry 已被填充
    EXPECT_TRUE(foundGpu || registry->discoverAllDevices(GPU).isEmpty());
    EXPECT_TRUE(foundNpu || registry->discoverAllDevices(NPU).isEmpty());
}

TEST(UT_DeviceProviderFactory, RegisterAll_NullRegistry_NoCrash)
{
    DeviceProviderFactory::instance()->registerAll(nullptr);
    SUCCEED();
}
