// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "performance_monitor_page.h"

#include "application.h"
#include "main_window.h"
#include "monitor_compact_view.h"
#include "monitor_expand_view.h"
#include "settings.h"
#include "ui_common.h"
#include "common/common.h"
#include "detail_view_stacked_widget.h"
#include "comprehensive_detail_view.h"
#include "chart_view_widget.h"
#include "detailwidgetmanager.h"
#include "ddlog.h"

#include <DApplication>
#include <DFontSizeManager>
#include <DLabel>
#include <DStackedWidget>

#include <QHBoxLayout>
#include <QScrollArea>
#include <QPalette>
#include <QVBoxLayout>
#include <QShowEvent>
#include <QHideEvent>
#include <QTimer>
#include <QDateTime>
#include <QFileDialog>
#include <QFile>
#include <QDir>

DWIDGET_USE_NAMESPACE

namespace {
//! Placeholder page index of the right detail stack: the stack must always hold a
//! resident widget, otherwise AnimationStackedWidget::setCurrentWidget() dereferences
//! a null widget(-1)
constexpr int kDetailPlaceholderIndex = 0;
const char *kDetailPlaceholderName = "PerfDetailPlaceholder";
}  // namespace

PerformanceMonitorPage::PerformanceMonitorPage(DWidget *parent)
    : DFrame(parent)
{
    qCDebug(app) << "PerformanceMonitorPage created";
    initUI();
    initConnections();
}

PerformanceMonitorPage::~PerformanceMonitorPage()
{
    qCDebug(app) << "PerformanceMonitorPage destroyed";
}

void PerformanceMonitorPage::initUI()
{
    qCDebug(app) << "Initializing PerformanceMonitorPage UI";

    m_rightStackView = new DetailViewStackedWidget(this);
    // Placeholder page: this page does not host the process page, and the right stack
    // needs a resident widget so detail pages can be switched safely
    auto *placeholder = new QWidget(m_rightStackView);
    placeholder->setObjectName(kDetailPlaceholderName);
    m_rightStackView->insertWidget(kDetailPlaceholderIndex, placeholder);

    m_views = new DStackedWidget(this);
    m_views->setAutoFillBackground(false);
    m_views->setContentsMargins(0, 0, 0, 0);
    m_views->setFixedWidth(common::getStatusBarMaxWidth());

    QHBoxLayout *contentLayout = new QHBoxLayout();
    contentLayout->setContentsMargins(10, 10, 9, 9);
    contentLayout->setSpacing(16);
    contentLayout->addWidget(m_views);
    contentLayout->addWidget(m_rightStackView);

    QVBoxLayout *pageLayout = new QVBoxLayout(this);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    pageLayout->addLayout(contentLayout);

    setAutoFillBackground(false);
    setLayout(pageLayout);
}

void PerformanceMonitorPage::initConnections()
{
    qCDebug(app) << "Initializing PerformanceMonitorPage connections";
    // External detail jumps (tray/DBus): queue until the view is ready, then flush
    connect(&DetailWidgetManager::getInstance(), &DetailWidgetManager::sigJumpToDetailWidget,
            this, &PerformanceMonitorPage::onDetailJumpRequested);
    QTimer::singleShot(5, this, SLOT(onLoadLeftDataWidgetDelay()));
}

void PerformanceMonitorPage::onLoadLeftDataWidgetDelay()
{
    qCDebug(app) << "PerformanceMonitorPage onLoadLeftDataWidgetDelay";
    m_compactView = new MonitorCompactView(m_views);
    m_expandView = new MonitorExpandView(m_views);

    // Wrap both monitor views in scroll areas: many GPUs / NPUs produce more
    // cards than fit the sidebar, the user scrolls through them instead of
    // the cards shrinking or overflowing
    m_compactScroll = new QScrollArea(m_views);
    m_compactScroll->setWidget(m_compactView);
    m_compactScroll->setWidgetResizable(true);
    m_compactScroll->setFrameShape(QFrame::NoFrame);
    m_compactScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_compactScroll->setObjectName("CompactMonitorScroll");

    m_expandScroll = new QScrollArea(m_views);
    m_expandScroll->setWidget(m_expandView);
    m_expandScroll->setWidgetResizable(true);
    m_expandScroll->setFrameShape(QFrame::NoFrame);
    m_expandScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_expandScroll->setObjectName("ExpandMonitorScroll");

    auto makeTransparent = [](QScrollArea *scroll) {
        QPalette pal = scroll->palette();
        pal.setColor(QPalette::Window, Qt::transparent);
        scroll->setPalette(pal);
        scroll->viewport()->setPalette(pal);
        scroll->widget()->setAutoFillBackground(false);
        scroll->widget()->setPalette(pal);
    };
    makeTransparent(m_compactScroll);
    makeTransparent(m_expandScroll);

    m_views->insertWidget(kDisplayModeCompact, m_compactScroll);
    m_views->insertWidget(kDisplayModeExpand, m_expandScroll);

    const QVariant &mode = Settings::instance()->getOption(kSettingKeyDisplayMode, kDisplayModeCompact);
    m_views->setCurrentIndex(qBound(0, mode.toInt(), m_views->count() - 1));

    // Flush early detail jumps once the view is ready; otherwise wait for this page's
    // first show to create the detail page
    flushPendingDetailJump();
    if (isVisible()) {
        ensureDetailPage();
    }
}

void PerformanceMonitorPage::switchDisplayMode(int mode)
{
    qCDebug(app) << "PerformanceMonitorPage switchDisplayMode, mode:" << mode;
    if (m_views == nullptr || mode < 0 || mode >= m_views->count()) {
        qCWarning(app) << "Invalid display mode, ignored:" << mode;
        return;
    }
    m_views->setCurrentIndex(mode);
}

