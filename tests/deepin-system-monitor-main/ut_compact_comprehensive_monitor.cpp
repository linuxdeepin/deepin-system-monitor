// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_comprehensive_monitor.h"
#include "ui_common.h"
#include "ddlog.h"

#include <DApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif
#include <gtest/gtest.h>
#include <QSignalSpy>
#include <QMouseEvent>
#include <QTest>

DWIDGET_USE_NAMESPACE
using namespace DDLog;

class UT_CompactComprehensiveMonitor : public ::testing::Test
{
protected:
    virtual void SetUp()
    {
        m_tester = new CompactComprehensiveMonitor(nullptr);
    }
    virtual void TearDown()
    {
        if (m_tester) {
            delete m_tester;
            m_tester = nullptr;
        }
    }
    CompactComprehensiveMonitor *m_tester;
};

TEST_F(UT_CompactComprehensiveMonitor, Constructor)
{
    ASSERT_NE(m_tester, nullptr);
    EXPECT_FALSE(m_tester->isSelected());
}

TEST_F(UT_CompactComprehensiveMonitor, SetSelected)
{
    m_tester->setSelected(true);
    EXPECT_TRUE(m_tester->isSelected());

    m_tester->setSelected(false);
    EXPECT_FALSE(m_tester->isSelected());
}

TEST_F(UT_CompactComprehensiveMonitor, ClickedSignal)
{
    QSignalSpy spy(m_tester, &CompactComprehensiveMonitor::clicked);
    m_tester->setSelected(true);

    // Simulate mouse click
    QTest::mouseClick(m_tester, Qt::LeftButton, Qt::NoModifier, QPoint(m_tester->width() / 2, m_tester->height() / 2));

    EXPECT_EQ(spy.count(), 1);
    QList<QVariant> args = spy.takeFirst();
    EXPECT_EQ(args.at(0).toString(), MSG_COMP);
}

TEST_F(UT_CompactComprehensiveMonitor, PaintEvent)
{
    m_tester->resize(200, 160);
    m_tester->setSelected(true);
    EXPECT_FALSE(m_tester->grab().isNull());

    m_tester->setSelected(false);
    EXPECT_FALSE(m_tester->grab().isNull());
}
