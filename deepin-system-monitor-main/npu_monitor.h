// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NPUMONITOR_H
#define NPUMONITOR_H

#include <QIcon>
#include <QWidget>
#include <QPainterPath>

#include "system/provider/device_stat.h"

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
DWIDGET_USE_NAMESPACE
#else
#include <DGuiApplicationHelper>
DGUI_USE_NAMESPACE
#endif

class NPUInfoModel;

/**
 * @brief Expand-mode GPU card: utilization / memory / temperature rows plus a dual curve chart.
 */
class NpuMonitor : public QWidget
{
    Q_OBJECT

public:
    explicit NpuMonitor(QWidget *parent = nullptr);
    // deviceIndex: which NPU this card represents (multi-NPU sidebars)
    explicit NpuMonitor(int deviceIndex, QWidget *parent = nullptr);
    ~NpuMonitor() override;

    int deviceIndex() const { return m_deviceIndex; }

signals:
    void clicked(QString msgCode);

public slots:
    void updateStatus();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *ev) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    void changeTheme(DApplicationHelper::ColorType themeType);
#else
    void changeTheme(DGuiApplicationHelper::ColorType themeType);
#endif
    void changeFont(const QFont &font);
    void getPainterPathByData(QList<double> *listData, QPainterPath &path, qreal maxValue);

private:
    QIcon m_icon;
    NPUInfoModel *m_model = nullptr;

    QList<double> *m_utilizationData = nullptr;
    QList<double> *m_memUsageData = nullptr;
    QPainterPath m_utilizationPath;
    QPainterPath m_memUsagePath;

    QColor m_utilizationColor {"#1094D8"};
    QColor m_memUsageColor {"#F7B300"};
    QColor m_frameColor;
    QColor m_summaryColor;
    QColor m_textColor;
    QColor m_ltextColor;

    QFont m_sectionFont;
    QFont m_contentFont;
    QFont m_subContentFont;

    int m_renderMaxHeight = 20;

    core::system::DeviceStat m_currentStat;
    int m_deviceIndex = 0;
    bool m_visible = false;
    bool m_hasUtilization = false;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    DApplicationHelper::ColorType m_themeType;
#else
    DGuiApplicationHelper::ColorType m_themeType;
#endif
};

#endif // NPUMONITOR_H
