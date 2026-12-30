// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "npu_monitor.h"

#include "gui/ui_common.h"
#include "common/common.h"
#include "model/npu_info_model.h"
#include "ddlog.h"

#include <DApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif
#include <DPalette>

#include <QDebug>
#include <QPainter>
#include <QtMath>
#include <QPainterPath>
#include <QMouseEvent>

DWIDGET_USE_NAMESPACE
using namespace core::system;
using namespace common;
using namespace common::format;
using namespace DDLog;

const int gridSize = 10;
const int pointsNumber = 30;

NpuMonitor::NpuMonitor(QWidget *parent)
    : NpuMonitor(0, parent)
{
}

NpuMonitor::NpuMonitor(int deviceIndex, QWidget *parent)
    : QWidget(parent), m_model(new NPUInfoModel(this)), m_deviceIndex(deviceIndex)
{
    qCDebug(app) << "NpuMonitor created, deviceIndex:" << deviceIndex;
    int statusBarMaxWidth = common::getStatusBarMaxWidth();
    setFixedWidth(statusBarMaxWidth);
    setFixedHeight(180);

    m_utilizationData = new QList<double>();
    for (int i = 0; i <= pointsNumber; i++)
        m_utilizationData->append(0);

    m_memUsageData = new QList<double>();
    for (int i = 0; i <= pointsNumber; i++)
        m_memUsageData->append(0);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
    connect(dAppHelper, &DApplicationHelper::themeTypeChanged, this, &NpuMonitor::changeTheme);
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
    connect(dAppHelper, &DGuiApplicationHelper::themeTypeChanged, this, &NpuMonitor::changeTheme);
#endif
    changeTheme(dAppHelper->themeType());

    connect(m_model, &NPUInfoModel::modelUpdated, this, &NpuMonitor::updateStatus);

    changeFont(DApplication::font());
    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &NpuMonitor::changeFont);

    // Hidden until the hardware is detected
    setVisible(false);
}

NpuMonitor::~NpuMonitor()
{
    qCDebug(app) << "NpuMonitor destroyed";
    delete m_utilizationData;
    delete m_memUsageData;
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
void NpuMonitor::changeTheme(DApplicationHelper::ColorType themeType)
#else
void NpuMonitor::changeTheme(DGuiApplicationHelper::ColorType themeType)
#endif
{
    m_themeType = themeType;

    switch (m_themeType) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    case DApplicationHelper::LightType:
#else
    case DGuiApplicationHelper::LightType:
#endif
        m_icon = QIcon(iconPathFromQrc("light/icon_npu_light.svg"));
        break;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    case DApplicationHelper::DarkType:
#else
    case DGuiApplicationHelper::DarkType:
#endif
        m_icon = QIcon(iconPathFromQrc("dark/icon_npu_light.svg"));
        break;
    default:
        break;
    }

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto palette = dAppHelper->applicationPalette();
#ifndef THEME_FALLBACK_COLOR
    m_ltextColor = palette.color(DPalette::TextTitle);
#else
    m_ltextColor = palette.color(DPalette::Text);
#endif

    m_textColor = palette.color(DPalette::Text);
    m_summaryColor = palette.color(DPalette::TextTips);

    m_frameColor = palette.color(DPalette::TextTips);
    m_frameColor.setAlphaF(0.3);
}

void NpuMonitor::changeFont(const QFont &font)
{
    m_sectionFont = font;
    m_sectionFont.setPointSizeF(m_sectionFont.pointSizeF() + 12);
    m_contentFont = font;
    m_contentFont.setWeight(QFont::Medium);
    m_contentFont.setPointSizeF(m_contentFont.pointSizeF() - 1);
    m_subContentFont = font;
    m_subContentFont.setPointSizeF(m_subContentFont.pointSizeF() - 1);
}

void NpuMonitor::getPainterPathByData(QList<double> *listData, QPainterPath &path, qreal maxValue)
{
    qreal offsetX = 0;
    qreal distance = (this->width() - 2) * 1.0 / pointsNumber;
    int dataCount = listData->size();

    for (int i = 0; i < dataCount - 1; i++) {
        QPointF sp = QPointF(offsetX, m_renderMaxHeight * listData->at(i) / maxValue);
        QPointF ep = QPointF(offsetX + distance, m_renderMaxHeight * listData->at(i + 1) / maxValue);

        offsetX += distance;

        QPointF c1 = QPointF((sp.x() + ep.x()) / 2.0, sp.y());
        QPointF c2 = QPointF((sp.x() + ep.x()) / 2.0, ep.y());
        path.cubicTo(c1, c2, ep);
    }
}

