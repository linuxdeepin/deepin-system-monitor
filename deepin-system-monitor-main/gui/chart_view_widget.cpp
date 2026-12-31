// Copyright (C) 2019-2026 ~ 2021 Uniontech Software Technology Co.,Ltd.
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "chart_view_widget.h"
#include "common/common.h"
#include "ddlog.h"

#include <QPainter>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif
#include <DApplication>
#include <DFontSizeManager>
#include <QMouseEvent>
#include <QApplication>
#include <QDateTime>
#include <QPainterPath>

using namespace common::format;
using namespace DDLog;

DWIDGET_USE_NAMESPACE
ChartViewWidget::ChartViewWidget(ChartViewTypes types, QWidget *parent) : QWidget(parent), m_viewType(types)
{
    qCDebug(app) << "ChartViewWidget constructor, type:" << m_viewType;
    changeFont(DApplication::font());
    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &ChartViewWidget::changeFont);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    connect(DApplicationHelper::instance(), &DApplicationHelper::themeTypeChanged, this, &ChartViewWidget::changeTheme);
#else
    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged, this, &ChartViewWidget::changeTheme);
#endif
}

void ChartViewWidget::changeTheme()
{
    qCDebug(app) << "ChartViewWidget::changeTheme";
    drawBackPixmap();
    update();
}

void ChartViewWidget::setSpeedAxis(bool speed)
{
    qCDebug(app) << "ChartViewWidget::setSpeedAxis:" << speed;
    m_speedAxis = speed;
    if (!speed) {
        setAxisTitle("100%");
        return;
    }
    if (m_viewType == BLOCK_CHART || m_viewType == MEM_CHART)
        setAxisTitle(formatUnit_memory_disk(qMax(m_maxData1.toLongLong(), m_maxData2.toLongLong()), B, 1, true));
    else
        setAxisTitle(formatUnit_net(qMax(m_maxData1.toLongLong(), m_maxData2.toLongLong()), B, 1, true));
}

void ChartViewWidget::setMaxDataCount(int count)
{
    qCDebug(app) << "ChartViewWidget::setMaxDataCount:" << count;
    if (count < 1) {
        count = 1;
    }
    m_maxDataCount = count;
    while (m_listData1.size() > m_maxDataCount + 1) {
        m_listData1.pop_front();
    }
    while (m_listData2.size() > m_maxDataCount + 1) {
        m_listData2.pop_front();
    }
    update();
}

void ChartViewWidget::setThresholdValue(int value)
{
    qCDebug(app) << "ChartViewWidget::setThresholdValue:" << value;
    m_thresholdValue = value;
    update();
}

void ChartViewWidget::setThresholdVisible(bool visible)
{
    qCDebug(app) << "ChartViewWidget::setThresholdVisible:" << visible;
    m_thresholdVisible = visible;
    update();
}

void ChartViewWidget::setData1Color(const QColor &color)
{
    qCDebug(app) << "ChartViewWidget::setData1Color";
    m_data1Color = color;
}

void ChartViewWidget::setFixedMaxData(qreal max)
{
    m_fixedMaxData = max;
    if (max > 0) {
        m_maxData = QVariant(max);
        m_maxData1 = QVariant(max);
        m_maxData2 = QVariant(max);
    }
    update();
}

void ChartViewWidget::addData1(const QVariant &data)
{
    // qCDebug(app) << "ChartViewWidget::addData1";
    if (m_paused)
        return;
    m_data1Invalid = false;
    m_listData1 << data;
    if (m_listData1.size() > m_maxDataCount + 1) {
        qCDebug(app) << "Data1 list is full, pop one";
        m_listData1.pop_front();
    }

    if (m_fixedMaxData > 0)
        return;

    auto maxElement = std::max_element(m_listData1.begin(), m_listData1.end(),
        [](const QVariant &a, const QVariant &b) {
            return a.toLongLong() < b.toLongLong();
        });
    const QVariant &maxdata = *maxElement;
    if (maxdata.toLongLong() > 0 && maxdata != m_maxData1) {
        qCDebug(app) << "Updating max data 1";
        m_maxData1 = QVariant(maxdata.toLongLong() * 1.1);
        m_maxData = qMax(m_maxData1.toLongLong(), m_maxData2.toLongLong());

        // 这边需要通过当前的图标界面类型去区分, 内存和磁盘统一处理
        if (m_speedAxis) {
            if (m_viewType == BLOCK_CHART || m_viewType == MEM_CHART)
                setAxisTitle(formatUnit_memory_disk(m_maxData, B, 1, true));
            else
                setAxisTitle(formatUnit_net(m_maxData, B, 1, true));
        }

    } else {
        qCDebug(app) << "Data 1 is zero, setting axis to zero";
        // when the data hold the zero num,we should set the chart max value as 0
        if (m_speedAxis) {
            if (m_viewType == BLOCK_CHART || m_viewType == MEM_CHART)
                setAxisTitle(formatUnit_memory_disk(0, B, 1, true));
            else
                setAxisTitle(formatUnit_net(0, B, 1, true));
        }
    }
}

