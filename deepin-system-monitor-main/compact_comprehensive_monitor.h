// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COMPACT_COMPREHENSIVE_MONITOR_H
#define COMPACT_COMPREHENSIVE_MONITOR_H

#include <QWidget>
#include <QColor>
#include <QFont>

class CompactComprehensiveMonitor : public QWidget
{
    Q_OBJECT

public:
    explicit CompactComprehensiveMonitor(QWidget *parent = nullptr);
    ~CompactComprehensiveMonitor() override;

    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }

signals:
    void clicked(QString msgCode);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void changeFont(const QFont &font);

    bool m_selected = false;
    bool m_hovered = false;
    QFont m_titleFont;
    QFont m_statFont;
    QFont m_smallFont;
};

#endif // COMPACT_COMPREHENSIVE_MONITOR_H
