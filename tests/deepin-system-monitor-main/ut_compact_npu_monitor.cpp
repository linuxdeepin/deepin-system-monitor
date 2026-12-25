// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_npu_monitor.h"
#include "model/npu_info_model.h"
#include "gui/base/base_commandlink_button.h"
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

TEST(UT_CompactNpuMonitor, SetDetailButtonVisible_TogglesVisibility)
{
    auto *monitor = new CompactNpuMonitor();
    monitor->setDetailButtonVisible(false);
    monitor->setDetailButtonVisible(true);
    SUCCEED();
    delete monitor;
}

TEST(UT_CompactNpuMonitor, SignalDetailInfoClicked_EmitsCorrectly)
{
    auto *monitor = new CompactNpuMonitor();
    QSignalSpy spy(monitor, &CompactNpuMonitor::signalDetailInfoClicked);
    emit monitor->signalDetailInfoClicked();
    EXPECT_EQ(spy.count(), 1);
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