void ChartViewWidget::setData2Color(const QColor &color)
{
    qCDebug(app) << "ChartViewWidget::setData2Color";
    m_data2Color = color;
}

void ChartViewWidget::addData2(const QVariant &data)
{
    if (m_paused)
        return;
    m_data2Invalid = false;
    m_listData2 << data;
    if (m_listData2.size() > m_maxDataCount + 1) {
        qCDebug(app) << "Data2 list is full, pop one";
        m_listData2.pop_front();
    }

    if (m_fixedMaxData > 0)
        return;

    auto maxElement = std::max_element(m_listData2.begin(), m_listData2.end(),
        [](const QVariant &a, const QVariant &b) {
            return a.toDouble() < b.toDouble();
        });
    const QVariant &maxdata = *maxElement;
    if (maxdata.toLongLong() > 0 && maxdata != m_maxData2) {
        qCDebug(app) << "Updating max data 2";
        m_maxData2 = QVariant(maxdata.toLongLong() * 1.1);
        m_maxData = qMax(m_maxData1.toLongLong(), m_maxData2.toLongLong());

        if (m_speedAxis) {
            if (m_viewType == BLOCK_CHART || m_viewType == MEM_CHART)
                setAxisTitle(formatUnit_memory_disk(m_maxData, B, 1, true));
            else
                setAxisTitle(formatUnit_net(m_maxData, B, 1, true));
        }

    } else {
        qCDebug(app) << "Data 2 is zero, setting axis to zero";
        // when the data hold the zero num,we should set the chart max value as 0
        if (m_speedAxis) {
            if (m_viewType == BLOCK_CHART || m_viewType == MEM_CHART)
                setAxisTitle(formatUnit_memory_disk(0, B, 1, true));
            else
                setAxisTitle(formatUnit_net(0, B, 1, true));
        }
    }
}

void ChartViewWidget::setAxisTitle(const QString &text)
{
    qCDebug(app) << "ChartViewWidget::setAxisTitle:" << text;
    m_axisTitle = text;
    update();
}

void ChartViewWidget::changeFont(const QFont &font)
{
    qCDebug(app) << "ChartViewWidget::changeFont";
    Q_UNUSED(font)
    m_textfont = DFontSizeManager::instance()->get(DFontSizeManager::T8);
}

void ChartViewWidget::resizeEvent(QResizeEvent *event)
{
    // qCDebug(app) << "ChartViewWidget::resizeEvent";
    QWidget::resizeEvent(event);
    drawBackPixmap();
}

void ChartViewWidget::getPainterPathByData(const QList<QVariant> &listData, QPainterPath &path, QVariant maxYvalue)
{
    // qCDebug(app) << "ChartViewWidget::getPainterPathByData";
    qreal offsetX = 0;
    qreal distance = m_chartRect.width() * 1.0 / m_maxDataCount;
    int dataCount = listData.size();
    int startIndex = qMax(0, dataCount - m_maxDataCount - 1);

    qlonglong maxL = maxYvalue.toLongLong();
    const QVariant &lastData = listData.last();
    if (lastData.canConvert(QMetaType::Double))
        path.moveTo(offsetX, -m_chartRect.height() * lastData.toDouble() * 1.0 / maxL);
    else
        path.moveTo(offsetX, -m_chartRect.height() * lastData.toLongLong() * 1.0 / maxL);

    for (int i = dataCount - 1;  i > startIndex; i--) {
        QPointF sp;
        QPointF ep;

        if (listData[i].canConvert(QMetaType::Double)) {
            sp = QPointF(offsetX, -m_chartRect.height() * listData[i].toDouble() / maxL);
            ep = QPointF(offsetX - distance, -m_chartRect.height() * listData[i - 1].toDouble() / maxL);
        } else {
            sp = QPointF(offsetX, -m_chartRect.height() * listData[i].toLongLong() / maxL);
            ep = QPointF(offsetX - distance, -m_chartRect.height() * listData[i - 1].toLongLong() / maxL);
        }

        offsetX -= distance;

        QPointF c1 = QPointF((sp.x() + ep.x()) / 2.0, sp.y());
        QPointF c2 = QPointF((sp.x() + ep.x()) / 2.0, ep.y());
        path.cubicTo(c1, c2, ep);
    }

}

