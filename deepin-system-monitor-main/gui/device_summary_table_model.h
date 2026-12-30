// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DEVICE_SUMMARY_TABLE_MODEL_H
#define DEVICE_SUMMARY_TABLE_MODEL_H

#include "device_metric_fields.h"

#include <QAbstractTableModel>

#include <functional>

/**
 * @brief 设备详情摘要表的通用两列模型。
 *
 * 表格内容由字段表（DeviceMetricField）驱动，GPU/NPU 共用同一套实现；
 * 新增指标或新增设备类型只需要提供自己的字段表与取值回调。
 */
class DeviceSummaryTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    // Device state by index (supports multi-GPU switching)
    using StatProvider = std::function<core::system::DeviceStat(int deviceIndex)>;

    DeviceSummaryTableModel(QList<DeviceMetricField> fields, StatProvider provider,
                            QObject *parent = nullptr);

    int rowCount(const QModelIndex & = QModelIndex()) const override;
    int columnCount(const QModelIndex & = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &) const override;

    // Multi-GPU: switch the shown device (invalid index falls back to 0)
    void setDeviceIndex(int index);
    int deviceIndex() const { return m_deviceIndex; }

public slots:
    // Refresh the whole table after the underlying data changed
    void refresh();

private:
    QList<DeviceMetricField> m_fields;
    StatProvider m_provider;
    int m_deviceIndex = 0;
};

#endif // DEVICE_SUMMARY_TABLE_MODEL_H
