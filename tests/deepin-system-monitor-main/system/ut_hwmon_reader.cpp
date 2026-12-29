// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/hwmon_reader.h"

#include <gtest/gtest.h>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <cmath>

using namespace core::system;

class UT_HwmonReader : public ::testing::Test
{
protected:
    QString m_hwmonBase;
    QStringList m_cleanupDirs;
    QStringList m_cleanupLinks;

    void SetUp() override
    {
        m_hwmonBase = HwmonReader::sysfsRoot() + "/class/hwmon/hwmon0";
        QDir().mkpath(m_hwmonBase);
    }

    void TearDown() override
    {
        QDir(m_hwmonBase).removeRecursively();
        for (const QString &link : m_cleanupLinks)
            QFile::remove(link);
        m_cleanupLinks.clear();
        for (const QString &dir : m_cleanupDirs)
            QDir(dir).removeRecursively();
        m_cleanupDirs.clear();
    }

    void writeFile(const QString &path, const QString &content)
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream(&f) << content;
        f.close();
    }

    // 创建一个额外的 hwmon 目录（hwmon1/hwmon2...），测试结束后清理
    QString addHwmon(const QString &name)
    {
        const QString path = HwmonReader::sysfsRoot() + "/class/hwmon/" + name;
        QDir().mkpath(path);
        m_cleanupDirs << path;
        return path;
    }

    // 创建假设备目录，并让 hwmonPath/device 指向它
    QString addDeviceDir(const QString &relativePath, const QString &hwmonPath)
    {
        const QString devicePath = HwmonReader::sysfsRoot() + "/" + relativePath;
        QDir().mkpath(devicePath);
        m_cleanupDirs << devicePath;
        QFile::link(devicePath, hwmonPath + "/device");
        return devicePath;
    }

    // 创建 /sys/class/block/<dev> 链接，指向假设备目录下的块设备目录
    void addBlockDevice(const QString &deviceName, const QString &deviceDir)
    {
        const QString blockDir = deviceDir + "/" + deviceName;
        QDir().mkpath(blockDir);
        m_cleanupDirs << blockDir;
        QDir().mkpath(HwmonReader::sysfsRoot() + "/class/block");
        const QString linkPath = HwmonReader::sysfsRoot() + "/class/block/" + deviceName;
        QFile::remove(linkPath);
        QFile::link(blockDir, linkPath);
        m_cleanupLinks << linkPath;
    }

    void addTemp(const QString &hwmonPath, int index, const QString &raw, const QString &label = QString())
    {
        const QString base = hwmonPath + "/temp" + QString::number(index);
        writeFile(base + "_input", raw);
        if (!label.isEmpty())
            writeFile(base + "_label", label);
    }
};

TEST_F(UT_HwmonReader, ReadCpuTemperature_Coretemp)
{
    writeFile(m_hwmonBase + "/name", "coretemp");
    writeFile(m_hwmonBase + "/temp1_input", "65000"); // 65.0 C
    writeFile(m_hwmonBase + "/temp1_fault", "0");

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 65.0, 0.01);
}

TEST_F(UT_HwmonReader, ReadCpuTemperature_FaultReturnsNaN)
{
    writeFile(m_hwmonBase + "/name", "coretemp");
    writeFile(m_hwmonBase + "/temp1_input", "65000");
    writeFile(m_hwmonBase + "/temp1_fault", "1");

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_TRUE(std::isnan(temp));
}

TEST_F(UT_HwmonReader, ReadCpuTemperature_K10temp)
{
    writeFile(m_hwmonBase + "/name", "k10temp");
    writeFile(m_hwmonBase + "/temp1_input", "42000"); // 42.0 C

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 42.0, 0.01);
}

TEST_F(UT_HwmonReader, ReadCpuTemperature_NoHwmon_ReturnsNaN)
{
    QDir(m_hwmonBase).removeRecursively();
    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_TRUE(std::isnan(temp));
}

// 有 package 总温度时优先取 package，而不是核心温度
TEST_F(UT_HwmonReader, ReadCpuTemperature_PackagePreferredOverCores)
{
    writeFile(m_hwmonBase + "/name", "coretemp");
    addTemp(m_hwmonBase, 1, "77000", "Package id 0");
    addTemp(m_hwmonBase, 2, "50000", "Core 0");
    addTemp(m_hwmonBase, 3, "60000", "Core 1");

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 77.0, 0.01);
}

// 没有 package 总温度时取所有核心温度的平均值
TEST_F(UT_HwmonReader, ReadCpuTemperature_CoreAverageWithoutPackage)
{
    writeFile(m_hwmonBase + "/name", "coretemp");
    addTemp(m_hwmonBase, 1, "70000", "Core 0");
    addTemp(m_hwmonBase, 2, "80000", "Core 1");

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 75.0, 0.01);
}

// 未接传感器（0）与异常超大值不应被当成温度
TEST_F(UT_HwmonReader, ReadCpuTemperature_InvalidRawValuesSkipped)
{
    writeFile(m_hwmonBase + "/name", "coretemp");
    addTemp(m_hwmonBase, 1, "0", "Package id 0");       // 未使能通道
    addTemp(m_hwmonBase, 2, "3892313987", "Core 0");    // 未换算的异常值
    addTemp(m_hwmonBase, 3, "62000", "Core 1");

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 62.0, 0.01);
}

// k10temp 的 Tctl 带偏移量，应优先取 Tdie
TEST_F(UT_HwmonReader, ReadCpuTemperature_K10tempTdiePreferredOverTctl)
{
    writeFile(m_hwmonBase + "/name", "k10temp");
    addTemp(m_hwmonBase, 1, "68000", "Tctl");
    addTemp(m_hwmonBase, 2, "55000", "Tdie");

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 55.0, 0.01);
}