void PerformanceMonitorPage::onDetailJumpRequested(const QString &msgCode)
{
    qCDebug(app) << "PerformanceMonitorPage onDetailJumpRequested:" << msgCode;
    if (msgCode.isEmpty()) {
        return;
    }
    if (m_compactView == nullptr || m_expandView == nullptr) {
        qCDebug(app) << "monitor views not ready, queue detail jump:" << msgCode;
        m_pendingDetailJump = msgCode;
        return;
    }
    m_pendingDetailJump.clear();
    m_rightStackView->onDbusSendMsgChangeDetailInfoWidget(msgCode);
    m_detailReady = true;
    // Persist subview (gated by remember_layout)
    QVariant rememberVal = Settings::instance()->getOption("remember_layout", true);
    if (rememberVal.toBool()) {
        Settings::instance()->setOption(kSettingKeyPerfSubview, msgCode);
    }
}

void PerformanceMonitorPage::flushPendingDetailJump()
{
    if (m_pendingDetailJump.isEmpty()) {
        return;
    }
    const QString msgCode = m_pendingDetailJump;
    m_pendingDetailJump.clear();
    qCDebug(app) << "flush pending detail jump:" << msgCode;
    m_rightStackView->onDbusSendMsgChangeDetailInfoWidget(msgCode);
    m_detailReady = true;
}

void PerformanceMonitorPage::ensureDetailPage()
{
    if (m_detailReady) {
        return;
    }
    qCDebug(app) << "creating detail page on first show";
    // Default to comprehensive monitor (or restore last subview if remember_layout is on)
    Settings *s = Settings::instance();
    QVariant rememberVal = s->getOption("remember_layout", true);
    QString msgCode = MSG_COMP;
    if (rememberVal.toBool()) {
        QVariant subView = s->getOption(kSettingKeyPerfSubview, MSG_COMP);
        msgCode = subView.toString().isEmpty() ? MSG_COMP : subView.toString();
    }
    m_rightStackView->onDbusSendMsgChangeDetailInfoWidget(msgCode);
    m_detailReady = true;
}

void PerformanceMonitorPage::showEvent(QShowEvent *event)
{
    qCDebug(app) << "PerformanceMonitorPage showEvent";
    QWidget::showEvent(event);
    flushPendingDetailJump();
    ensureDetailPage();
}

void PerformanceMonitorPage::onPauseRequested(bool paused)
{
    qCDebug(app) << "PerformanceMonitorPage pause requested:" << paused;
    if (m_rightStackView == nullptr) return;
    auto *current = m_rightStackView->currentWidget();
    if (auto *compView = qobject_cast<ComprehensiveDetailView *>(current)) {
        compView->setPaused(paused);
    } else {
        // For non-comprehensive detail pages, find all ChartViewWidget children and pause them
        auto charts = current->findChildren<ChartViewWidget *>();
        for (auto *chart : charts) {
            chart->setPaused(paused);
        }
    }
}

void PerformanceMonitorPage::onExportCsvRequested()
{
    qCDebug(app) << "PerformanceMonitorPage export CSV requested";
    if (m_rightStackView == nullptr) return;
    auto *current = m_rightStackView->currentWidget();
    if (auto *compView = qobject_cast<ComprehensiveDetailView *>(current)) {
        compView->onExportCsv();
        return;
    }
    // For non-comprehensive detail pages, export from the first chart
    auto charts = current->findChildren<ChartViewWidget *>();
    if (!charts.isEmpty()) {
        QString defaultName = QStringLiteral("system_monitor_detail_%1.csv")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
        QString path = QFileDialog::getSaveFileName(current,
            tr("Export CSV"), QDir::homePath() + "/" + defaultName,
            QStringLiteral("CSV Files (*.csv)"));
        if (path.isEmpty()) return;
        QByteArray csv = charts.first()->exportCsvEnhanced("Detail", 1);
        QFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(csv);
            file.close();
        }
    }
}

void PerformanceMonitorPage::onExportPngRequested()
{
    qCDebug(app) << "PerformanceMonitorPage export PNG requested";
    if (m_rightStackView == nullptr) return;
    auto *current = m_rightStackView->currentWidget();
    if (auto *compView = qobject_cast<ComprehensiveDetailView *>(current)) {
        compView->onExportPng();
        return;
    }
    auto charts = current->findChildren<ChartViewWidget *>();
    if (!charts.isEmpty()) {
        QString defaultName = QStringLiteral("system_monitor_detail_%1.png")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
        QString path = QFileDialog::getSaveFileName(current,
            tr("Export PNG"), QDir::homePath() + "/" + defaultName,
            QStringLiteral("PNG Files (*.png)"));
        if (path.isEmpty()) return;
        QPixmap pix = charts.first()->exportPngEnhanced("Detail", 60, 1);
        pix.save(path, "PNG");
    }
}

void PerformanceMonitorPage::hideEvent(QHideEvent *event)
{
    qCDebug(app) << "PerformanceMonitorPage hideEvent";
    QWidget::hideEvent(event);
    if (!m_detailReady || m_rightStackView == nullptr) {
        return;
    }
    // Do not release while an animation is running: deleting a widget that is part of
    // the running switch animation would be unsafe
    if (m_rightStackView->IsRunning()) {
        qCDebug(app) << "detail page switch animating, skip release";
        return;
    }
    // Release the detail page when leaving this page, restoring the create-on-use memory policy
    m_rightStackView->deleteDetailPage();
    m_detailReady = false;
    if (m_rightStackView->currentIndex() != kDetailPlaceholderIndex) {
        m_rightStackView->setCurrent(kDetailPlaceholderIndex);
    }
}