void NpuMonitor::updateStatus()
{
    if (m_model->deviceCount() <= 0) {
        // No GPU hardware: hide the card
        m_visible = false;
        setVisible(false);
        return;
    }

    const DeviceStat stat = m_model->deviceAt(qBound(0, m_deviceIndex, m_model->deviceCount() - 1));
    m_currentStat = stat;
    m_visible = stat.valid;

    if (!stat.valid) {
        // Device detected but no driver data
        setVisible(true);
        update();
        return;
    }

    const qreal utilization = DeviceStat::isNaN(stat.utilization) ? 0.0 : stat.utilization;
    const qreal memUsage = DeviceStat::isNaN(stat.memUsage) ? 0.0 : stat.memUsage;
    m_hasUtilization = !DeviceStat::isNaN(stat.utilization);

    m_utilizationData->append(utilization);
    if (m_utilizationData->size() > pointsNumber + 1)
        m_utilizationData->pop_front();

    m_memUsageData->append(memUsage);
    if (m_memUsageData->size() > pointsNumber + 1)
        m_memUsageData->pop_front();

    double maxUtil = *std::max_element(m_utilizationData->begin(), m_utilizationData->end()) * 1.1;
    double maxMem = *std::max_element(m_memUsageData->begin(), m_memUsageData->end()) * 1.1;
    const double maxHeight = qMax(qMax(maxUtil, maxMem), 100.0);

    QPainterPath utilizationPath;
    getPainterPathByData(m_utilizationData, utilizationPath, maxHeight);
    m_utilizationPath = utilizationPath;

    QPainterPath memUsagePath;
    getPainterPathByData(m_memUsageData, memUsagePath, maxHeight);
    m_memUsagePath = memUsagePath;

    setVisible(true);
    update();
}

