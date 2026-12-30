// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "device_summary_table_model.h"
#include "ddlog.h"

#include <QApplication>
#include <QPalette>
#include <DWidget>
#include <DPalette>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
DGUI_USE_NAMESPACE
#endif

DWIDGET_USE_NAMESPACE

using namespace DDLog;

DeviceSummaryTableModel::DeviceSummaryTableModel(QList<DeviceMetricField> fields,
                                                 StatProvider provider, QObject *parent)
    : QAbstractTableModel(parent), m_fields(std::move(fields)), m_provider(std::move(provider))
{
    qCDebug(app) << "DeviceSummaryTableModel constructor, fields:" << m_fields.size();
}

int DeviceSummaryTableModel::rowCount(const QModelIndex &) const
{
    // Two fields per row
    return (m_fields.size() + 1) / 2;
}

int DeviceSummaryTableModel::columnCount(const QModelIndex &) const
{
    return 2;
}

void DeviceSummaryTableModel::setDeviceIndex(int index)
{
    const int newIndex = index < 0 ? 0 : index;
    if (newIndex == m_deviceIndex)
        return;
    m_deviceIndex = newIndex;
    refresh();
}

void DeviceSummaryTableModel::refresh()
{
    if (m_fields.isEmpty())
        return;
    QAbstractTableModel::dataChanged(index(0, 0),
                                     index(rowCount(QModelIndex()) - 1, columnCount(QModelIndex()) - 1));
}

QVariant DeviceSummaryTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    const int fieldIndex = index.row() * 2 + index.column();
    // With an odd field count the trailing cell stays empty
    if (fieldIndex < 0 || fieldIndex >= m_fields.size())
        return QVariant();

    const DeviceMetricField &field = m_fields.at(fieldIndex);

    if (role == Qt::DisplayRole)
        return field.label;

    if (role == Qt::UserRole) {
        const core::system::DeviceStat stat = m_provider(m_deviceIndex);
        // No driver / data not ready: show the placeholder
        if (!stat.valid)
            return QStringLiteral("--");
        return field.format(stat);
    }

    if (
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

Qt::ItemFlags DeviceSummaryTableModel::flags(const QModelIndex &) const
{
    return Qt::NoItemFlags;
}
