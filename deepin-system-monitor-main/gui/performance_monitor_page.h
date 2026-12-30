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
class QScrollArea;
class DetailViewStackedWidget;
class QShowEvent;
class QHideEvent;

/**
 * @brief Performance monitor page — hosts the monitor views and detail pages
 *        migrated from the left side bar of the original process page.
 *
 * The right-side detail pages (CPU/memory/network/disk) are now created only on first
 * show of this page: each detail page builds per-core charts and refreshes every second
 * via modelUpdated, so creating them unconditionally at startup would charge that cost to
 * users who never open this page. They are released again when leaving the page,
 * restoring the create-on-use memory policy.
 */
class PerformanceMonitorPage : public DFrame
{
    Q_OBJECT

public:
    explicit PerformanceMonitorPage(DWidget *parent = nullptr);
    ~PerformanceMonitorPage() override;

    void initUI();
    void initConnections();

    //! Whether the right-side detail page has been created (for unit tests and debugging)
    bool isDetailPageReady() const { return m_detailReady; }

    DetailViewStackedWidget *rightStackView() const { return m_rightStackView; }

public Q_SLOTS:
    void switchDisplayMode(int mode);

    /*!
     * @brief Detail jump request from external entry points such as DBus/tray
     *
     * The monitor view is created 5ms after construction; a request arriving earlier
     * would be lost and fall through to the default CPU detail page. Requests are
     * queued here and flushed once the view is ready.
     */
    void onDetailJumpRequested(const QString &msgCode);

    void onPauseRequested(bool paused);
    void onExportCsvRequested();
    void onExportPngRequested();

private Q_SLOTS:
    void onLoadLeftDataWidgetDelay();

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
    // Scroll wrappers so a machine with many GPU / NPU cards can scroll the sidebar
    QScrollArea *m_compactScroll = nullptr;
    QScrollArea *m_expandScroll = nullptr;
    // Detail jumps queued before the monitor view was ready (MSG_CPU/MSG_MEM/MSG_NET/MSG_DISK)
    QString m_pendingDetailJump;
    bool m_detailReady = false;
};

#endif  // PERFORMANCE_MONITOR_PAGE_H