void NpuMonitor::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    int bulletSize = 6;
    int padleft = bulletSize * 2;
    auto spacing = 10;
    auto margin = 10;

    QFontMetrics fmSection(m_sectionFont);
    QString sectionTitle = DApplication::translate("Process.Graph.View", "NPU");
    if (m_model->deviceCount() > 1)
        sectionTitle += QStringLiteral(" %1").arg(m_deviceIndex);

    int iconSize = 24;

    // Draw title.
    QRect titleRect(rect().x() + iconSize, rect().y(),
                    fmSection.size(Qt::TextSingleLine, sectionTitle).width(), fmSection.height());

    painter.setFont(m_sectionFont);
    painter.setPen(QPen(m_textColor));
    painter.drawText(titleRect, Qt::AlignLeft | Qt::AlignTop, sectionTitle);

    // Draw icon.
    QRect iconRect(rect().x() - 4, titleRect.y() + qCeil((titleRect.height() - iconSize) / 2.) + 2,
                   iconSize, iconSize);
    m_icon.paint(&painter, iconRect);

    titleRect.translate(0, 7);
    QFontMetrics fmContent(m_contentFont);
    QFontMetrics fmSubContent(m_subContentFont);

    // Two columns: utilization and memory usage, each with a title row and a value row.
    QString utilTitle = DApplication::translate("NpuSummaryTableModel", "Compute utilization");
    QString memTitle = DApplication::translate("NpuSummaryTableModel", "Memory usage");

    QString utilContent = m_hasUtilization
            ? QString::number(m_currentStat.utilization) + "%"
            : QStringLiteral("--");

    QString memContent;
    if (!DeviceStat::isNaN(m_currentStat.memUsed) && !DeviceStat::isNaN(m_currentStat.memTotal)
        && m_currentStat.memTotal > 0) {
        memContent = QString("%1 / %2")
                         .arg(formatUnit_memory_disk(m_currentStat.memUsed, B, 1))
                         .arg(formatUnit_memory_disk(m_currentStat.memTotal, B, 1));
    } else {
        memContent = QStringLiteral("--");
    }

    QRect contentRect(padleft, titleRect.y() + titleRect.height(),
                      rect().x() + rect().width() - padleft, 1);
    QRect crect11(contentRect.x(), contentRect.y(), qCeil((contentRect.width() - spacing) / 2),
                  fmContent.height());
    QRect crect12(qCeil((contentRect.width() - spacing) / 2) + spacing, crect11.y(),
                  contentRect.width() - crect11.width() - spacing, crect11.height());
    QRect crect21(contentRect.x(), crect11.y() + crect11.height(), crect11.width(),
                  fmSubContent.height());
    QRect crect22(crect12.x(), crect21.y(), crect12.width(), crect21.height());

    QRect crect31(contentRect.x(), crect21.y() + crect21.height() + spacing, crect11.width(),
                  crect11.height());
    QRect crect32(crect12.x(), crect31.y(), crect12.width(), crect11.height());
    QRect crect41(contentRect.x(), crect31.y() + crect31.height(), crect11.width(),
                  crect21.height());
    QRect crect42(crect12.x(), crect41.y(), crect12.width(), crect21.height());

    // One indicator dot per column, placed right before its title
    QRectF r1Ind(0, crect11.y() + qCeil((crect11.height() - bulletSize) / 2.), bulletSize,
                 bulletSize);
    QRectF r2Ind(crect12.x() - bulletSize - 4,
                 crect12.y() + qCeil((crect12.height() - bulletSize) / 2.), bulletSize,
                 bulletSize);

    painter.setPen(m_ltextColor);
    painter.setFont(m_contentFont);
    painter.drawText(crect11, Qt::AlignLeft | Qt::AlignVCenter,
                     fmContent.elidedText(utilTitle, Qt::ElideRight, crect11.width()));
    painter.drawText(crect12, Qt::AlignLeft | Qt::AlignVCenter,
                     fmContent.elidedText(memTitle, Qt::ElideRight, crect12.width()));

    painter.setPen(m_summaryColor);
    painter.setFont(m_subContentFont);
    painter.drawText(crect21, Qt::AlignLeft | Qt::AlignVCenter,
                     fmSubContent.elidedText(utilContent, Qt::ElideRight, crect21.width()));
    painter.drawText(crect22, Qt::AlignLeft | Qt::AlignVCenter,
                     fmSubContent.elidedText(memContent, Qt::ElideRight, crect22.width()));

    const QString tempText = DeviceStat::isNaN(m_currentStat.temperature)
            ? QStringLiteral("--")
            : QString::number(m_currentStat.temperature, 'f', 1) + " °C";
    const QString freqText = DeviceStat::isNaN(m_currentStat.coreFrequency)
            ? QStringLiteral("--")
            : QString::number(m_currentStat.coreFrequency) + " MHz";
    painter.setPen(m_ltextColor);
    painter.setFont(m_contentFont);
    painter.drawText(crect31, Qt::AlignLeft | Qt::AlignVCenter,
                     fmContent.elidedText(QApplication::translate("GpuSummaryTableModel", "Temperature"),
                                          Qt::ElideRight, crect31.width()));
    painter.drawText(crect32, Qt::AlignLeft | Qt::AlignVCenter,
                     fmContent.elidedText(QApplication::translate("GpuSummaryTableModel", "Core frequency"),
                                          Qt::ElideRight, crect32.width()));
    painter.setPen(m_summaryColor);
    painter.setFont(m_subContentFont);
    painter.drawText(crect41, Qt::AlignLeft | Qt::AlignVCenter,
                     fmSubContent.elidedText(tempText, Qt::ElideRight, crect41.width()));
    painter.drawText(crect42, Qt::AlignLeft | Qt::AlignVCenter,
                     fmSubContent.elidedText(freqText, Qt::ElideRight, crect42.width()));

    QPainterPath path1;
    path1.addEllipse(r1Ind);
    painter.fillPath(path1, m_utilizationColor);
    QPainterPath path2;
    path2.addEllipse(r2Ind);
    painter.fillPath(path2, m_memUsageColor);

    // Draw background grid.
    painter.setRenderHint(QPainter::Antialiasing, false);
    QPen framePen;
    int penSize = 1;
    framePen.setColor(m_frameColor);
    framePen.setWidth(penSize);
    painter.setPen(framePen);

    // 10px side margins so the chart width matches the GPU / NPU card
    // in the compact view
    int gridX = rect().x() + 10;
    // The chart starts below the last text row, matching the network card
    // (crect22 would sit under the temperature / frequency rows)
    int gridY = rect().y() + crect42.bottom() + margin;
    int gridWidth = this->width() - 20;
    int gridHeight = m_renderMaxHeight + m_renderMaxHeight + 4 * penSize;

    QPainterPath framePath;
    QRect chartRect(gridX, gridY, gridWidth, gridHeight);
    framePath.addRect(chartRect);
    painter.drawPath(framePath);

    QPen gridPen;
    QVector<qreal> dashes;
    qreal space = 2;
    dashes << 2 << space;
    gridPen.setColor(m_frameColor);
    gridPen.setWidth(0);
    gridPen.setDashPattern(dashes);
    painter.setPen(gridPen);

    int gridLineX = gridX;
    while (gridLineX + gridSize + penSize < gridX + gridWidth) {
        gridLineX += gridSize + penSize;
        painter.drawLine(gridLineX, gridY + 1, gridLineX, gridY + gridHeight - 1);
    }
    int gridLineY = gridY;
    while (gridLineY + gridSize + penSize < gridY + gridHeight) {
        gridLineY += gridSize + penSize;
        painter.drawLine(gridX + 1, gridLineY, gridX + gridWidth - 1, gridLineY);
    }

    painter.setRenderHint(QPainter::Antialiasing, true);

    QPainterPath clip;
    clip.addRect(chartRect);
    painter.setClipPath(clip);

    qreal curveWidth = 1.2;

    painter.translate(chartRect.x() + 2, chartRect.y() + chartRect.height() / 2 - 2);
    painter.scale(1, -1);
    painter.setPen(QPen(m_utilizationColor, curveWidth));
    painter.drawPath(m_utilizationPath);

    painter.translate(0, -5);
    painter.scale(1, -1);

    painter.setPen(QPen(m_memUsageColor, curveWidth));
    painter.drawPath(m_memUsagePath);

    setFixedHeight(chartRect.bottom() + 2 * penSize);
}

void NpuMonitor::mouseReleaseEvent(QMouseEvent *ev)
{
    if (ev->button() == Qt::LeftButton)
        emit clicked(QStringLiteral("MSG_NPU:%1").arg(m_deviceIndex));
}

void NpuMonitor::mouseMoveEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
}
