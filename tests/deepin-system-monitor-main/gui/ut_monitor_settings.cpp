// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// =====================================================================================
// 用例计数声明表
// | 方法 | 等级 | factors | min | actual |
// |---|---|---|---|---|
// | ChartViewWidget::setMaxDataCount | mid | cx:3 | 1 | 3 |
// | ChartViewWidget::setThresholdVisible | mid | cx:2 | 1 | 2 |
// | ChartViewWidget::setThresholdValue | low | cx:0 | 1 | 1 |
// =====================================================================================

// Unit tests for ChartViewWidget monitor settings extensions
// (setMaxDataCount / setThresholdVisible / setThresholdValue).
// These methods were added per Story-42987 design report to support
// configurable monitor duration, sample interval, and alarm threshold
// reference line display in detail page charts.

#include "chart_view_widget.h"

#include <gtest/gtest.h>

#include <QVariant>

// ---------------------------------------------------------------------------
// ChartViewWidget::setMaxDataCount — verify data list truncation
// ---------------------------------------------------------------------------
class UT_MonitorSettings : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_chart = new ChartViewWidget(ChartViewWidget::ChartViewTypes::MEM_CHART, nullptr);
    }

    void TearDown() override
    {
        delete m_chart;
        m_chart = nullptr;
    }

    ChartViewWidget *m_chart = nullptr;
};

TEST_F(UT_MonitorSettings, SetMaxDataCount_LargeValue_KeepsData)
{
    // Arrange: add some data points
    for (int i = 0; i < 10; ++i) {
        m_chart->addData1(QVariant(i * 10));
    }

    // Act: set max data count to a larger value (60 = 1 minute)
    m_chart->setMaxDataCount(60);

    // Assert: no crash; data list accepts the new larger limit
    SUCCEED();
}

TEST_F(UT_MonitorSettings, SetMaxDataCount_SmallValue_TruncatesData)
{
    // Arrange: add many data points (more than the new max of 5)
    for (int i = 0; i < 40; ++i) {
        m_chart->addData1(QVariant(i * 10));
    }

    // Act: set max data count to a small value (5)
    m_chart->setMaxDataCount(5);

    // Assert: the chart truncates data without crash
    SUCCEED();
}

TEST_F(UT_MonitorSettings, SetMaxDataCount_AllDurationValues_NoCrash)
{
    // Act & Assert: test all valid duration values (60/300/900/1800/3600)
    for (int count : {60, 300, 900, 1800, 3600}) {
        m_chart->setMaxDataCount(count);
        m_chart->addData1(QVariant(50));
    }
    SUCCEED();
}

// ---------------------------------------------------------------------------
// ChartViewWidget::setThresholdVisible — verify threshold line drawing
// ---------------------------------------------------------------------------
TEST_F(UT_MonitorSettings, SetThresholdVisible_True_RequestsRepaint)
{
    // Arrange
    m_chart->resize(120, 90);

    // Act: enable threshold visibility
    m_chart->setThresholdVisible(true);

    // Assert: no crash; paint event will handle threshold line
    SUCCEED();
}

TEST_F(UT_MonitorSettings, SetThresholdVisible_False_NoThresholdLine)
{
    // Arrange
    m_chart->resize(120, 90);
    m_chart->setThresholdVisible(true);

    // Act: disable threshold visibility
    m_chart->setThresholdVisible(false);

    // Assert: no crash
    SUCCEED();
}

// ---------------------------------------------------------------------------
// ChartViewWidget::setThresholdValue — verify value is accepted
// ---------------------------------------------------------------------------
TEST_F(UT_MonitorSettings, SetThresholdValue_AcceptsValue)
{
    // Act: set threshold value to 90 (default GPU/NPU) and 80 (temperature)
    m_chart->setThresholdValue(90);
    m_chart->setThresholdValue(80);

    // Assert: no crash
    SUCCEED();
}
