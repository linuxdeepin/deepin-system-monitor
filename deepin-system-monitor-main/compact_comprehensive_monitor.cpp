// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_comprehensive_monitor.h"
#include "common/common.h"
#include "gui/compact_card_style.h"
#include "gui/ui_common.h"
#include "ddlog.h"

#include <DApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif
#include <DPalette>
#include <DStyleHelper>
#include <DFontSizeManager>

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QEnterEvent>
#include <QPaintEvent>

DWIDGET_USE_NAMESPACE
using namespace common;
using namespace DDLog;

CompactComprehensiveMonitor::CompactComprehensiveMonitor(QWidget *parent)
    : QWidget(parent)
{
    qCDebug(app) << "CompactComprehensiveMonitor constructor";
    int statusBarMaxWidth = getStatusBarMaxWidth();
    setFixedWidth(statusBarMaxWidth);
    setFixedHeight(47);

    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);

    changeFont(DApplication::font());
    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &CompactComprehensiveMonitor::changeFont);
}

CompactComprehensiveMonitor::~CompactComprehensiveMonitor()
{
}

void CompactComprehensiveMonitor::changeFont(const QFont &font)
{
    m_titleFont = font;
    m_titleFont.setWeight(QFont::Medium);
    m_titleFont.setPointSizeF(m_titleFont.pointSizeF() - 1);

    m_statFont = font;
    m_statFont.setPointSizeF(m_statFont.pointSizeF() - 2);

    m_smallFont = font;
    m_smallFont.setPointSizeF(m_smallFont.pointSizeF() - 2);
}

void CompactComprehensiveMonitor::setSelected(bool selected)
{
    m_selected = selected;
    update();
}

void CompactComprehensiveMonitor::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto palette = dAppHelper->applicationPalette();

    QRect cardRect = rect().adjusted(0, 0, -1, -1);

    // Card background
    if (m_selected) {
        QColor selBg = palette.color(DPalette::Highlight);
        selBg.setAlpha(38);
        painter.fillRect(cardRect, selBg);
        QPen borderPen(palette.color(DPalette::Highlight), 1);
        painter.setPen(borderPen);
        painter.drawRoundedRect(cardRect, 8, 8);
    } else if (m_hovered) {
        QColor hoverColor = palette.color(DPalette::Window);
        hoverColor = hoverColor.lighter(105);
        painter.fillRect(cardRect, hoverColor);
        QPen borderPen(palette.color(DPalette::FrameBorder), 1);
        painter.setPen(borderPen);
        painter.drawRoundedRect(cardRect, 8, 8);
    } else {
        QColor bgColor = palette.color(DPalette::Window);
        painter.fillRect(cardRect, bgColor);
        QPen borderPen(palette.color(DPalette::FrameBorder), 1);
        painter.setPen(borderPen);
        painter.drawRoundedRect(cardRect, 8, 8);
    }

    // Section dot + title
    painter.setFont(m_titleFont);
    painter.setPen(CompactCard::titleColor(palette));

    QColor indicatorColor("#0EA5E9");
    int dotX = 14;
    int titleY = 18;
    int titleX = CompactCard::drawSectionDot(painter, dotX, QRect(dotX, titleY - 6, 6, 12), indicatorColor);
    painter.drawText(QRect(titleX, titleY - 10, width() - titleX - 80, 20),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     DApplication::translate("Compact.Monitor", "Comprehensive Monitor (All Indicators)"));

    // Right side: "60s" window duration
    painter.setFont(m_smallFont);
    painter.setPen(CompactCard::statColor(palette));
    int rightX = width() - 14;
    QFontMetrics fm(m_smallFont);
    QString windowText = DApplication::translate("Compact.Monitor", "60s");
    int textW = fm.horizontalAdvance(windowText);
    painter.drawText(QRect(rightX - textW, titleY - 10, textW, 20),
                     Qt::AlignRight | Qt::AlignVCenter, windowText);

    // Subtitle
    painter.setFont(m_statFont);
    painter.setPen(CompactCard::statColor(palette));
    painter.drawText(QRect(14, titleY + 10, width() - 28, 16),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     DApplication::translate("Compact.Monitor", "Unified timeline \xc2\xb7 Overlay"));
}

void CompactComprehensiveMonitor::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->pos())) {
        qCDebug(app) << "CompactComprehensiveMonitor clicked, emitting MSG_COMP";
        emit clicked(MSG_COMP);
    }
    QWidget::mouseReleaseEvent(event);
}

void CompactComprehensiveMonitor::enterEvent(QEnterEvent *event)
{
    Q_UNUSED(event)
    m_hovered = true;
    update();
}

void CompactComprehensiveMonitor::leaveEvent(QEvent *event)
{
    Q_UNUSED(event)
    m_hovered = false;
    update();
}
