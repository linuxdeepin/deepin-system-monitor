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
    void setPaused(bool paused);
    void setZoomEnabled(bool enabled);
    QByteArray exportCsv() const;
    QPixmap exportPng() const;
    void setDataInvalid(int dataIndex);

    // Clear the history curves (used when switching device)
    void clearData();

    // Pin the Y axis upper bound instead of auto scaling with the data (percentage curves)
    void setFixedMaxData(qreal max);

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

    void setAxisTitle(const QString &text);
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
};

#endif // CHART_VIEW_WIDGET_H
