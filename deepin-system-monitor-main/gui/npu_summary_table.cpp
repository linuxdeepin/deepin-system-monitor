// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "npu_summary_table.h"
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

NPUSummaryTable::NPUSummaryTable(NPUInfoModel *model, QWidget *parent)
    : DTableView(parent)
{
    setObjectName("NPUSummaryTable");
    setAccessibleName("NPUSummaryTable");
    m_model = new NPUSummaryTableModel(model, this);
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
    m_model->layoutChanged();
    update();
}

void NPUSummaryTable::paintEvent(QPaintEvent *event)
{
    DTableView::paintEvent(event);
}

NPUSummaryTableModel::NPUSummaryTableModel(NPUInfoModel *model, QObject *parent)
    : QAbstractTableModel(parent), m_model(model)
{
    connect(m_model, &NPUInfoModel::modelUpdated, this, &NPUSummaryTableModel::onModelUpdated);
}

void NPUSummaryTableModel::onModelUpdated()
{
    layoutChanged();
}

QVariant NPUSummaryTableModel::data(const QModelIndex &index, int role) const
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
            return QApplication::translate("NpuSummaryTableModel", "Compute utilization");
        case 1:
            return QApplication::translate("NpuSummaryTableModel", "Temperature");
        case 2:
            return QApplication::translate("NpuSummaryTableModel", "Memory usage");
        case 3:
            return QApplication::translate("NpuSummaryTableModel", "Used memory");
        case 4:
            return QApplication::translate("NpuSummaryTableModel", "Available memory");
        case 5:
            return QApplication::translate("NpuSummaryTableModel", "Total memory");
        case 6:
            return QApplication::translate("NpuSummaryTableModel", "Realtime frequency");
        case 7:
            return QApplication::translate("NpuSummaryTableModel", "Memory bandwidth");
        case 8:
            return QApplication::translate("NpuSummaryTableModel", "Memory type");
        case 9:
            return QApplication::translate("NpuSummaryTableModel", "Power");
        case 10:
            return QApplication::translate("NpuSummaryTableModel", "PCIe link");
        default:
            break;
        }
    } else if (role == Qt::UserRole) {
        if (!stat.valid)
            return QStringLiteral("--");

        switch (fieldIndex) {
        case 0:
            return !DeviceStat::isNaN(stat.utilization)
                ? QString::number(stat.utilization) + "%" : QStringLiteral("--");
        case 1:
            return !DeviceStat::isNaN(stat.temperature)
                ? QString::number(stat.temperature, 'f', 1) + " °C" : QStringLiteral("--");
        case 2:
            return !DeviceStat::isNaN(stat.memUsage)
                ? QString::number(stat.memUsage) + "%" : QStringLiteral("--");
        case 3:
            return !DeviceStat::isNaN(stat.memUsed)
                ? formatUnit_memory_disk(stat.memUsed, B, 1) : QStringLiteral("--");
        case 4:
            return !DeviceStat::isNaN(stat.memAvailable)
                ? formatUnit_memory_disk(stat.memAvailable, B, 1) : QStringLiteral("--");
        case 5:
            return !DeviceStat::isNaN(stat.memTotal)
                ? formatUnit_memory_disk(stat.memTotal, B, 1) : QStringLiteral("--");
        case 6:
            return !DeviceStat::isNaN(stat.coreFrequency)
                ? QString::number(stat.coreFrequency) + " MHz" : QStringLiteral("--");
        case 7: {
            qint64 memBw = stat.extras.value("memory_bandwidth").toLongLong();
            return memBw != 0
                ? formatUnit_memory_disk(memBw, B, 1) + "/s" : QStringLiteral("--");
        }
        case 8: {
            QString memType = stat.extras.value("memory_type").toString();
            return !memType.isEmpty() ? memType : QStringLiteral("--");
        }
        case 9:
            return !DeviceStat::isNaN(stat.power)
                ? QString::number(stat.power / 1000000.0, 'f', 2) + " W" : QStringLiteral("--");
        case 10:
            return !stat.linkSpeed.isEmpty()
                ? stat.linkSpeed + " × " + stat.linkWidth : QStringLiteral("--");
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