void ChartViewWidget::drawData1(QPainter *painter)
{
    // qCDebug(app) << "ChartViewWidget::drawData1";
    if (m_listData1.size() <= 0) {
        qCDebug(app) << "No data for drawData1";
        return;
    }

    painter->save();
    painter->setClipRect(m_chartRect.adjusted(1, -1, 1, 1));

    QPainterPath path;
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(m_data1Color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->translate(m_chartRect.bottomRight() + QPoint(1, 1));

    getPainterPathByData(m_listData1, path, m_maxData);
    painter->drawPath(path);
    painter->restore();
}

void ChartViewWidget::drawData2(QPainter *painter)
{
    // qCDebug(app) << "ChartViewWidget::drawData2";
    if (m_listData2.size() <= 0) {
        qCDebug(app) << "No data for drawData2";
        return;
    }

    painter->save();
    painter->setClipRect(m_chartRect.adjusted(1, -1, 1, 1));

    QPainterPath path;
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(m_data2Color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->translate(m_chartRect.bottomRight() + QPoint(1, 1));

    getPainterPathByData(m_listData2, path, m_maxData);
    painter->drawPath(path);
    painter->restore();
}

void ChartViewWidget::drawBackPixmap()
{
    // qCDebug(app) << "ChartViewWidget::drawBackPixmap";
    if (this->width() == 0 || this->height() == 0) {
        qCDebug(app) << "Cannot draw back pixmap, invalid widget size";
        return;
    }

    m_backPixmap = QPixmap(this->size());
    m_backPixmap.fill(Qt::transparent);

    QPainter painter(&m_backPixmap);

    // init colors
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto palette = dAppHelper->applicationPalette();
    QColor frameColor = palette.color(DPalette::TextTips);
    frameColor.setAlphaF(0.3);

    int penSize = 1;
    painter.setPen(QPen(frameColor, penSize));
    painter.setBrush(palette.color(QPalette::Base));
    painter.setFont(m_textfont);

    int gridX = penSize;
    int gridY = penSize + painter.fontMetrics().height();
    int gridWidth = this->width() - 2 * penSize;
    int gridHeight = this->height() - 2 * gridY;

    QPainterPath framePath;
    m_chartRect = QRect(gridX, gridY, gridWidth, gridHeight);

    framePath.addRect(m_chartRect);
    painter.drawPath(framePath);

    // Draw grid.
    QPen gridPen;
    QVector<qreal> dashes;
    qreal space = 2;
    dashes << space << space;
    gridPen.setDashPattern(dashes);
    gridPen.setColor(frameColor);
    //set to 0 lead to line with always 1px
    gridPen.setWidth(0);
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
}

void ChartViewWidget::drawAxisText(QPainter *painter)
{
    // qCDebug(app) << "ChartViewWidget::drawAxisText";
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto palette = dAppHelper->applicationPalette();
    QColor color = palette.color(DPalette::ToolTipText);
    color.setAlphaF(0.3);
    painter->setPen(color);
    painter->setFont(m_textfont);
    painter->drawText(0, 0, this->width(), painter->fontMetrics().height(), Qt::AlignRight | Qt::AlignVCenter, m_axisTitle);

    QRect bottomTextRect(0, this->height() - painter->fontMetrics().height(), this->width(), painter->fontMetrics().height());
    painter->drawText(bottomTextRect, Qt::AlignRight | Qt::AlignVCenter, "0");
    painter->drawText(bottomTextRect, Qt::AlignLeft | Qt::AlignVCenter, tr("60 seconds"));
}

void ChartViewWidget::paintEvent(QPaintEvent *event)
{
    // qCDebug(app) << "ChartViewWidget::paintEvent";
    QWidget::paintEvent(event);

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);
    painter.drawPixmap(0, 0, m_backPixmap);

    if (m_multiSeriesMode) {
        drawMultiSeries(&painter);
    } else {
        drawData1(&painter);
        drawData2(&painter);
    }
    drawAxisText(&painter);

    if (m_thresholdVisible && m_chartRect.isValid()) {
        painter.save();
        QPen thresholdPen(m_data1Color, 1, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
        thresholdPen.setColor(QColor(255, 0, 0));
        painter.setPen(thresholdPen);
        int y = m_chartRect.bottom() - static_cast<int>(m_chartRect.height() * m_thresholdValue / 100.0);
        painter.drawLine(m_chartRect.left(), y, m_chartRect.right(), y);
        painter.restore();
    }

    if (m_crosshairEnabled && m_crosshairX >= 0 && m_chartRect.contains(m_crosshairX, m_crosshairY)) {
        if (m_multiSeriesMode) {
            drawMultiSeriesTooltip(&painter);
            // Draw crosshair lines for multi-series mode
            painter.save();
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
            const auto &palette = DApplicationHelper::instance()->applicationPalette();
#else
            const auto &palette = DGuiApplicationHelper::instance()->applicationPalette();
#endif
            QPen crosshairPen(palette.color(DPalette::TextTips), 1, Qt::DashLine);
            painter.setPen(crosshairPen);
            painter.drawLine(m_crosshairX, m_chartRect.top(), m_crosshairX, m_chartRect.bottom());
            painter.restore();
        } else {
        painter.save();
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        const auto &palette = DApplicationHelper::instance()->applicationPalette();
#else
        const auto &palette = DGuiApplicationHelper::instance()->applicationPalette();
#endif
        QPen crosshairPen(palette.color(DPalette::TextTips), 1, Qt::DashLine);
        painter.setPen(crosshairPen);
        painter.drawLine(m_chartRect.left(), m_crosshairY, m_chartRect.right(), m_crosshairY);
        painter.drawLine(m_crosshairX, m_chartRect.top(), m_crosshairX, m_chartRect.bottom());

        // Value overlay: show data values at crosshair position
        if (m_chartRect.width() > 0 && m_listData1.size() > 0) {
            qreal chartX = (m_crosshairX - m_chartRect.left()) / static_cast<qreal>(m_chartRect.width());
            int dataIdx = static_cast<int>(chartX * (m_listData1.size() - 1));
            dataIdx = qBound(0, dataIdx, m_listData1.size() - 1);

            // Build overlay text
            QString overlayText;
            if (!m_data1Label.isEmpty()) {
                overlayText += m_data1Label + ": ";
                overlayText += (m_data1Invalid ? "--" : m_listData1[dataIdx].toString());
            } else {
                overlayText += (m_data1Invalid ? "--" : m_listData1[dataIdx].toString());
            }
            if (m_listData2.size() > dataIdx) {
                if (!overlayText.isEmpty()) overlayText += "\n";
                if (!m_data2Label.isEmpty()) {
                    overlayText += m_data2Label + ": ";
                }
                overlayText += (m_data2Invalid ? "--" : m_listData2[dataIdx].toString());
            }

            if (!overlayText.isEmpty()) {
                // Draw dark background overlay
                QFont overlayFont = m_textfont;
                overlayFont.setPointSizeF(overlayFont.pointSizeF() - 1);
                painter.setFont(overlayFont);
                QFontMetrics fm(overlayFont);
                QStringList lines = overlayText.split('\n');
                int textWidth = 0;
                int textHeight = 0;
                for (const auto &line : lines) {
                    textWidth = qMax(textWidth, fm.horizontalAdvance(line));
                    textHeight += fm.height();
                }
                int padding = 6;
                int boxW = textWidth + padding * 2;
                int boxH = textHeight + padding * 2;
                int boxX = m_crosshairX + 10;
                if (boxX + boxW > m_chartRect.right()) {
                    boxX = m_crosshairX - boxW - 10;
                }
                int boxY = m_chartRect.top() + 5;

                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(31, 38, 52, 220));
                painter.drawRoundedRect(QRect(boxX, boxY, boxW, boxH), 4, 4);

                painter.setPen(QColor("#93C5FD"));
                int textY = boxY + padding + fm.ascent();
                for (const auto &line : lines) {
                    painter.drawText(QRect(boxX + padding, textY - fm.ascent(), textWidth, fm.height()),
                                     Qt::AlignLeft | Qt::AlignVCenter, line);
                    textY += fm.height();
                }
            }
        }
        painter.restore();

        // Propagate crosshair X to linked charts
        for (auto *linked : m_linkedCharts) {
            if (linked && linked != this) {
                linked->m_crosshairX = m_crosshairX;
                linked->m_crosshairY = m_crosshairY;
                linked->update();
            }
        }
    }

    } // end else (non-multi-series crosshair)

    if (m_zoomEnabled && m_dragging && m_zoomStart != m_zoomEnd) {
        painter.save();
        QRect zoomRect(QPoint(qMin(m_zoomStart, m_zoomEnd), m_chartRect.top()),
                       QPoint(qMax(m_zoomStart, m_zoomEnd), m_chartRect.bottom()));
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        const auto &palette2 = DApplicationHelper::instance()->applicationPalette();
#else
        const auto &palette2 = DGuiApplicationHelper::instance()->applicationPalette();
#endif
        QColor fillColor = palette2.color(DPalette::Highlight);
        fillColor.setAlphaF(0.2);
        painter.fillRect(zoomRect, fillColor);
        painter.restore();
    }
}

void ChartViewWidget::setCrosshairEnabled(bool enabled)
{
    m_crosshairEnabled = enabled;
    setMouseTracking(enabled);
    update();
}

void ChartViewWidget::setPaused(bool paused)
{
    m_paused = paused;
}

void ChartViewWidget::setZoomEnabled(bool enabled)
{
    m_zoomEnabled = enabled;
    setMouseTracking(enabled);
}

void ChartViewWidget::clearData()
{
    m_listData1.clear();
    m_listData2.clear();
    m_data1Invalid = false;
    m_data2Invalid = false;
    update();
}

void ChartViewWidget::setDataInvalid(int dataIndex)
{
    if (dataIndex == 0)
        m_data1Invalid = true;
    else if (dataIndex == 1)
        m_data2Invalid = true;
    update();
}

QByteArray ChartViewWidget::exportCsv() const
{
    QByteArray csv;
    csv.append("index,data1,data2\n");
    int count = qMax(m_listData1.size(), m_listData2.size());
    for (int i = 0; i < count; ++i) {
        QString data1Str;
        QString data2Str;
        if (i < m_listData1.size()) {
            if (m_data1Invalid)
                data1Str = QStringLiteral("--");
            else
                data1Str = m_listData1[i].toString();
        }
        if (i < m_listData2.size()) {
            if (m_data2Invalid)
                data2Str = QStringLiteral("--");
            else
                data2Str = m_listData2[i].toString();
        }
        // CSV escaping: wrap in quotes if contains comma
        if (data1Str.contains(','))
            data1Str = "\"" + data1Str.replace("\"", "\"\"") + "\"";
        if (data2Str.contains(','))
            data2Str = "\"" + data2Str.replace("\"", "\"\"") + "\"";
        csv.append(QString("%1,%2,%3\n").arg(i).arg(data1Str).arg(data2Str).toUtf8());
    }
    return csv;
}

QPixmap ChartViewWidget::exportPng() const
{
    QPixmap pixmap(size());
    pixmap.fill(Qt::transparent);
    const_cast<ChartViewWidget*>(this)->render(&pixmap);
    return pixmap;
}

void ChartViewWidget::setData1Label(const QString &label)
{
    m_data1Label = label;
}

void ChartViewWidget::setData2Label(const QString &label)
{
    m_data2Label = label;
}

void ChartViewWidget::resetZoom()
{
    m_zoomFactor = 1.0;
    m_zoomStart = 0;
    m_zoomEnd = 0;
    m_zoomApplied = false;
    update();
}

QByteArray ChartViewWidget::exportCsvEnhanced(const QString &viewName, int sampleInterval) const
{
    QByteArray csv;
    // UTF-8 BOM
    csv.append("\xef\xbb\xbf");

    // Header: Time, label1, label2
    QString h1 = m_data1Label.isEmpty() ? QStringLiteral("data1") : m_data1Label;
    QString h2 = m_data2Label.isEmpty() ? QStringLiteral("data2") : m_data2Label;
    csv.append(QString("Time,%1,%2\n").arg(h1, h2).toUtf8());

    int count = qMax(m_listData1.size(), m_listData2.size());
    int interval = sampleInterval > 0 ? sampleInterval : 1;
    for (int i = 0; i < count; ++i) {
        int secondsAgo = (count - 1 - i) * interval;
        QDateTime dt = QDateTime::currentDateTime().addSecs(-secondsAgo);
        csv.append(dt.toString("HH:mm:ss").toUtf8());

        if (i < m_listData1.size()) {
            csv.append(",");
            if (m_data1Invalid) {
                csv.append("--");
            } else {
                csv.append(m_listData1[i].toString().toUtf8());
            }
        } else {
            csv.append(",");
        }

        if (i < m_listData2.size()) {
            csv.append(",");
            if (m_data2Invalid) {
                csv.append("--");
            } else {
                csv.append(m_listData2[i].toString().toUtf8());
            }
        }
        csv.append("\n");
    }
    return csv;
}

QPixmap ChartViewWidget::exportPngEnhanced(const QString &viewName, int monitorDuration, int sampleInterval) const
{
    int w = qMax(width(), 800);
    int h = height() + 80;
    QPixmap pixmap(w, h);
    pixmap.fill(Qt::white);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    // Title
    QFont titleFont = painter.font();
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor("#1E293B"));
    painter.drawText(QRect(10, 5, w - 20, 30),
                     Qt::AlignLeft | Qt::AlignVCenter, viewName);

    // Time window info
    QFont infoFont = painter.font();
    infoFont.setBold(false);
    infoFont.setPointSizeF(infoFont.pointSizeF() - 1);
    painter.setFont(infoFont);
    painter.setPen(QColor("#6B7280"));
    painter.drawText(QRect(10, 35, w - 20, 20),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QString("Window: %1s | Sample: %2s").arg(monitorDuration).arg(sampleInterval));

    // Legend
    int legendX = w - 300;
    int legendY = 15;
    if (!m_data1Label.isEmpty()) {
        painter.setPen(QPen(m_data1Color, 3));
        painter.drawLine(legendX, legendY + 8, legendX + 20, legendY + 8);
        painter.setPen(QColor("#374151"));
        painter.drawText(QRect(legendX + 25, legendY, 120, 20),
                         Qt::AlignLeft | Qt::AlignVCenter, m_data1Label);
    }
    if (!m_data2Label.isEmpty()) {
        int lx = legendX + 140;
        painter.setPen(QPen(m_data2Color, 3));
        painter.drawLine(lx, legendY + 8, lx + 20, legendY + 8);
        painter.setPen(QColor("#374151"));
        painter.drawText(QRect(lx + 25, legendY, 120, 20),
                         Qt::AlignLeft | Qt::AlignVCenter, m_data2Label);
    }

    // Render chart
    const_cast<ChartViewWidget*>(this)->render(&painter, QPoint(0, 60));

    return pixmap;
}

void ChartViewWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_crosshairEnabled) {
        m_crosshairX = event->pos().x();
        m_crosshairY = event->pos().y();
        update();
    }
    if (m_zoomEnabled && m_dragging) {
        m_zoomEnd = event->pos().x();
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void ChartViewWidget::mousePressEvent(QMouseEvent *event)
{
    if (m_zoomEnabled && event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragStartX = event->pos().x();
        m_zoomStart = m_dragStartX;
        m_zoomEnd = m_dragStartX;
    }
    QWidget::mousePressEvent(event);
}

void ChartViewWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_zoomEnabled && m_dragging) {
        m_dragging = false;
        m_zoomEnd = event->pos().x();
        if (qAbs(m_zoomEnd - m_zoomStart) > 10) {
            m_zoomFactor = static_cast<double>(m_chartRect.width()) / qAbs(m_zoomEnd - m_zoomStart);
            m_zoomFactor = qBound(1.0, m_zoomFactor, 10.0);
            m_zoomApplied = true;
        }
        update();
    }
    QWidget::mouseReleaseEvent(event);
}



void ChartViewWidget::setMultiSeriesMode(bool enabled)
{
    m_multiSeriesMode = enabled;
    if (enabled) {
        setFixedMaxData(100.0);
    }
    update();
}

