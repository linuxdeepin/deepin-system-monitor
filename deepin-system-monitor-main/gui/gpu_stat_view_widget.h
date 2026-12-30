// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GPU_STAT_VIEW_WIDGET_H
#define GPU_STAT_VIEW_WIDGET_H

#include <QWidget>
#include <QPainter>
#include <QPainterPath>

class ChartViewWidget;
class GPUInfoModel;
class QLabel;

class GPUStatViewWidget : public QWidget
{
    Q_OBJECT
public:
    explicit GPUStatViewWidget(GPUInfoModel *model, QWidget *parent = nullptr);
    ~GPUStatViewWidget() override;

    void setThresholdVisible(bool visible);
    void setThresholdValue(int value);
    void setMaxDataCount(int count);

    // Multi-GPU: switch the shown device
    void setDeviceIndex(int index);
    int deviceIndex() const { return m_deviceIndex; }

public slots:
    void updateStat();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    GPUInfoModel *m_model;
    ChartViewWidget *m_chart1;
    ChartViewWidget *m_chart2;
    QLabel *m_chart1Title;
    QLabel *m_chart2Title;
    QList<qreal> m_utilizationData;
    QList<qreal> m_memUsageData;
    int m_maxDataCount = 30;
    int m_deviceIndex = 0;
};

#endif // GPU_STAT_VIEW_WIDGET_H
