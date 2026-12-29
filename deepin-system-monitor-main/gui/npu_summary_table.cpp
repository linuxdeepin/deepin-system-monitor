// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "npu_summary_table.h"
#include "device_metric_fields.h"
#include "device_summary_table_model.h"
#include "ddlog.h"
#include "common/common.h"

#include <QPainter>

using namespace DDLog;
using namespace core::system;

NPUSummaryTable::NPUSummaryTable(NPUInfoModel *model, QWidget *parent)
    : DTableView(parent)
{
    setObjectName("NPUSummaryTable");
    setAccessibleName("NPUSummaryTable");

    // Driven by the field table: new metrics need no change here
    m_model = new DeviceSummaryTableModel(
        buildNpuMetricFields(),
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
    verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    setItemDelegate(new BaseDetailItemDelegate(this));
    setShowGrid(false);
    setSelectionMode(QAbstractItemView::NoSelection);
    setFocusPolicy(Qt::NoFocus);
    setFrameShape(QFrame::NoFrame);

    QScroller::grabGesture(this->viewport(), QScroller::LeftMouseButtonGesture);

    if (model)
        connect(model, &NPUInfoModel::modelUpdated, this, &NPUSummaryTable::onModelUpdate);
}

void NPUSummaryTable::setDeviceIndex(int index)
{
    if (m_model)
        m_model->setDeviceIndex(index);
}

int NPUSummaryTable::deviceIndex() const
{
    return m_model ? m_model->deviceIndex() : 0;
}

void NPUSummaryTable::fontChanged(const QFont &font)
{
    m_font = font;
    m_font.setPointSizeF(m_font.pointSizeF() - 1);
    QFontMetrics fm(m_font);
    setRowHeight(0, fm.height() * 2);
    update();
}

void NPUSummaryTable::onModelUpdate()
{
    if (m_model)
        m_model->refresh();
    update();
}

void NPUSummaryTable::paintEvent(QPaintEvent *event)
{
    DTableView::paintEvent(event);
}
