// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COMPACT_CARD_STYLE_H
#define COMPACT_CARD_STYLE_H

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPalette>
#include <DPalette>
#include <QRect>
#include <QString>

/**
 * @brief Shared visual style for side cards: section dot + title + temperature.
 *
 * CPU / disk / GPU / NPU cards share the font sizes, colors and temperature
 * placeholder defined here, so every card stays visually consistent.
 */
namespace CompactCard {

constexpr int kSectionSize = 6;      // section dot diameter
constexpr int kSectionSpacing = 4;   // gap between dot and title
constexpr int kRightMargin = 10;     // keep temperature away from the card edge

QColor sectionColor();
QColor titleColor(const Dtk::Gui::DPalette &palette);
QColor statColor(const Dtk::Gui::DPalette &palette);

// Title font: medium weight, size -1; body font: size -1
QFont titleFont(const QFont &base);
QFont statFont(const QFont &base);

// Temperature text; returns "--" when missing
QString temperatureText(double temperature);

// Draw the section dot on the left of rowRect, returns the title start x
int drawSectionDot(QPainter &painter, int x, const QRect &rowRect, const QColor &color);

// Draw the temperature on the right of rowRect: vertically centered, right aligned
void drawTemperature(QPainter &painter, const QRect &rowRect, const QString &text,
                     const QFont &font, const QColor &color);

} // namespace CompactCard

#endif // COMPACT_CARD_STYLE_H
