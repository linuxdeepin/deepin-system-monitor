// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DEVICE_STAT_H
#define DEVICE_STAT_H

#include <QFlags>
#include <QVariantMap>
#include <QString>
#include <limits>
#include <cmath>

namespace core {
namespace system {

enum MetricCap {
    CapNone          = 0,
    CapUtilization   = 1 << 0,
    CapMemUsage      = 1 << 1,
    CapMemTotal      = 1 << 2,
    CapMemUsed       = 1 << 3,
    CapMemAvailable  = 1 << 4,
    CapCoreFreq      = 1 << 5,
    CapMemFreq       = 1 << 6,
    CapTemperature   = 1 << 7,
    CapPower         = 1 << 8,
    CapPcieLink      = 1 << 9,
    CapFanSpeed      = 1 << 10,
    CapHotspotTemp   = 1 << 11,
    CapMemTemp       = 1 << 12,
};
Q_DECLARE_FLAGS(MetricCaps, MetricCap)

enum DeviceType {
    GPU = 0,
    NPU = 1
};

struct DeviceStat {
    QString deviceId;
    QString vendorName;
    QString productName;
    MetricCaps caps {};

    int utilization = NaN_INT;
    int memUsage = NaN_INT;
    qint64 memTotal = NaN_INT64;
    qint64 memUsed = NaN_INT64;
    qint64 memAvailable = NaN_INT64;
    int coreFrequency = NaN_INT;
    int memFrequency = NaN_INT;
    double temperature = NaN_DOUBLE;
    qint64 power = NaN_INT64;
    QString linkSpeed;
    QString linkWidth;
    QVariantMap extras;
    bool valid = false;

    static constexpr int NaN_INT = std::numeric_limits<int>::min();
    static constexpr qint64 NaN_INT64 = std::numeric_limits<qint64>::min();
    static constexpr double NaN_DOUBLE = std::numeric_limits<double>::quiet_NaN();

    static bool isNaN(int v) { return v == NaN_INT; }
    static bool isNaN(qint64 v) { return v == NaN_INT64; }
    static bool isNaN(double v) { return std::isnan(v); }
};

} // namespace system
} // namespace core

Q_DECLARE_OPERATORS_FOR_FLAGS(core::system::MetricCaps)

#endif // DEVICE_STAT_H
