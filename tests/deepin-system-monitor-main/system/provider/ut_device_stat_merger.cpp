// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/device_stat.h"
#include "system/provider/device_stat_merger.h"

#include <gtest/gtest.h>

using namespace core::system;

TEST(UT_DeviceStatMerger, MergeEmptyStats_ProducesEmptyResult)
{
    DeviceStat base;
    DeviceStat overlay;
    DeviceStat result = mergeDeviceStat(base, overlay);
    EXPECT_FALSE(result.valid);
    EXPECT_TRUE(DeviceStat::isNaN(result.utilization));
    EXPECT_TRUE(DeviceStat::isNaN(result.temperature));
}

TEST(UT_DeviceStatMerger, MergeBaseHasValues_OverlayDoesNotOverride)
{
    DeviceStat base;
    base.utilization = 50;
    base.temperature = 65.0;
    base.valid = true;
    base.caps |= CapUtilization;

    DeviceStat overlay;
    overlay.utilization = 30;
    overlay.temperature = 70.0;

    DeviceStat result = mergeDeviceStat(base, overlay);
    EXPECT_EQ(result.utilization, 50);
    EXPECT_DOUBLE_EQ(result.temperature, 65.0);
    EXPECT_TRUE(result.valid);
}

TEST(UT_DeviceStatMerger, MergeBaseNaN_OverlayFills)
{
    DeviceStat base;
    base.valid = true;

    DeviceStat overlay;
    overlay.utilization = 30;
    overlay.temperature = 70.0;
    overlay.linkSpeed = "16.0";
    overlay.vendorName = "NVIDIA";
    overlay.caps |= CapTemperature;

    DeviceStat result = mergeDeviceStat(base, overlay);
    EXPECT_EQ(result.utilization, 30);
    EXPECT_DOUBLE_EQ(result.temperature, 70.0);
    EXPECT_EQ(result.linkSpeed, "16.0");
    EXPECT_EQ(result.vendorName, "NVIDIA");
    EXPECT_TRUE(result.caps.testFlag(CapTemperature));
}

TEST(UT_DeviceStatMerger, MergeCapsUnion)
{
    DeviceStat base;
    base.caps |= CapUtilization;
    base.caps |= CapMemUsage;
    base.valid = true;

    DeviceStat overlay;
    overlay.caps |= CapTemperature;
    overlay.caps |= CapPower;

    DeviceStat result = mergeDeviceStat(base, overlay);
    EXPECT_TRUE(result.caps.testFlag(CapUtilization));
    EXPECT_TRUE(result.caps.testFlag(CapMemUsage));
    EXPECT_TRUE(result.caps.testFlag(CapTemperature));
    EXPECT_TRUE(result.caps.testFlag(CapPower));
}

TEST(UT_DeviceStatMerger, MergeExtras_NoOverlap_BothPreserved)
{
    DeviceStat base;
    base.extras["memory_type"] = "HBM2";
    base.valid = true;

    DeviceStat overlay;
    overlay.extras["memory_bandwidth"] = 1024;

    DeviceStat result = mergeDeviceStat(base, overlay);
    EXPECT_EQ(result.extras.value("memory_type").toString(), "HBM2");
    EXPECT_EQ(result.extras.value("memory_bandwidth").toLongLong(), 1024);
}

TEST(UT_DeviceStatMerger, MergeThreeWayFold)
{
    DeviceStat s1;
    s1.utilization = 50;
    s1.valid = true;

    DeviceStat s2;
    s2.temperature = 65.0;

    DeviceStat s3;
    s3.power = 100000;

    DeviceStat result = mergeDeviceStat(mergeDeviceStat(s1, s2), s3);
    EXPECT_EQ(result.utilization, 50);
    EXPECT_DOUBLE_EQ(result.temperature, 65.0);
    EXPECT_EQ(result.power, 100000);
    EXPECT_TRUE(result.valid);
}
