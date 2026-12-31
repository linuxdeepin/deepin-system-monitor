// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COMPREHENSIVE_DETAIL_VIEW_H
#define COMPREHENSIVE_DETAIL_VIEW_H

#include <DFrame>
#include <DLabel>
#include <DPushButton>
#include <DMenu>
#include <DTableView>

#include <QWidget>
#include <QHash>
#include <QList>
#include <QString>
#include <QColor>

class ChartViewWidget;
class QHBoxLayout;
class QVBoxLayout;
class ComprehensiveSummaryModel;
class QTimer;
class QLabel;

DWIDGET_USE_NAMESPACE

struct IndicatorInfo {
    QString key;
    QString label;
    QColor color;
    bool isPercentage;
    bool isChecked;
};

class ComprehensiveDetailView : public DFrame
{
    Q_OBJECT

public:
    explicit ComprehensiveDetailView(QWidget *parent = nullptr);
    ~ComprehensiveDetailView() override;

    QStringList checkedIndicators() const;
    void setCheckedIndicators(const QStringList &keys);

    void setPaused(bool paused);

    QList<ChartViewWidget *> charts() const { return {m_chart}; }

    bool rememberLayoutEnabled() const;

public slots:
    void onExportCsv();
    void onExportPng();
    void onStatInfoUpdated();

private slots:
    void onChipToggled();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void initUI();
    void rebuildIndicators();
    void updateChartVisibility();
    void updateSummaryTable();
    void persistChecked();
    void updateChartData();
    void checkDeviceCountChanged();
    QString chipStyleSheet(bool checked) const;
    void refreshChipStyles();
    void refreshEmptyStateColor();

    DLabel *m_titleLabel {nullptr};
    DLabel *m_chartTitleLabel {nullptr};
    DLabel *m_windowInfoLabel {nullptr};
    QWidget *m_chipBar {nullptr};
    ChartViewWidget *m_chart {nullptr};
    DTableView *m_summaryTable {nullptr};
    ComprehensiveSummaryModel *m_summaryModel {nullptr};
    QLabel *m_emptyStateLabel {nullptr};

    QList<IndicatorInfo> m_indicators;
    QHash<QString, QWidget *> m_chips;

    bool m_paused {false};
    int m_monitorDuration {60};
    int m_sampleInterval {1};

    QHash<QString, qreal> m_currentValues;
    QHash<QString, qreal> m_peakValues;
    QHash<QString, qreal> m_currentRawValues;
    QHash<QString, qreal> m_peakRawValues;
    QHash<QString, QString> m_extraInfo;

    int m_prevGpuCount {-1};
    int m_prevNpuCount {-1};
};

#endif // COMPREHENSIVE_DETAIL_VIEW_H
