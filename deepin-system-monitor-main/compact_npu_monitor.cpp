// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_npu_monitor.h"
#include "model/npu_info_model.h"
#include "common/common.h"
#include "gui/compact_card_style.h"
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
    : CompactNpuMonitor(0, parent)
{
}

CompactNpuMonitor::CompactNpuMonitor(int deviceIndex, QWidget *parent)
    : QWidget(parent), m_model(new NPUInfoModel(this)), m_deviceIndex(deviceIndex)
{
    qCDebug(app) << "CompactNpuMonitor constructor, deviceIndex:" << deviceIndex;
    setObjectName("CompactNpuMonitor");
    setAccessibleName("CompactNpuMonitor");

    int statusBarMaxWidth = common::getStatusBarMaxWidth();
    setFixedWidth(statusBarMaxWidth);

    pointsNumber = int(statusBarMaxWidth / 10);
    setFixedHeight(160);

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
    m_titleFont = CompactCard::titleFont(font);
    m_statFont = CompactCard::statFont(font);
    update();
}

void CompactNpuMonitor::updateStatus()
{
    if (m_model->deviceCount() > 0) {
        DeviceStat stat = m_model->deviceAt(qBound(0, m_deviceIndex, m_model->deviceCount() - 1));
        if (stat.valid) {
            m_visible = true;
            m_currentStat = stat;
            qreal util = DeviceStat::isNaN(stat.utilization) ? 0.0 : stat.utilization;
            qreal memUsage = DeviceStat::isNaN(stat.memUsage) ? 0.0 : stat.memUsage;

            m_utilizationData.append(util);
            m_memUsageData.append(memUsage);

            while (m_utilizationData.size() > pointsNumber + 1)
                m_utilizationData.removeFirst();
            while (m_memUsageData.size() > pointsNumber + 1)
                m_memUsageData.removeFirst();
            setVisible(true);
        } else {
            // Tier 4 placeholder: device detected but no driver data
            m_visible = false;
            m_currentStat = stat;
            setVisible(true);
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

    // Title row: section dot + title + temperature on the right, consistent with the CPU / disk cards
    const int titleTop = 5;
    const int titleHeight = 30;
    const QRect titleRow(0, titleTop, rect().width(), titleHeight);
    const int titleX = CompactCard::drawSectionDot(painter, 10, titleRow, CompactCard::sectionColor());
    painter.setPen(CompactCard::titleColor(palette));
    painter.setFont(m_titleFont);
    QString titleText = DApplication::translate("Process.Graph.View", "NPU");
    if (m_model->deviceCount() > 1)
        titleText += QStringLiteral(" %1").arg(m_deviceIndex);
    painter.drawText(QRect(titleX, titleTop, width() - titleX - 10, titleHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, titleText);
    CompactCard::drawTemperature(painter, titleRow,
                                 CompactCard::temperatureText(m_currentStat.temperature),
                                 m_statFont, CompactCard::statColor(palette));

    if (!m_visible) {
        // Tier 4 placeholder: device name + driver not installed
        painter.setFont(m_statFont);
        painter.setPen(palette.color(DPalette::TextTips));
        QString deviceName = m_currentStat.productName.isEmpty()
            ? DApplication::translate("Process.Graph.View", "NPU") + " 0"
            : m_currentStat.productName;
        painter.drawText(QRect(10, 35, width() - 20, 20), Qt::AlignLeft, deviceName);
        painter.drawText(QRect(10, 55, width() - 20, 20), Qt::AlignLeft,
                         DApplication::translate("ChartViewWidget", "Driver not installed"));
        return;
    }

    painter.setFont(m_statFont);
    painter.setPen(palette.color(DPalette::TextTips));

    int textY = 35;
    int lineHeight = 20;

    QString memText;
    if (!DeviceStat::isNaN(m_currentStat.memUsed) && !DeviceStat::isNaN(m_currentStat.memTotal)) {
        memText = formatUnit_memory_disk(m_currentStat.memUsed, B, 1) + " / " +
                  formatUnit_memory_disk(m_currentStat.memTotal, B, 1);
    } else {
        memText = QStringLiteral("--");
    }

    QString memLine = DApplication::translate("NpuSummaryTableModel", "Memory usage") + " " + memText;
    int memWidth = painter.fontMetrics().horizontalAdvance(memLine);
    painter.drawText(QRect(10, textY, width() - 20, lineHeight), Qt::AlignLeft, memLine);

    int chartTop = textY + lineHeight + 5;
    int chartHeight = height() - chartTop - 5;
    QRect chartRect(10, chartTop, width() - 20, chartHeight);

    QColor npuColor("#55D500");
    QColor frameColor = palette.color(DPalette::TextTips);
    frameColor.setAlphaF(0.3);

    QPen framePen(frameColor, 1);
    painter.setPen(framePen);
    painter.setBrush(palette.color(QPalette::Base));
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.drawRect(chartRect);

    QPen gridPen;
    QVector<qreal> dashes;
    dashes << 2 << 2;
    gridPen.setDashPattern(dashes);
    gridPen.setColor(frameColor);
    gridPen.setWidth(0);
    painter.setPen(gridPen);

    int gridLineX = chartRect.left();
    while (gridLineX + gridSize + 1 < chartRect.right()) {
        gridLineX += gridSize + 1;
        painter.drawLine(gridLineX, chartRect.top() + 1, gridLineX, chartRect.bottom() - 1);
    }
    int gridLineY = chartRect.top();
    while (gridLineY + gridSize + 1 < chartRect.bottom()) {
        gridLineY += gridSize + 1;
        painter.drawLine(chartRect.left() + 1, gridLineY, chartRect.right() - 1, gridLineY);
    }

    painter.setRenderHint(QPainter::Antialiasing, true);

    if (!m_utilizationData.isEmpty()) {
        // Newest sample on the right, older samples to the left; smoothed with cubic
        // Bezier segments so the curve matches the CPU card style
        QPainterPath path;
        const int count = m_utilizationData.size();
        const qreal step = chartRect.width() / qreal(pointsNumber);
        auto pointAt = [&](int i) {
            const qreal x = chartRect.right() - step * i;
            const qreal y = chartRect.bottom() - (m_utilizationData[count - 1 - i] / 100.0) * chartRect.height();
            return QPointF(x, y);
        };

        QPointF previous = pointAt(0);
        path.moveTo(previous);
        for (int i = 1; i < count; ++i) {
            const QPointF current = pointAt(i);
            const qreal midX = (previous.x() + current.x()) / 2.0;
            path.cubicTo(QPointF(midX, previous.y()), QPointF(midX, current.y()), current);
            previous = current;
        }

        // Clear the background brush left over from drawRect(), otherwise the
        // implicitly closed path would paint a filled block over the grid
        painter.setBrush(Qt::NoBrush);
        painter.setClipRect(chartRect.adjusted(1, 1, -1, -1));
        painter.setPen(QPen(npuColor, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(path);
        painter.setClipping(false);
    }

}

void CompactNpuMonitor::resizeEvent(QResizeEvent *event)
{
    Q_UNUSED(event)
}

void CompactNpuMonitor::mouseReleaseEvent(QMouseEvent *ev)
{
    Q_UNUSED(ev)
    emit clicked(QStringLiteral("MSG_NPU:%1").arg(m_deviceIndex));
}

void CompactNpuMonitor::mouseMoveEvent(QMouseEvent *event)
{
    Q_UNUSED(event)
}
