// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu_summary_table.h"
#include "device_metric_fields.h"
#include "device_summary_table_model.h"
#include "ddlog.h"
#include "common/common.h"

#include <QPainter>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif

#define SUMMARY_CHART_LINE_ALPH 0.13

DWIDGET_USE_NAMESPACE

using namespace DDLog;
using namespace core::system;

GPUSummaryTable::GPUSummaryTable(GPUInfoModel *model, QWidget *parent)
    : DTableView(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setObjectName("GPUSummaryTable");
    setAccessibleName("GPUSummaryTable");

    // Driven by the field table: new metrics need no change here
    m_model = new DeviceSummaryTableModel(
        buildGpuMetricFields(),
        [model](int deviceIndex) {
            if (!model || deviceIndex < 0 || deviceIndex >= model->deviceCount())
                return DeviceStat();
            return model->deviceAt(deviceIndex);
        },
        this);
    setModel(m_model);

    horizontalHeader()->setVisible(false);
    verticalHeader()->setVisible(false);
    horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    setItemDelegate(new BaseDetailItemDelegate(this));
    setGridStyle(Qt::NoPen);
    setSelectionMode(QAbstractItemView::NoSelection);
    setFocusPolicy(Qt::NoFocus);
    setFrameShape(QFrame::NoFrame);

    QScroller::grabGesture(this->viewport(), QScroller::LeftMouseButtonGesture);

    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    if (model)
        connect(model, &GPUInfoModel::modelUpdated, this, &GPUSummaryTable::onModelUpdate);

    updateFixedHeight();
}

void GPUSummaryTable::setDeviceIndex(int index)
{
    if (m_model)
        m_model->setDeviceIndex(index);
}

int GPUSummaryTable::deviceIndex() const
{
    return m_model ? m_model->deviceIndex() : 0;
}

void GPUSummaryTable::fontChanged(const QFont &font)
{
    m_font = font;
    m_font.setPointSizeF(m_font.pointSizeF() - 1);
    this->setFont(m_font);
    updateFixedHeight();
    update();
}

void GPUSummaryTable::updateFixedHeight()
{
    if (!m_model)
        return;
    const int rows = m_model->rowCount();
    if (rows <= 0)
        return;
    const int rowHeight = sizeHintForRow(0);
    if (rowHeight <= 0)
        return;
    // 5px frame/padding plus the row heights, matching the other summary tables
    setFixedHeight(rows * rowHeight + 7);
}

void GPUSummaryTable::onModelUpdate()
{
    if (m_model)
        m_model->refresh();
    updateFixedHeight();
    update();
}

void GPUSummaryTable::paintEvent(QPaintEvent *event)
{
    DTableView::paintEvent(event);

    QPainter painter(this->viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    const auto &palette = DApplicationHelper::instance()->applicationPalette();
#else
    const auto &palette = DGuiApplicationHelper::instance()->applicationPalette();
#endif
    QColor frameColor = palette.color(DPalette::FrameBorder);
    frameColor.setAlphaF(SUMMARY_CHART_LINE_ALPH);

    painter.setPen(QPen(frameColor, 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(this->horizontalHeader()->sectionSize(0) - 1, 2,
                     this->horizontalHeader()->sectionSize(0) - 1, this->viewport()->height() - 2);
    painter.drawRoundedRect(this->rect().adjusted(1, 1, -1, -1), 6, 6);
}
