// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/sysfs_gpu_provider.h"
#include "system/provider/device_stat.h"

#include <gtest/gtest.h>
#include <QDir>
#include <QFile>
#include <QTextStream>

using namespace core::system;

class UT_SysfsGpuProvider : public ::testing::Test
{
protected:
    QString m_pciPath;
    QString m_drmPath;
    QString m_devPath;

    void SetUp() override
    {
        m_pciPath = SysfsGpuProvider::sysfsRoot() + "/bus/pci/devices/0000:03:00.0";
        m_drmPath = m_pciPath + "/drm/card0";
        m_devPath = m_drmPath + "/device";

        QDir().mkpath(m_drmPath);
        QDir().mkpath(m_devPath);

        writeFile(m_pciPath + "/class", "0x030000");
        writeFile(m_pciPath + "/current_link_speed", "16 GT/s");
        writeFile(m_pciPath + "/current_link_width", "16");

        // amdgpu sysfs files
        writeFile(m_drmPath + "/gpu_busy_percent", "42");
        writeFile(m_devPath + "/mem_info_vram_used", "2147483648");
        writeFile(m_devPath + "/mem_info_vram_total", "8589934592");
    }

    void TearDown() override
    {
        QDir(m_pciPath).removeRecursively();
    }

    void writeFile(const QString &path, const QString &content)
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream(&f) << content;
        f.close();
    }
};

TEST_F(UT_SysfsGpuProvider, DiscoverDevices_FindsDrmCard)
{
    SysfsGpuProvider provider;
    auto devices = provider.discoverDevices();
    EXPECT_TRUE(devices.contains("0000:03:00.0"));
    EXPECT_TRUE(provider.isAvailable());
}

TEST_F(UT_SysfsGpuProvider, Collect_ReadsUtilization)
{
    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_TRUE(stat.valid);
    EXPECT_EQ(stat.utilization, 42);
}

TEST_F(UT_SysfsGpuProvider, Collect_ReadsMemoryInfo)
{
    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.memUsed, 2147483648);
    EXPECT_EQ(stat.memTotal, 8589934592);
    EXPECT_EQ(stat.memUsage, 25); // 2GB / 8GB = 25%
}

TEST_F(UT_SysfsGpuProvider, Collect_ReadsPcieLink)
{
    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.linkSpeed.toStdString(), "16 GT/s");
    EXPECT_EQ(stat.linkWidth.toStdString(), "16");
}

TEST_F(UT_SysfsGpuProvider, Capabilities_DeclaresUtilizationAndMemory)
{
    SysfsGpuProvider provider;
    provider.discoverDevices();
    MetricCaps caps = provider.capabilities("0000:03:00.0");
    EXPECT_TRUE(caps.testFlag(CapUtilization));
    EXPECT_TRUE(caps.testFlag(CapMemUsed));
    EXPECT_TRUE(caps.testFlag(CapMemTotal));
    EXPECT_TRUE(caps.testFlag(CapMemUsage));
    EXPECT_TRUE(caps.testFlag(CapPcieLink));
    EXPECT_TRUE(caps.testFlag(CapTemperature));
}

TEST_F(UT_SysfsGpuProvider, Collect_NoDrmFiles_OnlyTempAndPcie)
{
    // Remove DRM files - simulate device without amdgpu sysfs
    QFile::remove(m_drmPath + "/gpu_busy_percent");
    QFile::remove(m_devPath + "/mem_info_vram_used");
    QFile::remove(m_devPath + "/mem_info_vram_total");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_TRUE(stat.valid);
    EXPECT_TRUE(DeviceStat::isNaN(stat.utilization));
    EXPECT_TRUE(DeviceStat::isNaN(stat.memUsed));
    EXPECT_TRUE(DeviceStat::isNaN(stat.memTotal));

    MetricCaps caps = provider.capabilities("0000:03:00.0");
    EXPECT_FALSE(caps.testFlag(CapUtilization));
    EXPECT_FALSE(caps.testFlag(CapMemUsed));
    EXPECT_TRUE(caps.testFlag(CapPcieLink));
    EXPECT_TRUE(caps.testFlag(CapTemperature));
}

TEST_F(UT_SysfsGpuProvider, Collect_i915Frequency)
{
    // Add i915 frequency file
    writeFile(m_drmPath + "/gt_cur_freq_mhz", "1200");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.coreFrequency, 1200);

    MetricCaps caps = provider.capabilities("0000:03:00.0");
    EXPECT_TRUE(caps.testFlag(CapCoreFreq));
}

// Legacy radeon has no gpu_busy_percent but hwmon provides freq1_input
TEST_F(UT_SysfsGpuProvider, Collect_ReadsHwmonFrequencyAndPower)
{
    const QString hwmon = m_pciPath + "/hwmon/hwmon0";
    QDir().mkpath(hwmon);
    writeFile(hwmon + "/name", "radeon");
    writeFile(hwmon + "/freq1_input", "625000000");   // 625 MHz
    writeFile(hwmon + "/freq2_input", "1000000000");  // 1000 MHz
    writeFile(hwmon + "/power1_average", "25000000"); // 25 W

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.coreFrequency, 625);
    EXPECT_EQ(stat.memFrequency, 1000);
    EXPECT_EQ(stat.power, 25000000);

    MetricCaps caps = provider.capabilities("0000:03:00.0");
    EXPECT_TRUE(caps.testFlag(CapCoreFreq));
    EXPECT_TRUE(caps.testFlag(CapMemFreq));
    EXPECT_TRUE(caps.testFlag(CapPower));
}

