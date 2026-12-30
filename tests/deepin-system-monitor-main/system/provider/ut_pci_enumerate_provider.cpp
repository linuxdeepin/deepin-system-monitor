// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/pci_enumerate_provider.h"
#include "system/provider/device_stat.h"

#include <gtest/gtest.h>
#include <QDir>
#include <QFile>
#include <QTextStream>

using namespace core::system;

class UT_PciEnumerateProvider : public ::testing::Test
{
protected:
    QString m_devPath;

    void SetUp() override
    {
        m_devPath = PciEnumerateProvider::sysfsRoot() + "/bus/pci/devices/0000:01:00.0";
        QDir().mkpath(m_devPath);
        writeFile(m_devPath + "/class", "0x030000"); // GPU display class
    }

    void TearDown() override
    {
        QDir(m_devPath).removeRecursively();
    }

    void writeFile(const QString &path, const QString &content)
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream(&f) << content;
        f.close();
    }
};

TEST_F(UT_PciEnumerateProvider, DiscoverGPUDevices_FindsDisplayClass)
{
    PciEnumerateProvider provider(GPU);
    auto devices = provider.discoverDevices();
    EXPECT_TRUE(devices.contains("0000:01:00.0"));
    EXPECT_TRUE(provider.isAvailable());
}

TEST_F(UT_PciEnumerateProvider, Capabilities_EmptyForTier4)
{
    PciEnumerateProvider provider(GPU);
    provider.discoverDevices();
    MetricCaps caps = provider.capabilities("0000:01:00.0");
    EXPECT_FALSE(caps.testFlag(CapUtilization));
    EXPECT_FALSE(caps.testFlag(CapTemperature));
}

TEST_F(UT_PciEnumerateProvider, Collect_ReturnsInvalidStat)
{
    PciEnumerateProvider provider(GPU);
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_FALSE(stat.valid);
}

TEST_F(UT_PciEnumerateProvider, Match_ReturnsFalseForUnknownDevice)
{
    PciEnumerateProvider provider(GPU);
    provider.discoverDevices();
    EXPECT_FALSE(provider.match("0000:99:00.0"));
}

TEST_F(UT_PciEnumerateProvider, DiscoverNPUDevices_FindsAcceleratorClass)
{
    // Create a separate NPU device with class 0x1200
    QString npuPath = PciEnumerateProvider::sysfsRoot() + "/bus/pci/devices/0000:02:00.0";
    QDir().mkpath(npuPath);
    writeFile(npuPath + "/class", "0x120000");

    PciEnumerateProvider provider(NPU);
    auto devices = provider.discoverDevices();
    EXPECT_TRUE(devices.contains("0000:02:00.0"));
    EXPECT_TRUE(provider.isAvailable());

    QDir(npuPath).removeRecursively();
}

TEST_F(UT_PciEnumerateProvider, DiscoverNPUDevices_NoGPUMatch)
{
    // GPU class 0x03 should not match NPU provider
    PciEnumerateProvider npuProvider(NPU);
    auto devices = npuProvider.discoverDevices();
    EXPECT_FALSE(devices.contains("0000:01:00.0"));
}

TEST_F(UT_PciEnumerateProvider, Collect_SetsProductNameFromVendor)
{
    // Create vendor and device files
    writeFile(m_devPath + "/vendor", "0x10de");
    writeFile(m_devPath + "/device", "0x1b80");

    PciEnumerateProvider provider(GPU);
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_FALSE(stat.valid);
    EXPECT_EQ(stat.vendorName, "NVIDIA");
    // When pci.ids hits, use the real model name (e.g. GP104 [GeForce GTX 1080]); otherwise "NVIDIA GPU"
    EXPECT_FALSE(stat.productName.isEmpty());
    EXPECT_TRUE(stat.productName.contains("NVIDIA") || stat.productName.contains("GPU")
                || stat.productName.contains("GeForce"));
}
