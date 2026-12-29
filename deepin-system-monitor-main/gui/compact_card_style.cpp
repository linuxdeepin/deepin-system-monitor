// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compact_card_style.h"

#include <DWidget>
#include <DGuiApplicationHelper>
#include <DPalette>
#include <QPainterPath>

#include <cmath>

DWIDGET_USE_NAMESPACE
DGUI_USE_NAMESPACE

namespace CompactCard {

QColor sectionColor()
{
    return QColor("#0081FF");
}

QColor titleColor(const Dtk::Gui::DPalette &palette)
{
#ifndef THEME_FALLBACK_COLOR
    return palette.color(DPalette::TextTitle);
#else
    return palette.color(DPalette::Text);
#endif
}

QColor statColor(const Dtk::Gui::DPalette &palette)
{
    return palette.color(DPalette::TextTips);
}

QFont titleFont(const QFont &base)
{
    QFont font = base;
    font.setWeight(QFont::Medium);
    font.setPointSizeF(font.pointSizeF() - 1);
    return font;
}

QFont statFont(const QFont &base)
{
    QFont font = base;
    font.setPointSizeF(font.pointSizeF() - 1);
    return font;
}

QString temperatureText(double temperature)
{
    if (std::isnan(temperature))
        return QStringLiteral("--");
    return QString::number(temperature, 'f', 1) + " °C";
}

int drawSectionDot(QPainter &painter, int x, const QRect &rowRect, const QColor &color)
{
    const QRectF dotRect(x, rowRect.y() + (rowRect.height() - kSectionSize) / 2.0,
                         kSectionSize, kSectionSize);
    QPainterPath path;
    path.addRoundedRect(dotRect, kSectionSize / 2.0, kSectionSize / 2.0);
    painter.fillPath(path, color);
    return x + kSectionSize + kSectionSpacing;
}

void drawTemperature(QPainter &painter, const QRect &rowRect, const QString &text,
                     const QFont &font, const QColor &color)
{
    if (text.isEmpty())
        return;
    painter.save();
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(rowRect.adjusted(0, 0, -kRightMargin, 0),
                     Qt::AlignRight | Qt::AlignVCenter, text);
    painter.restore();
}

} // namespace CompactCard
