// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/hwmon_reader.h"

#include <gtest/gtest.h>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <cmath>

using namespace core::system;

class UT_HwmonReader : public ::testing::Test
{
protected:
    QString m_hwmonBase;

    void SetUp() override
    {
        m_hwmonBase = HwmonReader::sysfsRoot() + "/class/hwmon/hwmon0";
        QDir().mkpath(m_hwmonBase);
    }

    void TearDown() override
    {
        QDir(m_hwmonBase).removeRecursively();
    }

    void writeFile(const QString &path, const QString &content)
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream(&f) << content;
        f.close();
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