void ChartViewWidget::addSeries(const QString &key, const QColor &color, const QString &label)
{
    // Check if series already exists
    for (auto &s : m_series) {
        if (s.key == key) {
            s.color = color;
            s.label = label;
            return;
        }
    }
    ChartSeries s;
    s.key = key;
    s.color = color;
    s.label = label;
    s.visible = true;
    m_series.append(s);
    update();
}

void ChartViewWidget::removeSeries(const QString &key)
{
    for (int i = 0; i < m_series.size(); ++i) {
        if (m_series[i].key == key) {
            m_series.removeAt(i);
            break;
        }
    }
    update();
}

void ChartViewWidget::setSeriesVisible(const QString &key, bool visible)
{
    for (auto &s : m_series) {
        if (s.key == key) {
            s.visible = visible;
            break;
        }
    }
    update();
}

void ChartViewWidget::addSeriesData(const QString &key, const QVariant &data, bool invalid, const QVariant &rawData)
{
    if (m_paused) return;
    for (auto &s : m_series) {
        if (s.key == key) {
            s.data.append(data);
            s.invalid.append(invalid);
            s.rawData.append(rawData);
            while (s.data.size() > m_maxDataCount + 1) {
                s.data.pop_front();
                s.invalid.pop_front();
                s.rawData.pop_front();
            }
            break;
        }
    }
    update();
}

