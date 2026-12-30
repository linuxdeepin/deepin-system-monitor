// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "disk_monitor.h"

#include "gui/ui_common.h"
#include "common/common.h"
#include "system/device_db.h"
#include "system/diskio_info.h"
#include "system/hwmon_reader.h"
#include "system/block_device_info_db.h"
#include "system/system_monitor.h"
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

#include <cmath>
#include <limits>

DWIDGET_USE_NAMESPACE
using namespace core::system;
using namespace common;
using namespace common::format;
using namespace DDLog;

namespace {

// First readable disk temperature across block devices; NaN when none is available
double firstDiskTemperature()
{
    auto *db = DeviceDB::instance();
    if (!db || !db->hwmonReader() || !db->blockDeviceInfoDB())
        return std::numeric_limits<double>::quiet_NaN();

    const auto devices = db->blockDeviceInfoDB()->deviceList();
    for (const BlockDevice &device : devices) {
        const double temperature = db->hwmonReader()->readDiskTemperature(QString::fromUtf8(device.deviceName()));
        if (!std::isnan(temperature))
            return temperature;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace

DiskMonitor::DiskMonitor(QWidget *parent)
    : QWidget(parent)
{
    qCDebug(app) << "DiskMonitor constructor";
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif

    int statusBarMaxWidth = common::getStatusBarMaxWidth();
    setFixedWidth(statusBarMaxWidth);
    // Keep the ring clear of the card edge: 10px side margin, consistent
    // with the chart margins of the other cards
    m_ringCenterPointerX = rect().width() - m_outsideRingRadius - 10;
    setFixedHeight(160);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    connect(dAppHelper, &DApplicationHelper::themeTypeChanged, this, &DiskMonitor::changeTheme);
#else
    connect(dAppHelper, &DGuiApplicationHelper::themeTypeChanged, this, &DiskMonitor::changeTheme);
#endif
    m_themeType = dAppHelper->themeType();
    changeTheme(m_themeType);

    connect(SystemMonitor::instance(), &SystemMonitor::statInfoUpdated, this, &DiskMonitor::updateStatus);

    changeFont(DApplication::font());
    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &DiskMonitor::changeFont);
}

DiskMonitor::~DiskMonitor()
{
    qCDebug(app) << "DiskMonitor destructor";
}

void DiskMonitor::updateStatus()
{
    auto *db = DeviceDB::instance();
    if (!db || !db->diskIoInfo())
        return;

    m_readBps = db->diskIoInfo()->diskIoReadBps();
    m_writeBps = db->diskIoInfo()->diskIoWriteBps();
    m_temperature = firstDiskTemperature();
    update();
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
void DiskMonitor::changeTheme(DApplicationHelper::ColorType themeType)
#else
void DiskMonitor::changeTheme(DGuiApplicationHelper::ColorType themeType)
#endif
{
    m_themeType = themeType;

    switch (m_themeType) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    case DApplicationHelper::LightType:
#else
    case DGuiApplicationHelper::LightType:
#endif
        m_ringBackgroundColor = "#000000";
        m_icon = QIcon(iconPathFromQrc("light/icon_disk_light.svg"));
        break;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    case DApplicationHelper::DarkType:
#else
    case DGuiApplicationHelper::DarkType:
#endif
        m_ringBackgroundColor = "#FFFFFF";
        m_icon = QIcon(iconPathFromQrc("dark/icon_disk_light.svg"));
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
}

void DiskMonitor::changeFont(const QFont &font)
{
    m_titleFont = font;
    m_titleFont.setPointSizeF(m_titleFont.pointSizeF() + 12);
    m_contentFont = font;
    m_contentFont.setWeight(QFont::Medium);
    m_contentFont.setPointSizeF(m_contentFont.pointSizeF() - 1);
    m_subContentFont = font;
    m_subContentFont.setPointSizeF(m_subContentFont.pointSizeF() - 1);
    m_percentFont = font;
    m_percentFont.setBold(true);
}

void DiskMonitor::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    int iconSize = 24;

    QString title = DApplication::translate("Process.Graph.View", "Disks");
    QFontMetrics fm(m_titleFont);
    QRect titleRect(rect().x() + iconSize, rect().y(),
                    fm.size(Qt::TextSingleLine, title).width(), fm.height());

    // Draw icon.
    QRect iconRect(rect().x() - 4, titleRect.y() + qCeil((titleRect.height() - iconSize) / 2.) + 2,
                   iconSize, iconSize);
    m_icon.paint(&painter, iconRect);

    // Draw title.
    painter.setPen(QPen(m_textColor));
    painter.setFont(m_titleFont);
    painter.drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter,
                     fm.elidedText(title, Qt::ElideRight,
                                   rect().width() - titleRect.x() - m_outsideRingRadius - 50));

    int spacing = 10;
    int sectionSize = 6;

    QString readTitle = DApplication::translate("Process.Graph.View", "Disk read");
    QString readContent = formatUnit_memory_disk(m_readBps, B, 1, true);
    QString writeTitle = DApplication::translate("Process.Graph.View", "Disk write");
    QString writeContent = formatUnit_memory_disk(m_writeBps, B, 1, true);

    titleRect.translate(0, 7);
    QFontMetrics fmRow(m_contentFont);
    QFontMetrics fmRowStat(m_subContentFont);
    QRect readRect(sectionSize * 2, titleRect.y() + titleRect.height(),
                   fmRow.size(Qt::TextSingleLine, readTitle).width(), fmRow.height());
    QRect readStatRect(readRect.x(), readRect.y() + readRect.height(),
                       fmRowStat.size(Qt::TextSingleLine, readContent).width(), fmRowStat.height());
    QRectF readIndicatorRect(0, readRect.y() + qCeil((readRect.height() - sectionSize) / 2.),
                             sectionSize, sectionSize);

    QPainterPath readSection;
    readSection.addEllipse(readIndicatorRect);
    painter.fillPath(readSection, m_readColor);

    painter.setFont(m_contentFont);
    painter.setPen(QPen(m_ltextColor));
    painter.drawText(readRect, Qt::AlignLeft | Qt::AlignVCenter,
                     fmRow.elidedText(readTitle, Qt::ElideRight,
                                      m_ringCenterPointerX - readRect.x() - m_outsideRingRadius));
    painter.setFont(m_subContentFont);
    painter.setPen(QPen(m_summaryColor));
    painter.drawText(readStatRect, Qt::AlignLeft | Qt::AlignVCenter, readContent);

    QFontMetrics fmWrite(m_contentFont);
    QFontMetrics fmWriteStat(m_subContentFont);
    QRect writeRect(readRect.x(), readStatRect.y() + readStatRect.height() + spacing,
                    fmWrite.size(Qt::TextSingleLine, writeTitle).width(), fmWrite.height());
    QRect writeStatRect(writeRect.x(), writeRect.y() + writeRect.height(),
                        fmWriteStat.size(Qt::TextSingleLine, writeContent).width(),
                        fmWriteStat.height());
    QRectF writeIndicatorRect(readIndicatorRect.x(),
                              writeRect.y() + qCeil((writeRect.height() - sectionSize) / 2.),
                              sectionSize, sectionSize);

    QPainterPath writeSection;
    writeSection.addEllipse(writeIndicatorRect);
    painter.fillPath(writeSection, m_writeColor);

    painter.setFont(m_contentFont);
    painter.setPen(QPen(m_ltextColor));
    painter.drawText(writeRect, writeTitle);
    painter.setFont(m_subContentFont);
    painter.setPen(QPen(m_summaryColor));
    painter.drawText(writeStatRect, Qt::AlignLeft | Qt::AlignVCenter, writeContent);

    // Ring shows the disk temperature on a 0-100 degree scale.
    const bool hasTemperature = !std::isnan(m_temperature);
    const qreal ringPercent = hasTemperature ? qBound(0.0, m_temperature / 100.0, 1.0) : 0.0;

    drawLoadingRing(painter, rect().x() + m_ringCenterPointerX, rect().y() + m_ringCenterPointerY,
                    m_outsideRingRadius, m_ringWidth, 270, 270, m_ringColor,
                    m_ringForegroundOpacity, m_ringBackgroundColor, m_ringBackgroundOpacity,
                    ringPercent);

    painter.setFont(m_percentFont);
    painter.setPen(QPen(m_ltextColor));
    painter.drawText(QRect(rect().x() + m_ringCenterPointerX - m_outsideRingRadius,
                           rect().y() + m_ringCenterPointerY - m_outsideRingRadius,
                           m_outsideRingRadius * 2, m_outsideRingRadius * 2),
                     Qt::AlignHCenter | Qt::AlignVCenter,
                     hasTemperature ? QString::number(m_temperature, 'f', 1) + " °C"
                                    : QStringLiteral("--"));

    int fixedHeight = writeStatRect.y() + writeStatRect.height();
    if (m_ringCenterPointerY + m_outsideRingRadius > fixedHeight)
        fixedHeight = m_ringCenterPointerY + m_outsideRingRadius;
    setFixedHeight(fixedHeight + 1);
}

void DiskMonitor::mouseReleaseEvent(QMouseEvent *ev)
{
    if (ev->button() == Qt::LeftButton)
        emit clicked("MSG_DISK");
}

void DiskMonitor::mouseMoveEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
}
