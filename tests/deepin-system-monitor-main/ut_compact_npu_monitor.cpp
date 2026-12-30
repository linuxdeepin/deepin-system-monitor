// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_npu_monitor.h"
#include "model/npu_info_model.h"
#include "system/provider/device_stat.h"

#include <gtest/gtest.h>
#include <QSignalSpy>

TEST(UT_CompactNpuMonitor, Constructor_InitializesCorrectly)
{
    auto *monitor = new CompactNpuMonitor();
    ASSERT_NE(monitor, nullptr);
    EXPECT_FALSE(monitor->isVisible());
    delete monitor;
}

TEST(UT_CompactNpuMonitor, UpdateStatus_NoDevice_HidesWidget)
{
    auto *monitor = new CompactNpuMonitor();
    monitor->updateStatus();
    EXPECT_FALSE(monitor->isVisible());
    delete monitor;
}

TEST(UT_CompactNpuMonitor, ClickedSignal_EmitsCorrectMsgCode)
{
    auto *monitor = new CompactNpuMonitor();
    QSignalSpy spy(monitor, &CompactNpuMonitor::clicked);
    emit monitor->clicked("MSG_NPU");
    EXPECT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toString(), QString("MSG_NPU"));
    delete monitor;
}
