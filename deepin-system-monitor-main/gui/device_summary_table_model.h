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
    // 按设备下标取当前设备状态（支持多卡切换）
    using StatProvider = std::function<core::system::DeviceStat(int deviceIndex)>;

    DeviceSummaryTableModel(QList<DeviceMetricField> fields, StatProvider provider,
                            QObject *parent = nullptr);

    int rowCount(const QModelIndex & = QModelIndex()) const override;
    int columnCount(const QModelIndex & = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &) const override;

    // 多卡：切换当前展示的设备（非法下标回退到 0）
    void setDeviceIndex(int index);
    int deviceIndex() const { return m_deviceIndex; }

public slots:
    // 底层数据变化后刷新整表
    void refresh();

private:
    QList<DeviceMetricField> m_fields;
    StatProvider m_provider;
    int m_deviceIndex = 0;
};

#endif // DEVICE_SUMMARY_TABLE_MODEL_H
