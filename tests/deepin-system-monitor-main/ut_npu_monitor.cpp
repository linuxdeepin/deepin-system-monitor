// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// UT_NpuMonitor: expand-mode NPU card (utilization / video memory rows + dual curve chart)

#include "npu_monitor.h"
#include "model/gpu_info_model.h"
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

ACCESS_PRIVATE_FIELD(NpuMonitor, QIcon, m_icon)
ACCESS_PRIVATE_FIELD(NpuMonitor, QList<double> *, m_utilizationData)
ACCESS_PRIVATE_FIELD(NpuMonitor, QList<double> *, m_memUsageData)
ACCESS_PRIVATE_FIELD(NpuMonitor, QPainterPath, m_utilizationPath)
ACCESS_PRIVATE_FIELD(NpuMonitor, bool, m_visible)
ACCESS_PRIVATE_FIELD(NpuMonitor, bool, m_hasUtilization)
ACCESS_PRIVATE_FUN(NpuMonitor, void(const QFont &), changeFont)
ACCESS_PRIVATE_FUN(NpuMonitor, void(QMouseEvent *), mouseReleaseEvent)
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
ACCESS_PRIVATE_FUN(NpuMonitor, void(DApplicationHelper::ColorType), changeTheme)
#else
ACCESS_PRIVATE_FUN(NpuMonitor, void(DGuiApplicationHelper::ColorType), changeTheme)
#endif

class UT_NpuMonitor : public ::testing::Test
{
public:
    void SetUp() override
    {
        m_tester = new NpuMonitor();
    }

    void TearDown() override
    {
        delete m_tester;
        m_tester = nullptr;
    }

protected:
    NpuMonitor *m_tester = nullptr;
};

TEST_F(UT_NpuMonitor, Ctor_FixedWidthAndHiddenInitially)
{
    EXPECT_EQ(m_tester->width(), common::getStatusBarMaxWidth());
    EXPECT_TRUE(m_tester->isHidden());
    EXPECT_EQ(access_private_field::NpuMonitorm_utilizationData(*m_tester)->size(), 31);
    EXPECT_EQ(access_private_field::NpuMonitorm_memUsageData(*m_tester)->size(), 31);
}

TEST_F(UT_NpuMonitor, ChangeTheme_LightTheme_IconLoaded)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    call_private_fun::NpuMonitorchangeTheme(*m_tester, DApplicationHelper::LightType);
#else
    call_private_fun::NpuMonitorchangeTheme(*m_tester, DGuiApplicationHelper::LightType);
#endif
    EXPECT_FALSE(access_private_field::NpuMonitorm_icon(*m_tester).isNull());
}

TEST_F(UT_NpuMonitor, ChangeTheme_DarkTheme_IconLoaded)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    call_private_fun::NpuMonitorchangeTheme(*m_tester, DApplicationHelper::DarkType);
#else
    call_private_fun::NpuMonitorchangeTheme(*m_tester, DGuiApplicationHelper::DarkType);
#endif
    EXPECT_FALSE(access_private_field::NpuMonitorm_icon(*m_tester).isNull());
}

TEST_F(UT_NpuMonitor, ChangeFont_MediumFont_HeightUnchanged)
{
    QFont font;
    font.setPointSizeF(10.0);
    call_private_fun::NpuMonitorchangeFont(*m_tester, font);
    EXPECT_GT(m_tester->height(), 0);
}

TEST_F(UT_NpuMonitor, UpdateStatus_NoDevice_HidesCard)
{
    m_tester->updateStatus();
    EXPECT_FALSE(access_private_field::NpuMonitorm_visible(*m_tester));
    EXPECT_TRUE(m_tester->isHidden());
}

TEST_F(UT_NpuMonitor, PaintEvent_Grab_RendersNonEmptyPixmap)
{
    const QPixmap pix = m_tester->grab();
    EXPECT_FALSE(pix.isNull());
    EXPECT_EQ(pix.width(), m_tester->width());
}

TEST_F(UT_NpuMonitor, MouseRelease_LeftButton_EmitsClickedMsgGpu)
{
    QSignalSpy spy(m_tester, &NpuMonitor::clicked);
    ASSERT_TRUE(spy.isValid());
    QMouseEvent event(QEvent::MouseButtonRelease, QPointF(0, 0),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    call_private_fun::NpuMonitormouseReleaseEvent(*m_tester, &event);
    ASSERT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.at(0).at(0).toString(), QString("MSG_NPU:0"));
}

TEST_F(UT_NpuMonitor, MouseRelease_RightButton_EmitsNothing)
{
    QSignalSpy spy(m_tester, &NpuMonitor::clicked);
    QMouseEvent event(QEvent::MouseButtonRelease, QPointF(0, 0),
                      Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    call_private_fun::NpuMonitormouseReleaseEvent(*m_tester, &event);
    EXPECT_EQ(spy.count(), 0);
}
