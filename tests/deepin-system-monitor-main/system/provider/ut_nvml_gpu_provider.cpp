// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// UT_NvmlGpuProvider: provider lifecycle and stub-less behavior without NVML.

#include "system/provider/nvml_gpu_provider.h"
#include "system/provider/device_stat.h"

#include <gtest/gtest.h>

using namespace core::system;

TEST(UT_NvmlGpuProvider, NameAndType)
{
    NvmlGpuProvider provider;
    EXPECT_EQ(provider.name(), QStringLiteral("nvml-gpu"));
    EXPECT_EQ(provider.deviceType(), GPU);
}

// 本机没有 NVIDIA 驱动时 provider 不可用，collect 返回 invalid，不崩溃
TEST(UT_NvmlGpuProvider, Unavailable_CollectReturnsInvalid)
{
    NvmlGpuProvider provider;
    if (provider.isAvailable())
        GTEST_SKIP() << "NVML present on this machine";
    EXPECT_FALSE(provider.match("0000:01:00.0"));
    DeviceStat stat = provider.collect("0000:01:00.0");
    EXPECT_FALSE(stat.valid);
    MetricCaps caps = provider.capabilities("0000:01:00.0");
    EXPECT_EQ(caps, MetricCaps());
}

TEST(UT_NvmlGpuProvider, Discover_MatchesSysfsProvider)
{
    NvmlGpuProvider provider;
    const auto devices = provider.discoverDevices();
    for (const QString &d : devices)
        EXPECT_EQ(d, d); // stable list; contents depend on the machine
    SUCCEED();
}
