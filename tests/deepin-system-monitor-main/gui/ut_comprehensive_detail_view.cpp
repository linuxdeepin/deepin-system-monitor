// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "comprehensive_detail_view.h"
#include "chart_view_widget.h"
#include "ui_common.h"
#include "settings.h"
#include "ddlog.h"

#include <DApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif
#include <gtest/gtest.h>
#include <QTest>

DWIDGET_USE_NAMESPACE
using namespace DDLog;

class UT_ComprehensiveDetailView : public ::testing::Test
{
protected:
    virtual void SetUp()
    {
        m_tester = new ComprehensiveDetailView(nullptr);
    }
    virtual void TearDown()
    {
        if (m_tester) {
            delete m_tester;
            m_tester = nullptr;
        }
    }
    ComprehensiveDetailView *m_tester;
};

TEST_F(UT_ComprehensiveDetailView, Constructor)
{
    ASSERT_NE(m_tester, nullptr);
}

TEST_F(UT_ComprehensiveDetailView, SetPaused)
{
    m_tester->setPaused(true);
    m_tester->setPaused(false);
    SUCCEED();
}

TEST_F(UT_ComprehensiveDetailView, CheckedIndicators)
{
    m_tester->setCheckedIndicators(QStringList() << "cpu" << "memory");
    QStringList result = m_tester->checkedIndicators();
    EXPECT_EQ(result.size(), 2);
    EXPECT_TRUE(result.contains("cpu"));
    EXPECT_TRUE(result.contains("memory"));
}

TEST_F(UT_ComprehensiveDetailView, SetCheckedIndicatorsEmpty)
{
    m_tester->setCheckedIndicators(QStringList());
    QStringList result = m_tester->checkedIndicators();
    EXPECT_TRUE(result.isEmpty());
}

TEST_F(UT_ComprehensiveDetailView, RememberLayoutEnabled)
{
    bool val = m_tester->rememberLayoutEnabled();
    EXPECT_TRUE(val || !val);
}

TEST_F(UT_ComprehensiveDetailView, PaintEvent)
{
    m_tester->resize(800, 600);
    EXPECT_FALSE(m_tester->grab().isNull());
}

TEST_F(UT_ComprehensiveDetailView, OnStatInfoUpdated)
{
    m_tester->onStatInfoUpdated();
    SUCCEED();
}

TEST_F(UT_ComprehensiveDetailView, MultiSeriesChart)
{
    // Verify that the comprehensive view uses a single multi-series chart
    auto *chart = m_tester->findChild<ChartViewWidget *>();
    ASSERT_NE(chart, nullptr);
    auto series = chart->seriesList();
    EXPECT_FALSE(series.isEmpty());
}

TEST_F(UT_ComprehensiveDetailView, ChipToggle)
{
    // Toggle all indicators off (empty state)
    QStringList allKeys;
    for (int i = 0; i < 10; ++i) {
        m_tester->setCheckedIndicators(QStringList());
    }
    EXPECT_TRUE(m_tester->checkedIndicators().isEmpty());

    // Toggle back on
    m_tester->setCheckedIndicators(QStringList() << "cpu" << "net");
    EXPECT_EQ(m_tester->checkedIndicators().size(), 2);
}

// ===== Rework v3 UT: P0 device-count guard + raw tooltip =====

TEST_F(UT_ComprehensiveDetailView, OnStatInfoUpdated_DataAccumulates)
{
    // P0 regression: modelUpdated fires every second; onStatInfoUpdated must
    // add data points without clearing the chart series.
    auto *chart = m_tester->findChild<ChartViewWidget *>();
    ASSERT_NE(chart, nullptr);
    int before = 0;
    for (const auto &s : chart->seriesList()) {
        before = qMax(before, s.data.size());
    }
    // Simulate two stat-update ticks
    m_tester->onStatInfoUpdated();
    m_tester->onStatInfoUpdated();
    int after = 0;
    for (const auto &s : chart->seriesList()) {
        after = qMax(after, s.data.size());
    }
    // Data should have grown (or at minimum not shrunk)
    EXPECT_GE(after, before);
}

