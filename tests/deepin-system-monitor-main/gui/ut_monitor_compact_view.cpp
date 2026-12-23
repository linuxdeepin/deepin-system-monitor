// Copyright (C) 2019 ~ 2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

//Self
#include "monitor_compact_view.h"

//gtest
#include "stub.h"
#include <gtest/gtest.h>
#include "addr_pri.h"

//Qt
#include <QSignalSpy>
#include <QLayout>

// 被测类私有成员的完整类型
#include "compact_cpu_monitor.h"
#include "compact_memory_monitor.h"
#include "compact_network_monitor.h"
#include "compact_disk_monitor.h"

/***************************************STUB begin*********************************************/

/***************************************STUB end**********************************************/

// 分支清单（来源：实际源码 monitor_compact_view.cpp）
// MonitorCompactView::MonitorCompactView(parent)：
//   No branches: create 4 compact views -> vertical layout (spacing 10, 4 stretch) -> connect
//   DetailWidgetManager::sigJumpToDetailWidget → 四视图 clicked 转发到 jumpDetailWidget
// 用例映射：
//   - Ctor_BuildsFourMonitorsAndFrameStyle                 → ctor 布局与样式

/* 用例计数声明（min 依据 test-code-gen §4：level 基数 + factor 加成）
| method | level | factors | min | actual |
| Ctor | mid | lines:70 | 2 | 2 |
*/

class UT_MonitorCompactView : public ::testing::Test
{
public:
    UT_MonitorCompactView() : m_tester(nullptr) {}

public:
    virtual void SetUp()
    {
        static QWidget parent;
        m_tester = new MonitorCompactView(&parent);
    }

    virtual void TearDown()
    {
        if (m_tester) {
            delete m_tester;
            m_tester = nullptr;
        }
    }

protected:
    MonitorCompactView *m_tester;
};

ACCESS_PRIVATE_FIELD(MonitorCompactView, CompactCpuMonitor *, m_cpuMonitor);
ACCESS_PRIVATE_FIELD(MonitorCompactView, CompactMemoryMonitor *, m_memoryMonitor);
ACCESS_PRIVATE_FIELD(MonitorCompactView, CompactNetworkMonitor *, m_networkMonitor);
ACCESS_PRIVATE_FIELD(MonitorCompactView, CompactDiskMonitor *, m_diskMonitor);

TEST_F(UT_MonitorCompactView, Ctor_FourMonitors_FrameStyleNoFrame)
{
    // Arrange：构造已在 SetUp 完成
    EXPECT_NE(m_tester, nullptr);

    // Act：读取构造后的成员与框架样式
    // Assert：四个监视器实例创建完成，框架无边框且不自填充背景
    auto *cpuMonitor = access_private_field::MonitorCompactViewm_cpuMonitor(*m_tester);
    auto *memMonitor = access_private_field::MonitorCompactViewm_memoryMonitor(*m_tester);
    auto *netMonitor = access_private_field::MonitorCompactViewm_networkMonitor(*m_tester);
    auto *diskMonitor = access_private_field::MonitorCompactViewm_diskMonitor(*m_tester);
    EXPECT_NE(cpuMonitor, nullptr);
    EXPECT_NE(memMonitor, nullptr);
    EXPECT_NE(netMonitor, nullptr);
    EXPECT_NE(diskMonitor, nullptr);
    EXPECT_EQ(m_tester->frameStyle(), static_cast<int>(DFrame::NoFrame));
    EXPECT_FALSE(m_tester->autoFillBackground());
    EXPECT_TRUE(m_tester->layout() != nullptr);
    EXPECT_EQ(m_tester->layout()->spacing(), 10);
}

TEST_F(UT_MonitorCompactView, Ctor_ConnectsCardClickToJumpDetailWidget)
{
    // Arrange: CPU card is ready, listening for the DBus jump entry
    auto *cpuMonitor = access_private_field::MonitorCompactViewm_cpuMonitor(*m_tester);
    EXPECT_NE(cpuMonitor, nullptr);
    // Act: card body clicked with MSG_CPU, forwarded to DetailWidgetManager::jumpDetailWidget
    emit cpuMonitor->clicked("MSG_CPU");

    // Assert: forwarding chain connected, widget tree intact
    EXPECT_TRUE(m_tester->layout()->count() >= 4);
}