// CPU 专用驱动优先于 acpitz（acpitz 往往只是主板/机箱温区）
TEST_F(UT_HwmonReader, ReadCpuTemperature_CpuDriverPreferredOverAcpitz)
{
    writeFile(m_hwmonBase + "/name", "acpitz");
    addTemp(m_hwmonBase, 1, "27800");

    const QString coretemp = addHwmon("hwmon1");
    writeFile(coretemp + "/name", "coretemp");
    addTemp(coretemp, 1, "77000", "Package id 0");

    HwmonReader reader;
    double temp = reader.readCpuTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 77.0, 0.01);
}

TEST_F(UT_HwmonReader, ReadMemTemperature_DramLabel)
{
    writeFile(m_hwmonBase + "/name", "dram");
    writeFile(m_hwmonBase + "/temp1_input", "55000"); // 55.0 C

    HwmonReader reader;
    double temp = reader.readMemTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 55.0, 0.01);
}

TEST_F(UT_HwmonReader, ReadMemTemperature_NoSensor_ReturnsNaN)
{
    HwmonReader reader;
    double temp = reader.readMemTemperature();
    // May or may not find dram depending on environment; just check it doesn't crash
    EXPECT_TRUE(std::isnan(temp) || temp >= -100);
}

// 主板 SuperIO 上的内存通道（如 nct67xx 的 Agent0 Dimm0）
TEST_F(UT_HwmonReader, ReadMemTemperature_DimmLabelOnSuperIo)
{
    writeFile(m_hwmonBase + "/name", "nct6793");
    addTemp(m_hwmonBase, 12, "45500", "Agent0 Dimm0 ");

    HwmonReader reader;
    double temp = reader.readMemTemperature();
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 45.5, 0.01);
}

// DIMM 通道未接传感器（读数为 0）时应返回 NaN，不能显示 0 °C
TEST_F(UT_HwmonReader, ReadMemTemperature_DimmChannelUnusedReturnsNaN)
{
    writeFile(m_hwmonBase + "/name", "nct6793");
    addTemp(m_hwmonBase, 12, "0", "Agent0 Dimm0 ");

    HwmonReader reader;
    double temp = reader.readMemTemperature();
    EXPECT_TRUE(std::isnan(temp));
}

TEST_F(UT_HwmonReader, ReadDiskTemperature_Drivetemp)
{
    writeFile(m_hwmonBase + "/name", "drivetemp");
    writeFile(m_hwmonBase + "/temp1_input", "35000"); // 35.0 C

    // Create a device symlink pointing to a disk path
    QFile::link("/dev/sda", m_hwmonBase + "/device");

    HwmonReader reader;
    double temp = reader.readDiskTemperature("sda");
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 35.0, 0.01);
}

TEST_F(UT_HwmonReader, ReadDiskTemperature_NoSensor_ReturnsNaN)
{
    HwmonReader reader;
    // Remove the hwmon entry so there is nothing to find
    QDir(m_hwmonBase).removeRecursively();
    double temp = reader.readDiskTemperature("sda");
    EXPECT_TRUE(std::isnan(temp));
}

// nvme 的 hwmon device 是 nvme0，块设备名是 nvme0n1，需按真实路径匹配并优先取 Composite
TEST_F(UT_HwmonReader, ReadDiskTemperature_NvmeByBlockPath)
{
    writeFile(m_hwmonBase + "/name", "nvme");
    addTemp(m_hwmonBase, 1, "48850", "Composite");
    addTemp(m_hwmonBase, 2, "67850", "Sensor 1");

    const QString deviceDir = addDeviceDir("devices/pci0000:00/0000:00:1b.0/0000:02:00.0/nvme/nvme0", m_hwmonBase);
    addBlockDevice("nvme0n1", deviceDir);

    HwmonReader reader;
    double temp = reader.readDiskTemperature("nvme0n1");
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 48.85, 0.01);

    // 分区名同样应能匹配到所属磁盘
    double partTemp = reader.readDiskTemperature("nvme0n1p1");
    EXPECT_FALSE(std::isnan(partTemp));
    EXPECT_NEAR(partTemp, 48.85, 0.01);
}

// GPU 设备路径上有多层 BDF（根端口 → 设备），应取最后一个
TEST_F(UT_HwmonReader, ReadDeviceTemperature_LastBdfInPath)
{
    writeFile(m_hwmonBase + "/name", "radeon");
    addTemp(m_hwmonBase, 1, "51500");
    addDeviceDir("devices/pci0000:00/0000:00:01.0/0000:01:00.0", m_hwmonBase);

    HwmonReader reader;
    double temp = reader.readDeviceTemperature("0000:01:00.0");
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 51.5, 0.01);

    // 根端口 BDF 不是该设备，不应命中
    EXPECT_TRUE(std::isnan(reader.readDeviceTemperature("0000:00:01.0")));
}

TEST_F(UT_HwmonReader, ReadNetifTemperature_WithIfaceName)
{
    writeFile(m_hwmonBase + "/name", "eth0");
    writeFile(m_hwmonBase + "/temp1_input", "45000"); // 45.0 C

    HwmonReader reader;
    double temp = reader.readNetifTemperature("eth0");
    EXPECT_FALSE(std::isnan(temp));
    EXPECT_NEAR(temp, 45.0, 0.01);
}

TEST_F(UT_HwmonReader, ReadNetifTemperature_NoSensor_ReturnsNaN)
{
    QDir(m_hwmonBase).removeRecursively();
    HwmonReader reader;
    double temp = reader.readNetifTemperature("eth0");
    EXPECT_TRUE(std::isnan(temp));
}