void ChartViewWidget::clearSeriesData()
{
    for (auto &s : m_series) {
        s.data.clear();
        s.rawData.clear();
        s.invalid.clear();
    }
    update();
}

void ChartViewWidget::setSeriesUseRawTooltip(const QString &key, bool enabled)
{
    for (auto &s : m_series) {
        if (s.key == key) {
            s.useRawInTooltip = enabled;
            return;
        }
    }
}

void ChartViewWidget::drawMultiSeries(QPainter *painter)
{
    if (m_series.isEmpty()) return;

    painter->save();
    painter->setClipRect(m_chartRect.adjusted(1, -1, 1, 1));
    painter->translate(m_chartRect.bottomRight() + QPoint(1, 1));

    QVariant maxY = (m_fixedMaxData > 0) ? QVariant(m_fixedMaxData) : m_maxData;

    // Find the series with the highest current (last) value for area fill
    int maxIdx = -1;
    qreal maxVal = -1;
    for (int i = 0; i < m_series.size(); ++i) {
        if (!m_series[i].visible || m_series[i].data.isEmpty()) continue;
        qreal v = m_series[i].data.last().toDouble();
        if (v > maxVal) {
            maxVal = v;
            maxIdx = i;
        }
    }

    // Draw area fill for highest series
    if (maxIdx >= 0 && !m_series[maxIdx].data.isEmpty()) {
        QPainterPath fillPath;
        getPainterPathByData(m_series[maxIdx].data, fillPath, maxY);
        // Close path to bottom for fill
        qreal distance = m_chartRect.width() * 1.0 / m_maxDataCount;
        fillPath.lineTo(0, 0);
        fillPath.closeSubpath();

        QColor fillColor = m_series[maxIdx].color;
        fillColor.setAlphaF(0.08);
        painter->setBrush(fillColor);
        painter->setPen(Qt::NoPen);
        painter->drawPath(fillPath);
    }

    // Draw all visible series lines
    painter->setBrush(Qt::NoBrush);
    for (const auto &s : m_series) {
        if (!s.visible || s.data.isEmpty()) continue;
        QPainterPath path;
        painter->setPen(QPen(s.color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        getPainterPathByData(s.data, path, maxY);
        painter->drawPath(path);
    }

    painter->restore();
}

static QString formatRateTooltip(qreal bytesPerSec)
{
    if (bytesPerSec < 1024.0) {
        return QString::number(bytesPerSec, 'f', 1) + " B/s";
    } else if (bytesPerSec < 1024.0 * 1024.0) {
        return QString::number(bytesPerSec / 1024.0, 'f', 1) + " KB/s";
    } else {
        return QString::number(bytesPerSec / (1024.0 * 1024.0), 'f', 1) + " MB/s";
    }
}

void ChartViewWidget::drawMultiSeriesTooltip(QPainter *painter)
{
    if (!m_crosshairEnabled || m_crosshairX < 0 || !m_chartRect.contains(m_crosshairX, m_crosshairY))
        return;
    if (m_series.isEmpty()) return;

    // Calculate data index from crosshair X
    if (m_chartRect.width() <= 0) return;
    qreal chartRatio = (m_crosshairX - m_chartRect.left()) / static_cast<qreal>(m_chartRect.width());
    // Find max data count
    int maxDataCount = 0;
    for (const auto &s : m_series) {
        if (s.visible) maxDataCount = qMax(maxDataCount, s.data.size());
    }
    if (maxDataCount == 0) return;

    int dataIdx = static_cast<int>(chartRatio * (maxDataCount - 1));
    dataIdx = qBound(0, dataIdx, maxDataCount - 1);

    // Build tooltip rows: (color, label, value)
    struct TooltipRow {
        QColor color;
        QString label;
        QString value;
        qreal sortValue;
    };
    QList<TooltipRow> rows;

    for (const auto &s : m_series) {
        if (!s.visible) continue;
        TooltipRow row;
        row.color = s.color;
        row.label = s.label;
        if (dataIdx < s.data.size()) {
            if (dataIdx < s.invalid.size() && s.invalid[dataIdx]) {
                row.value = tr("Not ready");
                row.sortValue = -1;
            } else if (s.useRawInTooltip && dataIdx < s.rawData.size()) {
                qreal rawVal = s.rawData[dataIdx].toDouble();
                row.value = formatRateTooltip(rawVal);
                row.sortValue = s.data[dataIdx].toDouble();
            } else {
                qreal v = s.data[dataIdx].toDouble();
                row.value = QString::number(v, 'f', 1) + m_seriesValueSuffix;
                row.sortValue = v;
            }
        } else {
            row.value = tr("Not ready");
            row.sortValue = -1;
        }
        rows.append(row);
    }

    if (rows.isEmpty()) return;

    // Sort by value descending
    std::sort(rows.begin(), rows.end(), [](const TooltipRow &a, const TooltipRow &b) {
        return a.sortValue > b.sortValue;
    });

    // Calculate time string
    int secondsAgo = (maxDataCount - 1 - dataIdx) * 1; // 1 second sample interval
    QString timeStr = QDateTime::currentDateTime().addSecs(-secondsAgo).toString("HH:mm:ss");
    QString title = tr("Snapshot") + " \xc2\xb7 " + timeStr;

    // Draw tooltip
    QFont titleFont = m_textfont;
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() - 1);
    QFont rowFont = m_textfont;
    rowFont.setPointSizeF(rowFont.pointSizeF() - 1);
    QFontMetrics titleFm(titleFont);
    QFontMetrics rowFm(rowFont);

    int padding = 12;
    int dotSize = 7;
    int spacing = 6;
    int minWidth = 214;

    int textWidth = titleFm.horizontalAdvance(title);
    for (const auto &r : rows) {
        int rowW = rowFm.horizontalAdvance(r.label) + dotSize + spacing + 10 + rowFm.horizontalAdvance(r.value);
        textWidth = qMax(textWidth, rowW);
    }
    int boxW = qMax(minWidth, textWidth + padding * 2);
    int boxH = titleFm.height() + padding + rows.size() * (rowFm.height() + 4) + padding;

    int boxX = m_crosshairX + 12;
    if (boxX + boxW > m_chartRect.right() + 10) {
        boxX = m_crosshairX - boxW - 12;
    }
    int boxY = m_chartRect.top() + 30;

    painter->save();
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(31, 38, 52, 240));
    painter->drawRoundedRect(QRect(boxX, boxY, boxW, boxH), 8, 8);
    painter->setPen(QPen(QColor(255, 255, 255, 20), 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRect(boxX, boxY, boxW, boxH), 8, 8);

    // Title
    painter->setFont(titleFont);
    painter->setPen(QColor("#93C5FD"));
    painter->drawText(QRect(boxX + padding, boxY + padding, boxW - padding * 2, titleFm.height()),
                     Qt::AlignLeft | Qt::AlignVCenter, title);

    // Separator
    int sepY = boxY + padding + titleFm.height() + 2;
    painter->setPen(QPen(QColor(255, 255, 255, 38), 1));
    painter->drawLine(boxX + padding, sepY, boxX + boxW - padding, sepY);

    // Rows
    painter->setFont(rowFont);
    int rowY = sepY + 6;
    for (const auto &r : rows) {
        // Color dot
        painter->setPen(Qt::NoPen);
        painter->setBrush(r.color);
        painter->drawEllipse(QPointF(boxX + padding + dotSize / 2.0, rowY + rowFm.height() / 2.0), dotSize / 2.0, dotSize / 2.0);

        // Label
        painter->setPen(QColor("#F9FAFB"));
        painter->drawText(QRect(boxX + padding + dotSize + spacing, rowY, boxW / 2 - padding, rowFm.height()),
                         Qt::AlignLeft | Qt::AlignVCenter, r.label);

        // Value
        painter->drawText(QRect(boxX + boxW / 2, rowY, boxW / 2 - padding, rowFm.height()),
                         Qt::AlignRight | Qt::AlignVCenter, r.value);

        rowY += rowFm.height() + 4;
    }

    painter->restore();
}


void ChartViewWidget::leaveEvent(QEvent *event)
{
    m_crosshairX = -1;
    m_crosshairY = -1;
    update();
    QWidget::leaveEvent(event);
}
