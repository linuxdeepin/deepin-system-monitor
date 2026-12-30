// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DISKMONITOR_H
#define DISKMONITOR_H

#include <QIcon>
#include <QWidget>

#include <limits>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
DWIDGET_USE_NAMESPACE
#else
#include <DGuiApplicationHelper>
DGUI_USE_NAMESPACE
#endif

/**
 * @brief Expand-mode disk card: read / write summary rows plus a temperature ring.
 */
class DiskMonitor : public QWidget
{
    Q_OBJECT

public:
    explicit DiskMonitor(QWidget *parent = nullptr);
    ~DiskMonitor() override;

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

private:
    QIcon m_icon;

    QColor m_readColor {"#8F88FF"};
    QColor m_writeColor {"#6AD787"};
    QColor m_ringColor {"#00C5C0"};
    QColor m_ringBackgroundColor;
    QColor m_textColor;
    QColor m_ltextColor;
    QColor m_summaryColor;

    double m_ringBackgroundOpacity = 0.1;
    double m_ringForegroundOpacity = 1.0;

    int m_ringCenterPointerX = 0;
    int m_ringCenterPointerY = 77;
    int m_outsideRingRadius = 48;
    int m_ringWidth = 6;

    qreal m_readBps = 0;
    qreal m_writeBps = 0;
    double m_temperature = std::numeric_limits<double>::quiet_NaN();

    QFont m_titleFont;
    QFont m_contentFont;
    QFont m_subContentFont;
    QFont m_percentFont;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    DApplicationHelper::ColorType m_themeType;
#else
    DGuiApplicationHelper::ColorType m_themeType;
#endif
};

#endif // DISKMONITOR_H
