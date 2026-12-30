// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DEVICE_METRIC_FIELDS_H
#define DEVICE_METRIC_FIELDS_H

#include "system/provider/device_stat.h"

#include <QList>
#include <QString>

#include <functional>

/**
 * @brief 设备指标字段描述。
 *
 * 表格模型只负责两列布局与取值，不关心有哪些指标：
 * 新增指标只需要在对应设备类型的字段表里加一行，
 * 表格模型 / 详情页代码都不需要改动。
 */
struct DeviceMetricField {
    QString key;    // 字段标识，便于日志与单测引用
    QString label;  // 显示名（调用方负责翻译）
    // Display text; returns "--" when the metric is missing
    std::function<QString(const core::system::DeviceStat &)> format;
};

// GPU summary table fields (order is the table order, two columns per row)
QList<DeviceMetricField> buildGpuMetricFields();

// NPU summary table fields
QList<DeviceMetricField> buildNpuMetricFields();

#endif // DEVICE_METRIC_FIELDS_H
