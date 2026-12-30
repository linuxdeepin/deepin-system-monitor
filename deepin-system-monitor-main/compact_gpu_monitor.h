// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COMPACT_GPU_MONITOR_H
#define COMPACT_GPU_MONITOR_H

#include <QWidget>
#include <QPainterPath>

#include "system/provider/device_stat.h"

class GPUInfoModel;

class CompactGpuMonitor : public QWidget
{
    Q_OBJECT

public:
    explicit CompactGpuMonitor(QWidget *parent = nullptr);
    // deviceIndex: which GPU this card represents (multi-GPU sidebars)
    explicit CompactGpuMonitor(int deviceIndex, QWidget *parent = nullptr);
    ~CompactGpuMonitor();

    int deviceIndex() const { return m_deviceIndex; }

signals:
    void clicked(QString msgCode);

public slots:
    void updateStatus();

protected:
    void paintEvent(QPaintEvent *event) Q_DECL_OVERRIDE;
    void resizeEvent(QResizeEvent *event) Q_DECL_OVERRIDE;
    void mouseReleaseEvent(QMouseEvent *ev) Q_DECL_OVERRIDE;
    void mouseMoveEvent(QMouseEvent *event) Q_DECL_OVERRIDE;

private:
    void changeFont(const QFont &font);

private:
    QList<qreal> m_utilizationData;
    QList<qreal> m_memUsageData;
    int gridSize = 10;
    int pointsNumber = 25;
    int waveformRenderPadding = 20;
    int pointerRadius = 6;

    QFont m_titleFont;
    QFont m_statFont;

    GPUInfoModel *m_model;
    int m_deviceIndex = 0;
    bool m_visible = false;
    core::system::DeviceStat m_currentStat;
};

#endif // COMPACT_GPU_MONITOR_H
