// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PERFORMANCE_MONITOR_PAGE_H
#define PERFORMANCE_MONITOR_PAGE_H

#include "ui_common.h"

#include <DFrame>
#include <DStackedWidget>
#include <DLabel>
#include <DButtonBox>

DWIDGET_USE_NAMESPACE

class MonitorCompactView;
class MonitorExpandView;
class DetailViewStackedWidget;
class Settings;

/**
 * @brief Performance monitor page — hosts the monitor views and detail pages
 *        migrated from the left side bar of the original process page.
 */
class PerformanceMonitorPage : public DFrame
{
    Q_OBJECT

public:
    explicit PerformanceMonitorPage(DWidget *parent = nullptr);
    ~PerformanceMonitorPage();

    void initUI();
    void initConnections();

public Q_SLOTS:
    void switchDisplayMode(int mode);

private Q_SLOTS:
    void onLoadLeftDataWidgetDelay();
    void onDetailWidgetChanged(int index);

private:
    Settings *m_settings = nullptr;
    DStackedWidget *m_views = nullptr;
    DetailViewStackedWidget *m_rightStackView = nullptr;
    MonitorExpandView *m_expandView = nullptr;
    MonitorCompactView *m_compactView = nullptr;
    DLabel *m_titleLabel = nullptr;
};

#endif  // PERFORMANCE_MONITOR_PAGE_H
