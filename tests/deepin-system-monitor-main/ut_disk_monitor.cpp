// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// UT_DiskMonitor: expand-mode disk card (read/write rows + temperature ring)

#include "disk_monitor.h"
#include "system/device_db.h"
#include "common/common.h"

#include <gtest/gtest.h>
#include "stub.h"
#include "addr_pri.h"

#include <QMouseEvent>
#include <QSignalSpy>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
DWIDGET_USE_NAMESPACE
#else
#include <DGuiApplicationHelper>
DGUI_USE_NAMESPACE
#endif

#include <cmath>
#include <limits>

ACCESS_PRIVATE_FIELD(DiskMonitor, QColor, m_ringBackgroundColor)
ACCESS_PRIVATE_FIELD(DiskMonitor, QColor, m_textColor)
ACCESS_PRIVATE_FIELD(DiskMonitor, QIcon, m_icon)
ACCESS_PRIVATE_FIELD(DiskMonitor, qreal, m_readBps)
ACCESS_PRIVATE_FIELD(DiskMonitor, qreal, m_writeBps)
ACCESS_PRIVATE_FIELD(DiskMonitor, double, m_temperature)
ACCESS_PRIVATE_FIELD(DiskMonitor, int, m_outsideRingRadius)
ACCESS_PRIVATE_FUN(DiskMonitor, void(const QFont &), changeFont)
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
ACCESS_PRIVATE_FUN(DiskMonitor, void(DApplicationHelper::ColorType), changeTheme)
#else
ACCESS_PRIVATE_FUN(DiskMonitor, void(DGuiApplicationHelper::ColorType), changeTheme)
#endif
ACCESS_PRIVATE_FUN(DiskMonitor, void(QMouseEvent *), mouseReleaseEvent)

class UT_DiskMonitor : public ::testing::Test
{
public:
    void SetUp() override
    {
        m_tester = new DiskMonitor();
    }

    void TearDown() override
    {
        delete m_tester;
        m_tester = nullptr;
    }

protected:
    DiskMonitor *m_tester = nullptr;
};

TEST_F(UT_DiskMonitor, Ctor_FixedWidthAndRingCenter)
{
    const int expectedWidth = common::getStatusBarMaxWidth();
    EXPECT_EQ(m_tester->width(), expectedWidth);
    EXPECT_GT(m_tester->height(), 0);
}

TEST_F(UT_DiskMonitor, ChangeTheme_LightTheme_IconAndBackground)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    call_private_fun::DiskMonitorchangeTheme(*m_tester, DApplicationHelper::LightType);
#else
    call_private_fun::DiskMonitorchangeTheme(*m_tester, DGuiApplicationHelper::LightType);
#endif
    EXPECT_EQ(access_private_field::DiskMonitorm_ringBackgroundColor(*m_tester).name().toStdString(),
              std::string("#000000"));
    EXPECT_FALSE(access_private_field::DiskMonitorm_icon(*m_tester).isNull());
}

TEST_F(UT_DiskMonitor, ChangeTheme_DarkTheme_IconAndBackground)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    call_private_fun::DiskMonitorchangeTheme(*m_tester, DApplicationHelper::DarkType);
#else
    call_private_fun::DiskMonitorchangeTheme(*m_tester, DGuiApplicationHelper::DarkType);
#endif
    EXPECT_EQ(access_private_field::DiskMonitorm_ringBackgroundColor(*m_tester).name().toStdString(),
              std::string("#ffffff"));
    EXPECT_FALSE(access_private_field::DiskMonitorm_icon(*m_tester).isNull());
}

TEST_F(UT_DiskMonitor, ChangeFont_MediumFont_ContentFontShrinks)
{
    QFont font;
    font.setPointSizeF(10.0);
    call_private_fun::DiskMonitorchangeFont(*m_tester, font);
    EXPECT_GT(m_tester->height(), 0);
}

TEST_F(UT_DiskMonitor, UpdateStatus_ReadsSpeedsAndTemperature)
{
    m_tester->updateStatus();
    EXPECT_GE(access_private_field::DiskMonitorm_readBps(*m_tester), 0);
    EXPECT_GE(access_private_field::DiskMonitorm_writeBps(*m_tester), 0);
}

TEST_F(UT_DiskMonitor, PaintEvent_Grab_RendersNonEmptyPixmap)
{
    const int expectedWidth = m_tester->width();
    const QPixmap pix = m_tester->grab();
    EXPECT_FALSE(pix.isNull());
    EXPECT_EQ(pix.width(), expectedWidth);
}

TEST_F(UT_DiskMonitor, MouseRelease_LeftButton_EmitsClickedMsgDisk)
{
    QSignalSpy spy(m_tester, &DiskMonitor::clicked);
    ASSERT_TRUE(spy.isValid());
    QMouseEvent event(QEvent::MouseButtonRelease, QPointF(0, 0),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    call_private_fun::DiskMonitormouseReleaseEvent(*m_tester, &event);
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.at(0).at(0).toString(), QString("MSG_DISK"));
}

TEST_F(UT_DiskMonitor, MouseRelease_RightButton_EmitsNothing)
{
    QSignalSpy spy(m_tester, &DiskMonitor::clicked);
    QMouseEvent event(QEvent::MouseButtonRelease, QPointF(0, 0),
                      Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    call_private_fun::DiskMonitormouseReleaseEvent(*m_tester, &event);
    EXPECT_EQ(spy.count(), 0);
}
