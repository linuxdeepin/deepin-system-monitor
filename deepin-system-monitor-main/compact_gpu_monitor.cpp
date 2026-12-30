// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_gpu_monitor.h"
#include "model/gpu_info_model.h"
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

CompactGpuMonitor::CompactGpuMonitor(QWidget *parent)
    : CompactGpuMonitor(0, parent)
{
}

CompactGpuMonitor::CompactGpuMonitor(int deviceIndex, QWidget *parent)
    : QWidget(parent), m_model(new GPUInfoModel(this)), m_deviceIndex(deviceIndex)
{
    qCDebug(app) << "CompactGpuMonitor constructor, deviceIndex:" << deviceIndex;
    setObjectName("CompactGpuMonitor");
    setAccessibleName("CompactGpuMonitor");

    int statusBarMaxWidth = common::getStatusBarMaxWidth();
    setFixedWidth(statusBarMaxWidth);

    pointsNumber = int(statusBarMaxWidth / 10);
    setFixedHeight(160);

    changeFont(DApplication::font());
    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &CompactGpuMonitor::changeFont);

    connect(m_model, &GPUInfoModel::modelUpdated, this, &CompactGpuMonitor::updateStatus);
}

CompactGpuMonitor::~CompactGpuMonitor()
{
}

void CompactGpuMonitor::changeFont(const QFont &font)
{
    m_titleFont = CompactCard::titleFont(font);
    m_statFont = CompactCard::statFont(font);
    update();
}

void CompactGpuMonitor::updateStatus()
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

void CompactGpuMonitor::paintEvent(QPaintEvent *event)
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

    // Title row: section dot + "GPU" (+ index on multi-GPU) + utilization value,
    // the same pattern as the CPU card ("CPU 0.0%")
    const int titleTop = 5;
    const int titleHeight = 30;
    const QRect titleRow(0, titleTop, rect().width(), titleHeight);
    const int titleX = CompactCard::drawSectionDot(painter, 10, titleRow, CompactCard::sectionColor());
    QString titleText = DApplication::translate("Process.Graph.View", "GPU");
    if (m_model->deviceCount() > 1)
        titleText += QStringLiteral(" %1").arg(m_deviceIndex);
    painter.setPen(CompactCard::titleColor(palette));
    painter.setFont(m_titleFont);
    painter.drawText(QRect(titleX, titleTop, width() - titleX - 10, titleHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, titleText);

    const QString utilText = DeviceStat::isNaN(m_currentStat.utilization)
            ? QStringLiteral("--")
            : QString::number(m_currentStat.utilization) + "%";
    QFontMetrics fmTitle(m_titleFont);
    const int utilX = titleX + fmTitle.horizontalAdvance(titleText) + 4;
    painter.setPen(CompactCard::statColor(palette));
    painter.setFont(m_statFont);
    painter.drawText(QRect(utilX, titleTop, width() - utilX - 10, titleHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, utilText);

    if (!m_visible) {
        // Tier 4 placeholder: device name + driver not installed
        painter.setFont(m_statFont);
        painter.setPen(palette.color(DPalette::TextTips));
        QString deviceName = m_currentStat.productName.isEmpty()
            ? DApplication::translate("Process.Graph.View", "GPU") + " 0"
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
        // Compact "1.8/8.0 GB" when both values share the same unit
        const QString used = formatUnit_memory_disk(m_currentStat.memUsed, B, 1);
        const QString total = formatUnit_memory_disk(m_currentStat.memTotal, B, 1);
        const QString usedUnit = used.section(QLatin1Char(' '), 1);
        const QString totalUnit = total.section(QLatin1Char(' '), 1);
        if (!usedUnit.isEmpty() && usedUnit == totalUnit)
            memText = used.section(QLatin1Char(' '), 0, 0) + QLatin1Char('/')
                    + total.section(QLatin1Char(' '), 0, 0) + QLatin1Char(' ') + usedUnit;
        else
            memText = used + " / " + total;
    } else {
        memText = QStringLiteral("--");
    }

    // Video memory line with the temperature on the right, consistent with the other side cards
    QString memLine = DApplication::translate("GpuSummaryTableModel", "Video memory") + " " + memText;
    painter.drawText(QRect(10, textY, width() - 20, lineHeight), Qt::AlignLeft, memLine);
    CompactCard::drawTemperature(painter, QRect(0, textY, rect().width(), lineHeight),
                                 CompactCard::temperatureText(m_currentStat.temperature),
                                 m_statFont, CompactCard::statColor(palette));

    int chartTop = textY + lineHeight + 5;
    int chartHeight = height() - chartTop - 5;
    QRect chartRect(10, chartTop, width() - 20, chartHeight);

    QColor gpuColor("#1094D8");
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
        painter.setPen(QPen(gpuColor, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(path);
        painter.setClipping(false);
    }

}

void CompactGpuMonitor::resizeEvent(QResizeEvent *event)
{
    Q_UNUSED(event)
}

void CompactGpuMonitor::mouseReleaseEvent(QMouseEvent *ev)
{
    Q_UNUSED(ev)
    emit clicked(QStringLiteral("MSG_GPU:%1").arg(m_deviceIndex));
}

void CompactGpuMonitor::mouseMoveEvent(QMouseEvent *event)
{
    Q_UNUSED(event)
}
