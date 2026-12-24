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
#include "detailwidgetmanager.h"
#include "ddlog.h"

#include <DApplication>
#include <DFontSizeManager>
#include <DLabel>
#include <DStackedWidget>

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QShowEvent>
#include <QHideEvent>
#include <QTimer>

DWIDGET_USE_NAMESPACE

namespace {
//! 右侧详情栈的占位页索引：栈内必须常驻一个 widget，
//! 否则 AnimationStackedWidget::setCurrentWidget() 会对 widget(-1) 取空指针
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
    // 析构期子视图（m_rightStackView）内部的 widget 从 QStackedLayout 摘除时
    // 会同步发射 currentChanged（QStackedLayout::takeAt 触发），此时本对象处于
    // 半析构状态（析构函数体已执行、虚表已拆），若该信号仍连接到本对象的成员
    // 槽（onDetailWidgetChanged），Qt 的 assertObjectType 将报
    // "Called object is not of the correct type (class destructor may have
    // already run)" qFatal。在子对象析构前先断开，消除析构序竞态。
    if (m_rightStackView) {
        QObject::disconnect(m_rightStackView, &DetailViewStackedWidget::currentChanged,
                            this, nullptr);
    }
    qCDebug(app) << "PerformanceMonitorPage destroyed";
}

void PerformanceMonitorPage::initUI()
{
    qCDebug(app) << "Initializing PerformanceMonitorPage UI";

    m_rightStackView = new DetailViewStackedWidget(this);
    // 占位页：本页不承载进程页，右侧栈需常驻一个 widget 才能安全切换详情页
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
    connect(m_rightStackView, &DetailViewStackedWidget::currentChanged, this, &PerformanceMonitorPage::onDetailWidgetChanged);
    // 外部（托盘/DBus）详情跳转：视图就绪前排队，就绪后补发
    connect(&DetailWidgetManager::getInstance(), &DetailWidgetManager::sigJumpToDetailWidget,
            this, &PerformanceMonitorPage::onDetailJumpRequested);
    QTimer::singleShot(5, this, SLOT(onLoadLeftDataWidgetDelay()));
}

void PerformanceMonitorPage::onLoadLeftDataWidgetDelay()
{
    qCDebug(app) << "PerformanceMonitorPage onLoadLeftDataWidgetDelay";
    m_compactView = new MonitorCompactView(m_views);
    connect(m_compactView, &MonitorCompactView::signalDetailInfoClicked, m_rightStackView, &DetailViewStackedWidget::onDetailInfoClicked);

    m_expandView = new MonitorExpandView(m_views);
    connect(m_expandView, &MonitorExpandView::signalDetailInfoClicked, m_rightStackView, &DetailViewStackedWidget::onDetailInfoClicked);

    m_views->insertWidget(kDisplayModeCompact, m_compactView);
    m_views->insertWidget(kDisplayModeExpand, m_expandView);

    const QVariant &mode = Settings::instance()->getOption(kSettingKeyDisplayMode, kDisplayModeCompact);
    m_views->setCurrentIndex(qBound(0, mode.toInt(), m_views->count() - 1));

    // 视图就绪后补发早到的详情跳转；否则等待首次显示本页时再创建详情页
    flushPendingDetailJump();
    if (isVisible()) {
        ensureDetailPage();
    }
}

void PerformanceMonitorPage::onDetailWidgetChanged(int index)
{
    qCDebug(app) << "PerformanceMonitorPage onDetailWidgetChanged, index:" << index;
    // PerformanceMonitorPage never contains a process widget, so detail
    // buttons are always visible regardless of which detail page is shown.
    if (m_compactView)
        m_compactView->setDetailButtonVisible(true);
    if (m_expandView)
        m_expandView->setDetailButtonVisible(true);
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
        // 监控视图尚未创建（构造后 5ms 窗口内），先排队
        qCDebug(app) << "monitor views not ready, queue detail jump:" << msgCode;
        m_pendingDetailJump = msgCode;
        return;
    }
    m_pendingDetailJump.clear();
    m_rightStackView->onDbusSendMsgChangeDetailInfoWidget(msgCode);
    m_detailReady = true;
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
    // 首次显示本页才创建详情页：CPUDetailWidget 按核创建图表项并每秒刷新，
    // 启动期无条件创建会让从不打开本页的用户也承担这份开销
    qCDebug(app) << "creating detail page on first show";
    m_rightStackView->onDetailInfoClicked();
    m_detailReady = true;
}

void PerformanceMonitorPage::showEvent(QShowEvent *event)
{
    qCDebug(app) << "PerformanceMonitorPage showEvent";
    QWidget::showEvent(event);
    flushPendingDetailJump();
    ensureDetailPage();
}

void PerformanceMonitorPage::hideEvent(QHideEvent *event)
{
    qCDebug(app) << "PerformanceMonitorPage hideEvent";
    QWidget::hideEvent(event);
    if (!m_detailReady || m_rightStackView == nullptr) {
        return;
    }
    // 动画进行中不释放，避免删除正在参与切换动画的 widget
    if (m_rightStackView->IsRunning()) {
        qCDebug(app) << "detail page switch animating, skip release";
        return;
    }
    // 离开本页即释放详情页，恢复「用完即释放」的内存策略
    m_rightStackView->deleteDetailPage();
    m_detailReady = false;
    if (m_rightStackView->currentIndex() != kDetailPlaceholderIndex) {
        m_rightStackView->setCurrent(kDetailPlaceholderIndex);
    }
}