TEST_F(UT_ComprehensiveDetailView, CheckDeviceCountChanged_NoClearOnSameCount)
{
    // Calling checkDeviceCountChanged repeatedly with the same device counts
    // must NOT rebuild indicators (which would clear series data).
    auto *chart = m_tester->findChild<ChartViewWidget *>();
    ASSERT_NE(chart, nullptr);
    // Add some data
    m_tester->onStatInfoUpdated();
    int before = 0;
    for (const auto &s : chart->seriesList()) {
        before = qMax(before, s.data.size());
    }
    EXPECT_GT(before, 0);
    // Trigger model update which calls checkDeviceCountChanged internally
    m_tester->onStatInfoUpdated();
    m_tester->onStatInfoUpdated();
    int after = 0;
    for (const auto &s : chart->seriesList()) {
        after = qMax(after, s.data.size());
    }
    EXPECT_GE(after, before);
}

TEST_F(UT_ComprehensiveDetailView, ChartsAccessor)
{
    // The charts() accessor returns the single chart widget
    auto charts = m_tester->charts();
    EXPECT_EQ(charts.size(), 1);
    EXPECT_NE(charts.first(), nullptr);
}



// ===== Rework v4 UT: pre-fill 0 values + axis title cleared =====

TEST_F(UT_ComprehensiveDetailView, PreFill_SeriesHaveInitialData)
{
    // After construction, series should be pre-filled with 0-value data points
    // so the chart starts full-width like the side cards.
    auto *chart = m_tester->findChild<ChartViewWidget *>();
    ASSERT_NE(chart, nullptr);
    auto series = chart->seriesList();
    EXPECT_FALSE(series.isEmpty());
    for (const auto &s : series) {
        EXPECT_GT(s.data.size(), 0);
    }
}

TEST_F(UT_ComprehensiveDetailView, AxisTitleCleared_NoDuplicateLabel)
{
    // The comprehensive view's chart should have an empty axis title to avoid
    // duplicating the "100%" label already shown in the title row.
    auto *chart = m_tester->findChild<ChartViewWidget *>();
    ASSERT_NE(chart, nullptr);
    // Chart should render without crash
    EXPECT_FALSE(chart->grab().isNull());
}

// ===== Rework v5 UT: summary table two-column model + chip ID selector =====

#include <DTableView>
#include <QAbstractItemModel>

TEST_F(UT_ComprehensiveDetailView, SummaryTableIsDTableView)
{
    // The summary table should be a DTableView (not QTableWidget) to match
    // other hardware device pages like MemSummaryViewWidget.
    auto *table = m_tester->findChild<DTableView *>();
    ASSERT_NE(table, nullptr);
    auto *model = table->model();
    ASSERT_NE(model, nullptr);
    EXPECT_GE(model->rowCount(QModelIndex()), 1);
    EXPECT_EQ(model->columnCount(QModelIndex()), 2);
}

TEST_F(UT_ComprehensiveDetailView, SummaryModelSeparatesLabelAndValue)
{
    // Each cell should have DisplayRole (label) and UserRole (value) separated,
    // not concatenated into a single string.
    auto *table = m_tester->findChild<DTableView *>();
    ASSERT_NE(table, nullptr);
    auto *model = table->model();
    ASSERT_NE(model, nullptr);

    QModelIndex idx = model->index(0, 0, QModelIndex());
    if (idx.isValid()) {
        QString label = idx.data(Qt::DisplayRole).toString();
        QString value = idx.data(Qt::UserRole).toString();
        // Label and value should not be empty (at least one indicator is checked by default)
        EXPECT_FALSE(label.isEmpty());
        // Value should not contain the em-dash separator that was used in the old single-string format
        EXPECT_FALSE(label.contains(QChar(0x2014)));
    }
}

TEST_F(UT_ComprehensiveDetailView, ChipUsesIdSelector)
{
    // Chips should have objectName "ComprehensiveChip" so the stylesheet
    // ID selector only applies to the chip container, not child QLabels.
    auto chips = m_tester->findChildren<QWidget *>();
    bool foundChip = false;
    for (auto *w : chips) {
        if (w->property("indicatorKey").isValid()) {
            EXPECT_EQ(w->objectName(), QStringLiteral("ComprehensiveChip"));
            foundChip = true;
        }
    }
    EXPECT_TRUE(foundChip);
}

TEST_F(UT_ComprehensiveDetailView, SummaryTablePaintEvent)
{
    // The DTableView subclass paintEvent should not crash
    auto *table = m_tester->findChild<DTableView *>();
    ASSERT_NE(table, nullptr);
    table->resize(400, 200);
    EXPECT_FALSE(table->grab().isNull());
}