// Power is also read when hwmon only exposes power1_input
TEST_F(UT_SysfsGpuProvider, Collect_ReadsPowerInputFallback)
{
    const QString hwmon = m_pciPath + "/hwmon/hwmon0";
    QDir().mkpath(hwmon);
    writeFile(hwmon + "/power1_input", "15000000");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.power, 15000000);
}

// With both used and total available, available = total - used
TEST_F(UT_SysfsGpuProvider, Collect_ComputesMemAvailable)
{
    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.memAvailable, 8589934592LL - 2147483648LL);
    EXPECT_TRUE(provider.capabilities("0000:03:00.0").testFlag(CapMemAvailable));
}

// With only the total (legacy radeon) the available value is unknown and stays NaN
TEST_F(UT_SysfsGpuProvider, Collect_TotalOnly_MemAvailableStaysNaN)
{
    QFile::remove(m_devPath + "/mem_info_vram_used");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.memTotal, 8589934592LL);
    EXPECT_TRUE(DeviceStat::isNaN(stat.memAvailable));
    EXPECT_TRUE(DeviceStat::isNaN(stat.memUsage));
}

TEST_F(UT_SysfsGpuProvider, Match_ReturnsFalseForUnknownDevice)
{
    SysfsGpuProvider provider;
    provider.discoverDevices();
    EXPECT_FALSE(provider.match("0000:99:99.0"));
    EXPECT_TRUE(provider.match("0000:03:00.0"));
}

// amdgpu 的 hwmon 标签：edge 为核心温度，junction/hotspot 为热点温度，mem 为显存温度
TEST_F(UT_SysfsGpuProvider, Collect_ReadsLabeledTemperatures)
{
    const QString hwmon = m_pciPath + "/hwmon/hwmon0";
    QDir().mkpath(hwmon);
    writeFile(hwmon + "/name", "amdgpu");
    writeFile(hwmon + "/temp1_input", "51000");
    writeFile(hwmon + "/temp1_label", "edge");
    writeFile(hwmon + "/temp2_input", "62000");
    writeFile(hwmon + "/temp2_label", "junction");
    writeFile(hwmon + "/temp3_input", "54000");
    writeFile(hwmon + "/temp3_label", "mem (HBM)");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    // 核心温度取 edge，热点/显存温度进 extras
    EXPECT_NEAR(stat.temperature, 51.0, 0.01);
    EXPECT_NEAR(stat.extras.value("hotspot_temp").toDouble(), 62.0, 0.01);
    EXPECT_NEAR(stat.extras.value("mem_temp").toDouble(), 54.0, 0.01);
    MetricCaps caps = provider.capabilities("0000:03:00.0");
    EXPECT_TRUE(caps.testFlag(CapHotspotTemp));
    EXPECT_TRUE(caps.testFlag(CapMemTemp));
}

// 无标签的老 hwmon：temp1 就是 edge
TEST_F(UT_SysfsGpuProvider, Collect_UnlabeledTemp1_IsEdge)
{
    const QString hwmon = m_pciPath + "/hwmon/hwmon0";
    QDir().mkpath(hwmon);
    writeFile(hwmon + "/name", "amdgpu");
    writeFile(hwmon + "/temp1_input", "48500");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_NEAR(stat.temperature, 48.5, 0.01);
}

// amdgpu pwm 风扇转速：pwm1/pwm1_max 折算为百分比
TEST_F(UT_SysfsGpuProvider, Collect_ReadsFanSpeedPwm)
{
    const QString hwmon = m_pciPath + "/hwmon/hwmon0";
    QDir().mkpath(hwmon);
    writeFile(hwmon + "/name", "amdgpu");
    writeFile(hwmon + "/pwm1", "128");       // 半速
    writeFile(hwmon + "/pwm1_max", "255");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_EQ(stat.extras.value("fan_speed").toInt(), 50);
    EXPECT_TRUE(provider.capabilities("0000:03:00.0").testFlag(CapFanSpeed));
}

// pwm1_max 缺失时不报风扇（避免除零）
TEST_F(UT_SysfsGpuProvider, Collect_FanWithoutMax_NotReported)
{
    const QString hwmon = m_pciPath + "/hwmon/hwmon0";
    QDir().mkpath(hwmon);
    writeFile(hwmon + "/name", "amdgpu");
    writeFile(hwmon + "/pwm1", "128");

    SysfsGpuProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:03:00.0");
    EXPECT_FALSE(stat.extras.contains("fan_speed"));
    EXPECT_FALSE(provider.capabilities("0000:03:00.0").testFlag(CapFanSpeed));
}
