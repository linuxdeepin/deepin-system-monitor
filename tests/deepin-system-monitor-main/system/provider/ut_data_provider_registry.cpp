// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/data_provider_registry.h"
#include "system/provider/device_stat.h"
#include "system/provider/i_device_data_provider.h"

#include <gtest/gtest.h>
#include <QStringList>

using namespace core::system;

class MockProvider : public IDeviceDataProvider
{
public:
    MockProvider(const QString &n, DeviceType t, const QStringList &devs, bool avail)
        : m_name(n), m_type(t), m_devices(devs), m_available(avail) {}
    ~MockProvider() override = default;

    QString name() const override { return m_name; }
    DeviceType deviceType() const override { return m_type; }
    QStringList discoverDevices() override { return m_devices; }
    bool match(const QString &deviceId) override { return m_devices.contains(deviceId); }
    MetricCaps capabilities(const QString &) override { MetricCaps c; c |= CapUtilization; return c; }
    DeviceStat collect(const QString &deviceId) override {
        DeviceStat s;
        s.deviceId = deviceId;
        s.utilization = 50;
        s.valid = true;
        s.caps |= CapUtilization;
        return s;
    }
    bool isAvailable() override { return m_available; }

private:
    QString m_name;
    DeviceType m_type;
    QStringList m_devices;
    bool m_available;
};

class UT_DataProviderRegistry : public ::testing::Test
{
protected:
    void SetUp() override
    {
        DataProviderRegistry::instance()->clear();
    }
    void TearDown() override
    {
        DataProviderRegistry::instance()->clear();
    }
};

TEST_F(UT_DataProviderRegistry, RegisterAndFindProvider)
{
    auto *provider = new MockProvider("test-gpu", GPU, {"0000:01:00.0"}, true);
    DataProviderRegistry::instance()->registerProvider(provider, 50);
    auto result = DataProviderRegistry::instance()->findProviders(GPU, "0000:01:00.0");
    EXPECT_EQ(result.size(), 1);
    EXPECT_EQ(result[0]->name(), "test-gpu");
}

TEST_F(UT_DataProviderRegistry, FindProviders_PriorityOrder)
{
    auto *low = new MockProvider("low", GPU, {"0000:01:00.0"}, true);
    auto *high = new MockProvider("high", GPU, {"0000:01:00.0"}, true);
    DataProviderRegistry::instance()->registerProvider(low, 10);
    DataProviderRegistry::instance()->registerProvider(high, 100);
    auto result = DataProviderRegistry::instance()->findProviders(GPU, "0000:01:00.0");
    EXPECT_EQ(result.size(), 2);
    EXPECT_EQ(result[0]->name(), "high");
    EXPECT_EQ(result[1]->name(), "low");
}

TEST_F(UT_DataProviderRegistry, FindProviders_UnavailableNotReturned)
{
    auto *provider = new MockProvider("unavail", GPU, {"0000:01:00.0"}, false);
    DataProviderRegistry::instance()->registerProvider(provider, 50);
    auto result = DataProviderRegistry::instance()->findProviders(GPU, "0000:01:00.0");
    EXPECT_EQ(result.size(), 0);
}

TEST_F(UT_DataProviderRegistry, DiscoverAllDevices_Deduplicates)
{
    auto *p1 = new MockProvider("p1", GPU, {"0000:01:00.0", "0000:02:00.0"}, true);
    auto *p2 = new MockProvider("p2", GPU, {"0000:01:00.0", "0000:03:00.0"}, true);
    DataProviderRegistry::instance()->registerProvider(p1, 50);
    DataProviderRegistry::instance()->registerProvider(p2, 40);
    auto devices = DataProviderRegistry::instance()->discoverAllDevices(GPU);
    EXPECT_EQ(devices.size(), 3);
    EXPECT_TRUE(devices.contains("0000:01:00.0"));
    EXPECT_TRUE(devices.contains("0000:02:00.0"));
    EXPECT_TRUE(devices.contains("0000:03:00.0"));
}

TEST_F(UT_DataProviderRegistry, Match_ReturnsTrueForKnownDevice)
{
    auto *provider = new MockProvider("test", NPU, {"0000:03:00.0"}, true);
    DataProviderRegistry::instance()->registerProvider(provider, 50);
    EXPECT_TRUE(DataProviderRegistry::instance()->match(NPU, "0000:03:00.0"));
    EXPECT_FALSE(DataProviderRegistry::instance()->match(NPU, "0000:99:00.0"));
}

TEST_F(UT_DataProviderRegistry, DiscoverAllDevices_SortedByBdf)
{
    auto *p1 = new MockProvider("p1", GPU, {"0000:03:00.0", "0000:01:00.0"}, true);
    auto *p2 = new MockProvider("p2", GPU, {"0000:02:00.0"}, true);
    DataProviderRegistry::instance()->registerProvider(p1, 50);
    DataProviderRegistry::instance()->registerProvider(p2, 40);
    auto devices = DataProviderRegistry::instance()->discoverAllDevices(GPU);
    ASSERT_EQ(devices.size(), 3);
    // Devices should be sorted in ascending BDF order
    EXPECT_EQ(devices[0], "0000:01:00.0");
    EXPECT_EQ(devices[1], "0000:02:00.0");
    EXPECT_EQ(devices[2], "0000:03:00.0");
}
