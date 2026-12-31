// Copyright (C) 2019-2026 ~ 2021 Uniontech Software Technology Co.,Ltd.
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CHART_VIEW_WIDGET_H
#define CHART_VIEW_WIDGET_H

#include <QWidget>
#include <QVariant>
#include <QPainterPath>
#include <QPixmap>
#include <QByteArray>
#include <QList>
#include <QString>
#include <QColor>

class ChartViewWidget : public QWidget
{
    Q_OBJECT

public:
    enum ChartViewTypes {
        MEM_CHART,      //内存
        NET_CHART,      //网络
        BLOCK_CHART     //磁盘
    };
    explicit ChartViewWidget(ChartViewWidget::ChartViewTypes types, QWidget *parent = nullptr);


public:
    void setData1Color(const QColor &color);
    void addData1(const QVariant &data);

    void setData2Color(const QColor &color);
    void addData2(const QVariant &data);

    void setSpeedAxis(bool speed);

    void setMaxDataCount(int count);
    void setThresholdValue(int value);
    void setThresholdVisible(bool visible);

    void setCrosshairEnabled(bool enabled);

    // Set the Y-axis title text (empty string hides the in-chart axis label)
    void setAxisTitle(const QString &text);
    void setPaused(bool paused);
    void setZoomEnabled(bool enabled);
    QByteArray exportCsv() const;
    QPixmap exportPng() const;
    void setDataInvalid(int dataIndex);

    // Set labels for data channels (used in crosshair overlay and CSV export)
    void setData1Label(const QString &label);
    void setData2Label(const QString &label);

    // Export with enhanced metadata (BOM, timestamps, view name)
    QByteArray exportCsvEnhanced(const QString &viewName, int sampleInterval) const;
    QPixmap exportPngEnhanced(const QString &viewName, int monitorDuration, int sampleInterval) const;

    // Reset zoom to default
    void resetZoom();

    // Set linked charts for crosshair synchronization
    void setLinkedCharts(QList<ChartViewWidget *> charts) { m_linkedCharts = charts; }

    // Get data list for export
    QList<QVariant> data1List() const { return m_listData1; }
    QList<QVariant> data2List() const { return m_listData2; }

    // Clear the history curves (used when switching device)
    void clearData();

    // Pin the Y axis upper bound instead of auto scaling with the data (percentage curves)
    void setFixedMaxData(qreal max);

    // Multi-series overlay mode (comprehensive monitor)
    struct ChartSeries {
        QString key;
        QColor color;
        QString label;
        QList<QVariant> data;
        QList<QVariant> rawData;
        QList<bool> invalid;
        bool visible = true;
        bool useRawInTooltip = false;
    };
    void setMultiSeriesMode(bool enabled);
    void addSeries(const QString &key, const QColor &color, const QString &label);
    void removeSeries(const QString &key);
    void setSeriesVisible(const QString &key, bool visible);
    void addSeriesData(const QString &key, const QVariant &data, bool invalid = false, const QVariant &rawData = QVariant());
    void clearSeriesData();
    QList<ChartSeries> seriesList() const { return m_series; }
    void setSeriesValueSuffix(const QString &suffix) { m_seriesValueSuffix = suffix; }
    void setSeriesUseRawTooltip(const QString &key, bool enabled);

protected:
    void paintEvent(QPaintEvent *);
    void resizeEvent(QResizeEvent *event);
    void mouseMoveEvent(QMouseEvent *event) Q_DECL_OVERRIDE;
    void mousePressEvent(QMouseEvent *event) Q_DECL_OVERRIDE;
    void mouseReleaseEvent(QMouseEvent *event) Q_DECL_OVERRIDE;
    void leaveEvent(QEvent *event) Q_DECL_OVERRIDE;

private slots:
    void changeFont(const QFont &font);
    void changeTheme();

private:
    void drawBackPixmap();
    void drawData1(QPainter *painter);
    void drawData2(QPainter *painter);
    void drawData3(QPainter *painter);
    void drawAxisText(QPainter *painter);
    void drawMultiSeries(QPainter *painter);
    void drawMultiSeriesTooltip(QPainter *painter);


    void getPainterPathByData(const QList<QVariant> &listData, QPainterPath &path,  QVariant maxYvalue);

private:
    int gridSize = 10;

    QString m_axisTitle = {"100%"};

    QFont m_textfont;
    QPixmap m_backPixmap = QPixmap();

    QRect m_chartRect;
    QColor m_data1Color = {"#00C5C0"};
    QColor m_data2Color = {"#FEDF19"};

    bool  m_speedAxis = false;

    QVariant m_maxData  = 1;
    QVariant m_maxData1 = 1;
    QVariant m_maxData2 = 1;
    qreal m_fixedMaxData = 0.0;   // > 0 disables auto scaling

    QList<QVariant> m_listData1;
    QList<QVariant> m_listData2;

    int m_maxDataCount = 30;
    int m_thresholdValue = 90;
    bool m_thresholdVisible = false;

    ChartViewTypes m_viewType = ChartViewTypes::MEM_CHART;  // 图表界面类型

    bool m_crosshairEnabled = false;
    bool m_paused = false;
    bool m_zoomEnabled = false;
    int m_crosshairX = -1;
    int m_crosshairY = -1;
    bool m_data1Invalid = false;
    bool m_data2Invalid = false;
    double m_zoomFactor = 1.0;
    int m_zoomStart = 0;
    int m_zoomEnd = 0;
    bool m_dragging = false;
    int m_dragStartX = 0;

    QString m_data1Label;
    QString m_data2Label;
    QList<ChartViewWidget *> m_linkedCharts;
    bool m_zoomApplied = false;

    bool m_multiSeriesMode = false;
    QList<ChartSeries> m_series;
    QString m_seriesValueSuffix;
};

#endif // CHART_VIEW_WIDGET_H
