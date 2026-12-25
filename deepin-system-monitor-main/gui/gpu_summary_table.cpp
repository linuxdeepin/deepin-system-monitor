// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu_summary_table.h"
#include "ddlog.h"
#include "common/common.h"

#include <QApplication>
#include <QPainter>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif

using namespace common::format;
using namespace DDLog;
using namespace core::system;

GPUSummaryTable::GPUSummaryTable(GPUInfoModel *model, QWidget *parent)
    : DTableView(parent)
{
    setObjectName("GPUSummaryTable");
    setAccessibleName("GPUSummaryTable");
    m_model = new GPUSummaryTableModel(model, this);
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
}

void GPUSummaryTable::fontChanged(const QFont &font)
{
    m_font = font;
    m_font.setPointSizeF(m_font.pointSizeF() - 1);
    QFontMetrics fm(m_font);
    setRowHeight(0, fm.height() * 2);
    update();
}

void GPUSummaryTable::onModelUpdate()
{
    m_model->layoutChanged();
    update();
}

void GPUSummaryTable::paintEvent(QPaintEvent *event)
{
    DTableView::paintEvent(event);
}

GPUSummaryTableModel::GPUSummaryTableModel(GPUInfoModel *model, QObject *parent)
    : QAbstractTableModel(parent), m_model(model)
{
    connect(m_model, &GPUInfoModel::modelUpdated, this, &GPUSummaryTableModel::onModelUpdated);
}

void GPUSummaryTableModel::onModelUpdated()
{
    layoutChanged();
}

QVariant GPUSummaryTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    int row = index.row();
    int column = index.column();

    DeviceStat stat;
    if (m_model->deviceCount() > 0)
        stat = m_model->deviceAt(0);

    int fieldIndex = row * 2 + column;

    if (role == Qt::DisplayRole) {
        switch (fieldIndex) {
        case 0:
            return QApplication::translate("GpuSummaryTableModel", "GPU utilization");
        case 1:
            return QApplication::translate("GpuSummaryTableModel", "Memory usage");
        case 2:
            return QApplication::translate("GpuSummaryTableModel", "Used memory");
        case 3:
            return QApplication::translate("GpuSummaryTableModel", "Available memory");
        case 4:
            return QApplication::translate("GpuSummaryTableModel", "Total memory");
        case 5:
            return QApplication::translate("GpuSummaryTableModel", "Core frequency");
        case 6:
            return QApplication::translate("GpuSummaryTableModel", "Memory frequency");
        case 7:
            return QApplication::translate("GpuSummaryTableModel", "Temperature");
        case 8:
            return QApplication::translate("GpuSummaryTableModel", "Power");
        case 9:
            return QApplication::translate("GpuSummaryTableModel", "PCIe link");
        default:
            break;
        }
    } else if (role == Qt::UserRole) {
        if (!stat.valid)
            return QApplication::translate("ChartViewWidget", "Not ready");

        switch (fieldIndex) {
        case 0:
            return stat.caps.testFlag(CapUtilization) && !DeviceStat::isNaN(stat.utilization)
                ? QString::number(stat.utilization) + "%" : QApplication::translate("ChartViewWidget", "Not available");
        case 1:
            return stat.caps.testFlag(CapMemUsage) && !DeviceStat::isNaN(stat.memUsage)
                ? QString::number(stat.memUsage) + "%" : QApplication::translate("ChartViewWidget", "Not available");
        case 2:
            return stat.caps.testFlag(CapMemUsed) && !DeviceStat::isNaN(stat.memUsed)
                ? formatUnit_memory_disk(stat.memUsed, B, 1) : QApplication::translate("ChartViewWidget", "Not available");
        case 3:
            return stat.caps.testFlag(CapMemAvailable) && !DeviceStat::isNaN(stat.memAvailable)
                ? formatUnit_memory_disk(stat.memAvailable, B, 1) : QApplication::translate("ChartViewWidget", "Not available");
        case 4:
            return stat.caps.testFlag(CapMemTotal) && !DeviceStat::isNaN(stat.memTotal)
                ? formatUnit_memory_disk(stat.memTotal, B, 1) : QApplication::translate("ChartViewWidget", "Not available");
        case 5:
            return stat.caps.testFlag(CapCoreFreq) && !DeviceStat::isNaN(stat.coreFrequency)
                ? QString::number(stat.coreFrequency) + " MHz" : QApplication::translate("ChartViewWidget", "Not available");
        case 6:
            return stat.caps.testFlag(CapMemFreq) && !DeviceStat::isNaN(stat.memFrequency)
                ? QString::number(stat.memFrequency) + " MHz" : QApplication::translate("ChartViewWidget", "Not available");
        case 7:
            return stat.caps.testFlag(CapTemperature) && !DeviceStat::isNaN(stat.temperature)
                ? QString::number(stat.temperature, 'f', 1) + " °C" : QApplication::translate("ChartViewWidget", "Not available");
        case 8:
            return stat.caps.testFlag(CapPower) && !DeviceStat::isNaN(stat.power)
                ? QString::number(stat.power / 1000000.0, 'f', 2) + " W" : QApplication::translate("ChartViewWidget", "Not available");
        case 9:
            return stat.caps.testFlag(CapPcieLink)
                ? stat.linkSpeed + " × " + stat.linkWidth : QApplication::translate("ChartViewWidget", "Not available");
        default:
            break;
        }
    } else if (
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        role == Qt::TextColorRole
#else
        role == Qt::ForegroundRole
#endif
    ) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        const auto &palette = DApplicationHelper::instance()->applicationPalette();
#else
        const auto &palette = DGuiApplicationHelper::instance()->applicationPalette();
#endif
        return palette.color(DPalette::Text);
    }
    return QVariant();
}
