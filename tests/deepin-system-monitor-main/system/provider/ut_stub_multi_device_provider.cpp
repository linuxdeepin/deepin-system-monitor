// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// UT_StubMultiDeviceProvider: env-gated multi-GPU / multi-NPU stub provider.

#include "system/provider/stub_multi_device_provider.h"
#include "system/provider/data_provider_registry.h"
#include "system/provider/device_stat_merger.h"

#include <gtest/gtest.h>

#include <qglobal.h>

using namespace core::system;

namespace {

// Scoped environment variable helper
class EnvGuard
{
public:
    EnvGuard(const char *name, const QByteArray &value)
        : m_name(name), m_had(qEnvironmentVariableIsSet(name))
    {
        qputenv(name, value);
    }
    ~EnvGuard()
    {
        if (m_had) {
            // restore is best-effort; tests never set these before running
        } else {
            qunsetenv(m_name);
        }
    }

private:
    const char *m_name;
    bool m_had;
};

} // namespace

TEST(UT_StubMultiDeviceProvider, EnvCount_ParsesAndClamps)
{
    EXPECT_EQ(StubMultiDeviceProvider::parseEnvCount("DSM_TEST_MISSING_VAR"), 0);

    EnvGuard g1("DSM_STUB_GPUS", "3");
    EXPECT_EQ(StubMultiDeviceProvider::stubDeviceCount(GPU), 3);

    EnvGuard g2("DSM_STUB_NPUS", "2");
    EXPECT_EQ(StubMultiDeviceProvider::stubDeviceCount(NPU), 2);

    EnvGuard g3("DSM_STUB_GPUS", "99");
    EXPECT_EQ(StubMultiDeviceProvider::stubDeviceCount(GPU), 16); // clamped
}

TEST(UT_StubMultiDeviceProvider, EnvUnset_NoDevicesUnavailable)
{
    StubMultiDeviceProvider gpu(GPU);
    EXPECT_FALSE(gpu.isAvailable());
    EXPECT_TRUE(gpu.discoverDevices().isEmpty());
    EXPECT_FALSE(gpu.match(StubMultiDeviceProvider::stubDeviceId(GPU, 0)));
    EXPECT_FALSE(gpu.collect(StubMultiDeviceProvider::stubDeviceId(GPU, 0)).valid);
}

TEST(UT_StubMultiDeviceProvider, StubDevices_MatchAndCollect)
{
    EnvGuard g("DSM_STUB_GPUS", "3");
    StubMultiDeviceProvider gpu(GPU);

    const auto devices = gpu.discoverDevices();
    ASSERT_EQ(devices.size(), 3);
    EXPECT_TRUE(gpu.isAvailable());

    // Deterministic BDFs in the reserved range
    EXPECT_EQ(devices.at(0), QStringLiteral("0000:f0:00.0"));
    EXPECT_EQ(devices.at(0), StubMultiDeviceProvider::stubDeviceId(GPU, 0));
    EXPECT_EQ(devices.at(2), StubMultiDeviceProvider::stubDeviceId(GPU, 2));
    EXPECT_TRUE(gpu.match(devices.at(0)));
    EXPECT_FALSE(gpu.match(QStringLiteral("0000:01:00.0")));

    // Metrics differ per device and all caps are set
    DeviceStat stat0 = gpu.collect(devices.at(0));
    DeviceStat stat2 = gpu.collect(devices.at(2));
    EXPECT_TRUE(stat0.valid);
    EXPECT_TRUE(stat2.valid);
    EXPECT_NE(stat0.productName, stat2.productName);
    EXPECT_LT(stat0.memUsage, stat2.memUsage);
    EXPECT_LT(stat0.temperature, stat2.temperature);
    EXPECT_LT(stat0.power, stat2.power);
    EXPECT_EQ(stat0.memTotal, stat2.memTotal);
    EXPECT_TRUE(stat0.caps.testFlag(CapUtilization));
    EXPECT_TRUE(stat0.caps.testFlag(CapFanSpeed));
    EXPECT_TRUE(stat0.caps.testFlag(CapHotspotTemp));

    // Out-of-list device is invalid
    EXPECT_FALSE(gpu.collect(StubMultiDeviceProvider::stubDeviceId(GPU, 9)).valid);
}

TEST(UT_StubMultiDeviceProvider, RegistryIntegration_TwoGpusAndTwoNpus)
{
    EnvGuard g1("DSM_STUB_GPUS", "2");
    EnvGuard g2("DSM_STUB_NPUS", "2");

    auto *registry = DataProviderRegistry::instance();
    // clear() deletes the registered providers, so heap-allocate the stubs
    registry->clear();
    registry->registerProvider(new StubMultiDeviceProvider(GPU), 1);
    registry->registerProvider(new StubMultiDeviceProvider(NPU), 1);

    const auto gpuIds = registry->discoverAllDevices(GPU);
    const auto npuIds = registry->discoverAllDevices(NPU);
    EXPECT_EQ(gpuIds.size(), 2);
    EXPECT_EQ(npuIds.size(), 2);

    // Merged stats come back per device with distinct metrics
    DeviceStat merged0;
    for (auto *p : registry->findProviders(GPU, gpuIds.at(0)))
        merged0 = mergeDeviceStat(merged0, p->collect(gpuIds.at(0)));
    DeviceStat merged1;
    for (auto *p : registry->findProviders(GPU, gpuIds.at(1)))
        merged1 = mergeDeviceStat(merged1, p->collect(gpuIds.at(1)));
    EXPECT_TRUE(merged0.valid);
    EXPECT_NE(merged0.productName, merged1.productName);

    registry->clear();
}
