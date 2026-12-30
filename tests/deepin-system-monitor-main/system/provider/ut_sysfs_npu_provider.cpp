// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/sysfs_npu_provider.h"
#include "system/provider/device_stat.h"

#include <gtest/gtest.h>
#include <QDir>
#include <QFile>
#include <QTextStream>

using namespace core::system;

class UT_SysfsNpuProvider : public ::testing::Test
{
protected:
    QString m_basePath;

    void SetUp() override
    {
        m_basePath = SysfsNpuProvider::sysfsRoot() + "/bus/pci/devices/0000:01:00.0/npuinfo";
        QDir().mkpath(m_basePath);

        writeFile(m_basePath + "/npu_info_version", "v1.6");
        writeFile(m_basePath + "/vendor_name", "TestVendor");
        writeFile(m_basePath + "/product_name", "TestNPU");
        writeFile(m_basePath + "/npu_usage", "7500");  // 75.00%
        writeFile(m_basePath + "/memory_usage", "5000"); // 50.00%
        writeFile(m_basePath + "/memory_used", "2147483648");
        writeFile(m_basePath + "/memory_available", "2147483648");
        writeFile(m_basePath + "/memory_physical_size", "4294967296");
        writeFile(m_basePath + "/npu_realtime_frequency", "1000000000"); // 1000 MHz
        writeFile(m_basePath + "/memory_type", "HBM2");
        writeFile(m_basePath + "/memory_bandwidth", "8589934592");
    }

    void TearDown() override
    {
        QDir(m_basePath).removeRecursively();
    }

    void writeFile(const QString &path, const QString &content)
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream(&f) << content;
        f.close();
    }
};

TEST_F(UT_SysfsNpuProvider, DiscoverDevices_FindsMockNpu)
{
    SysfsNpuProvider provider;
    auto devices = provider.discoverDevices();
    EXPECT_TRUE(devices.contains("0000:01:00.0"));
    EXPECT_TRUE(provider.isAvailable());
}

TEST_F(UT_SysfsNpuProvider, Collect_UsageDividedBy100)
{
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_EQ(stat.utilization, 75);
    EXPECT_EQ(stat.memUsage, 50);
    EXPECT_TRUE(stat.valid);
}

TEST_F(UT_SysfsNpuProvider, Collect_MemoryFields)
{
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_EQ(stat.memUsed, 2147483648);
    EXPECT_EQ(stat.memAvailable, 2147483648);
    EXPECT_EQ(stat.memTotal, 4294967296);
}

TEST_F(UT_SysfsNpuProvider, Collect_FrequencyConvertedToMHz)
{
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_EQ(stat.coreFrequency, 1000);
}

TEST_F(UT_SysfsNpuProvider, Collect_Extras_MemoryTypeAndBandwidth)
{
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_EQ(stat.extras.value("memory_type").toString(), "HBM2");
    EXPECT_EQ(stat.extras.value("memory_bandwidth").toLongLong(), 8589934592);
}

TEST_F(UT_SysfsNpuProvider, Collect_VendorAndProduct)
{
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_EQ(stat.vendorName, "TestVendor");
    EXPECT_EQ(stat.productName, "TestNPU");
}

TEST_F(UT_SysfsNpuProvider, Match_ReturnsFalseForUnknownDevice)
{
    SysfsNpuProvider provider;
    provider.discoverDevices();
    EXPECT_FALSE(provider.match("0000:99:99.0"));
    EXPECT_TRUE(provider.match("0000:01:00.0"));
}

TEST_F(UT_SysfsNpuProvider, Collect_UsageErrorCodeMinus2_StatInvalid)
{
    writeFile(m_basePath + "/npu_usage", "-2");
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_FALSE(stat.valid);
}

TEST_F(UT_SysfsNpuProvider, Collect_UsageErrorCodeMinus3_StatInvalid)
{
    writeFile(m_basePath + "/npu_usage", "-3");
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_FALSE(stat.valid);
}

TEST_F(UT_SysfsNpuProvider, Collect_MemUsageErrorCodeMinus2_StatInvalid)
{
    writeFile(m_basePath + "/memory_usage", "-2");
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_FALSE(stat.valid);
}

TEST_F(UT_SysfsNpuProvider, Collect_UsageFileMissing_StatInvalid)
{
    QFile::remove(m_basePath + "/npu_usage");
    SysfsNpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_FALSE(stat.valid);
}
