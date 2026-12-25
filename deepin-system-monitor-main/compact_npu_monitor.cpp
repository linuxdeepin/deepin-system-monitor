// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_npu_monitor.h"
#include "gui/base/base_commandlink_button.h"
#include "model/npu_info_model.h"
#include "common/common.h"
#include "ddlog.h"

#include <DApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif
#include <DPalette>
#include <DStyle>
#include <DFontSizeManager>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QtMath>

using namespace DDLog;
using namespace core::system;
using namespace common::format;
DWIDGET_USE_NAMESPACE

CompactNpuMonitor::CompactNpuMonitor(QWidget *parent)
    : QWidget(parent), m_model(new NPUInfoModel(this))
{
    qCDebug(app) << "CompactNpuMonitor constructor";
    setObjectName("CompactNpuMonitor");
    setAccessibleName("CompactNpuMonitor");

    int statusBarMaxWidth = common::getStatusBarMaxWidth();
    setFixedWidth(statusBarMaxWidth);
    setFixedHeight(160);

    pointsNumber = int(statusBarMaxWidth / 10);

    m_detailButton = new BaseCommandLinkButton(DApplication::translate("Process.Graph.View", "NPU"), this);
    m_detailButton->setObjectName("CompactNpuDetailButton");
    m_detailButton->setAccessibleName("CompactNpuDetailButton");
    DFontSizeManager::instance()->bind(m_detailButton, DFontSizeManager::T8, QFont::Medium);
    connect(m_detailButton, &BaseCommandLinkButton::clicked, this, &CompactNpuMonitor::onDetailInfoClicked);

    changeFont(DApplication::font());
    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &CompactNpuMonitor::changeFont);

    connect(m_model, &NPUInfoModel::modelUpdated, this, &CompactNpuMonitor::updateStatus);
}

CompactNpuMonitor::~CompactNpuMonitor()
{
}

void CompactNpuMonitor::changeFont(const QFont &font)
{
    m_titleFont = font;
    m_titleFont.setPointSizeF(m_titleFont.pointSizeF() + 2);
    m_statFont = font;
    m_statFont.setPointSizeF(m_statFont.pointSizeF() - 1);
    resizeItemRect();
    update();
}

void CompactNpuMonitor::resizeItemRect()
{
    if (m_detailButton) {
        int btnWidth = m_detailButton->fontMetrics().horizontalAdvance(DApplication::translate("Process.Graph.View", "NPU")) + 20;
        m_detailButton->setGeometry(width() - btnWidth - 10, 5, btnWidth, 30);
    }
}

void CompactNpuMonitor::setDetailButtonVisible(bool visible)
{
    m_detailButton->setVisible(visible);
}

void CompactNpuMonitor::onDetailInfoClicked()
{
    emit signalDetailInfoClicked();
}

void CompactNpuMonitor::updateStatus()
{
    if (m_model->deviceCount() > 0) {
        DeviceStat stat = m_model->deviceAt(0);
        if (stat.valid) {
            m_visible = true;
            m_currentStat = stat;
            qreal util = DeviceStat::isNaN(stat.utilization) ? 0.0 : stat.utilization;
            qreal memUsage = DeviceStat::isNaN(stat.memUsage) ? 0.0 : stat.memUsage;

            m_utilizationData.prepend(util);
            m_memUsageData.prepend(memUsage);

            while (m_utilizationData.size() > pointsNumber + 1)
                m_utilizationData.removeLast();
            while (m_memUsageData.size() > pointsNumber + 1)
                m_memUsageData.removeLast();
            setVisible(true);
        } else {
            m_visible = false;
        setVisible(false);
        }
    } else {
        m_visible = false;
        setVisible(false);
    }
    update();
}

void CompactNpuMonitor::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto palette = dAppHelper->applicationPalette();

    painter.setPen(palette.color(DPalette::Text));
    painter.setFont(m_titleFont);
    painter.drawText(QRect(10, 5, width() - 100, 30), Qt::AlignLeft | Qt::AlignVCenter,
                     DApplication::translate("Process.Graph.View", "NPU"));

    if (!m_visible) {
        return;
    }

    painter.setFont(m_statFont);
    painter.setPen(palette.color(DPalette::TextTips));

    int textY = 35;
    int lineHeight = 20;

    QString deviceName = m_currentStat.productName.isEmpty()
        ? DApplication::translate("Process.Graph.View", "NPU") + " 0"
        : m_currentStat.productName;
    QString utilText = DeviceStat::isNaN(m_currentStat.utilization)
        ? DApplication::translate("ChartViewWidget", "Not available")
        : QString::number(m_currentStat.utilization) + "%";
    painter.drawText(QRect(10, textY, width() - 20, lineHeight), Qt::AlignLeft,
                     deviceName + "  " + utilText + " (" +
                     DApplication::translate("NpuSummaryTableModel", "Compute utilization") + ")");

    QString memText;
    if (!DeviceStat::isNaN(m_currentStat.memUsed) && !DeviceStat::isNaN(m_currentStat.memTotal)) {
        memText = formatUnit_memory_disk(m_currentStat.memUsed, B, 1) + " / " +
                  formatUnit_memory_disk(m_currentStat.memTotal, B, 1);
    } else {
        memText = DApplication::translate("ChartViewWidget", "Not available");
    }

    QString tempText;
    if (!DeviceStat::isNaN(m_currentStat.temperature)) {
        tempText = QString::number(m_currentStat.temperature, 'f', 1) + " °C";
    }

    QString memLine = DApplication::translate("NpuSummaryTableModel", "Memory usage") + " " + memText;
    if (!tempText.isEmpty()) {
        int memWidth = painter.fontMetrics().horizontalAdvance(memLine);
        painter.drawText(QRect(10, textY + lineHeight, width() - 20, lineHeight), Qt::AlignLeft, memLine);
        painter.drawText(QRect(10 + memWidth + 20, textY + lineHeight, width() - 20, lineHeight), Qt::AlignLeft, tempText);
    } else {
        painter.drawText(QRect(10, textY + lineHeight, width() - 20, lineHeight), Qt::AlignLeft, memLine);
    }

    int chartTop = textY + lineHeight * 2 + 5;
    int chartHeight = height() - chartTop - 5;
    QRect chartRect(10, chartTop, width() - 20, chartHeight);

    painter.setPen(palette.color(DPalette::TextTips));
    painter.drawText(QRect(10, chartTop - 15, width() - 20, 15), Qt::AlignLeft,
                     DApplication::translate("NpuSummaryTableModel", "Compute utilization"));

    QColor npuColor("#55D500");

    if (!m_utilizationData.isEmpty()) {
        QPainterPath path;
        for (int i = 0; i < m_utilizationData.size(); ++i) {
            qreal x = chartRect.left() + (chartRect.width() * i) / pointsNumber;
            qreal y = chartRect.bottom() - (m_utilizationData[i] / 100.0) * chartRect.height();
            if (i == 0)
                path.moveTo(x, y);
            else
                path.lineTo(x, y);
        }
        painter.setPen(QPen(npuColor, 2));
        painter.drawPath(path);
    }
}

void CompactNpuMonitor::resizeEvent(QResizeEvent *event)
{
    Q_UNUSED(event)
    resizeItemRect();
}

void CompactNpuMonitor::mouseReleaseEvent(QMouseEvent *ev)
{
    Q_UNUSED(ev)
    emit clicked("MSG_NPU");
}

void CompactNpuMonitor::mouseMoveEvent(QMouseEvent *event)
{
    Q_UNUSED(event)
}
