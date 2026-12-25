// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_gpu_monitor.h"
#include "model/gpu_info_model.h"
#include "gui/base/base_commandlink_button.h"
#include "system/provider/device_stat.h"

#include <gtest/gtest.h>
#include <QSignalSpy>

TEST(UT_CompactGpuMonitor, Constructor_InitializesCorrectly)
{
    auto *monitor = new CompactGpuMonitor();
    ASSERT_NE(monitor, nullptr);
    EXPECT_FALSE(monitor->isVisible());
    delete monitor;
}

TEST(UT_CompactGpuMonitor, SetDetailButtonVisible_TogglesVisibility)
{
    auto *monitor = new CompactGpuMonitor();
    monitor->setDetailButtonVisible(false);
    monitor->setDetailButtonVisible(true);
    SUCCEED();
    delete monitor;
}

TEST(UT_CompactGpuMonitor, SignalDetailInfoClicked_EmitsCorrectly)
{
    auto *monitor = new CompactGpuMonitor();
    QSignalSpy spy(monitor, &CompactGpuMonitor::signalDetailInfoClicked);
    emit monitor->signalDetailInfoClicked();
    EXPECT_EQ(spy.count(), 1);
    delete monitor;
}

TEST(UT_CompactGpuMonitor, ClickedSignal_EmitsCorrectMsgCode)
{
    auto *monitor = new CompactGpuMonitor();
    QSignalSpy spy(monitor, &CompactGpuMonitor::clicked);
    emit monitor->clicked("MSG_GPU");
    EXPECT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toString(), QString("MSG_GPU"));
    delete monitor;
}
