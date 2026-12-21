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
#include "ddlog.h"

#include <DApplication>
#include <DFontSizeManager>
#include <DLabel>
#include <DStackedWidget>

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QTimer>

DWIDGET_USE_NAMESPACE

PerformanceMonitorPage::PerformanceMonitorPage(DWidget *parent)
    : DFrame(parent)
{
    qCDebug(app) << "PerformanceMonitorPage created";
    m_settings = Settings::instance();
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

    m_titleLabel = new DLabel(this);
    m_titleLabel->setText(DApplication::translate("Title.Bar.Switch", "Performance"));
    DFontSizeManager::instance()->bind(m_titleLabel, DFontSizeManager::T7, QFont::Medium);
    m_titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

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
    pageLayout->addWidget(m_titleLabel, 0, Qt::AlignLeft | Qt::AlignTop);
    pageLayout->addLayout(contentLayout);

    setAutoFillBackground(false);
    setLayout(pageLayout);
}

void PerformanceMonitorPage::initConnections()
{
    qCDebug(app) << "Initializing PerformanceMonitorPage connections";
    connect(m_rightStackView, &DetailViewStackedWidget::currentChanged, this, &PerformanceMonitorPage::onDetailWidgetChanged);
    QTimer::singleShot(5, this, SLOT(onLoadLeftDataWidgetDelay()));
}

void PerformanceMonitorPage::onLoadLeftDataWidgetDelay()
{
    qCDebug(app) << "PerformanceMonitorPage onLoadLeftDataWidgetDelay";
    m_compactView = new MonitorCompactView(m_views);
    connect(m_compactView, &MonitorCompactView::signalDetailInfoClicked, m_rightStackView, &DetailViewStackedWidget::onDetailInfoClicked);
    connect(m_compactView, &MonitorCompactView::signalDetailInfoByDbus, m_rightStackView, &DetailViewStackedWidget::onDbusSendMsgChangeDetailInfoWidget);

    m_expandView = new MonitorExpandView(m_views);
    connect(m_expandView, &MonitorExpandView::signalDetailInfoClicked, m_rightStackView, &DetailViewStackedWidget::onDetailInfoClicked);
    connect(m_expandView, &MonitorExpandView::signalDetailInfoByDbus, m_rightStackView, &DetailViewStackedWidget::onDbusSendMsgChangeDetailInfoWidget);

    m_views->insertWidget(kDisplayModeCompact, m_compactView);
    m_views->insertWidget(kDisplayModeExpand, m_expandView);

    const QVariant &mode = Settings::instance()->getOption(kSettingKeyDisplayMode, kDisplayModeCompact);
    m_views->setCurrentIndex(mode.toInt());

    // Show CPU detail page by default so the right panel is not blank
    m_rightStackView->onDetailInfoClicked();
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
    m_views->setCurrentIndex(mode);
}
