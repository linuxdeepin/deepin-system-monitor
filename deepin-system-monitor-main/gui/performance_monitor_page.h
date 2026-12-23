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

#include <QString>

DWIDGET_USE_NAMESPACE

class MonitorCompactView;
class MonitorExpandView;
class DetailViewStackedWidget;
class QShowEvent;
class QHideEvent;

/**
 * @brief Performance monitor page — hosts the monitor views and detail pages
 *        migrated from the left side bar of the original process page.
 *
 * 右侧详情页（CPU/内存/网络/磁盘）改为首次显示本页时才创建：详情页内部按核
 * 创建图表并跟随 modelUpdated 每秒刷新，启动期无条件创建会让从不使用本页的
 * 用户也承担这份开销。离开本页时再释放，恢复「用完即释放」的内存策略。
 */
class PerformanceMonitorPage : public DFrame
{
    Q_OBJECT

public:
    explicit PerformanceMonitorPage(DWidget *parent = nullptr);
    ~PerformanceMonitorPage() override;

    void initUI();
    void initConnections();

    //! 右侧详情页是否已创建（供单元测试与调试观察）
    bool isDetailPageReady() const { return m_detailReady; }

public Q_SLOTS:
    void switchDisplayMode(int mode);

    /*!
     * @brief DBus/托盘等外部入口的详情跳转请求
     *
     * 监控视图在构造后 5ms 才创建，若请求早于该时刻到达会丢失并落到默认的
     * CPU 详情页；这里先排队，视图就绪后补发。
     */
    void onDetailJumpRequested(const QString &msgCode);

private Q_SLOTS:
    void onLoadLeftDataWidgetDelay();
    void onDetailWidgetChanged(int index);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void ensureDetailPage();
    void flushPendingDetailJump();

    DStackedWidget *m_views = nullptr;
    DetailViewStackedWidget *m_rightStackView = nullptr;
    MonitorExpandView *m_expandView = nullptr;
    MonitorCompactView *m_compactView = nullptr;
    // 监控视图就绪前到达的详情跳转请求（MSG_CPU / MSG_MEM / MSG_NET / MSG_DISK）
    QString m_pendingDetailJump;
    bool m_detailReady = false;
};

#endif  // PERFORMANCE_MONITOR_PAGE_H
