// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "device_metric_fields.h"
#include "common/common.h"

#include <limits>

#include <QCoreApplication>

using namespace core::system;
using namespace common::format;

namespace {

const QString &dash()
{
    static const QString kDash = QStringLiteral("--");
    return kDash;
}

QString formatPercent(int value)
{
    return QString::number(value) + "%";
}

QString formatTemp(double value)
{
    return QString::number(value, 'f', 1) + " °C";
}

QString formatMem(qint64 value)
{
    return formatUnit_memory_disk(value, B, 1);
}

QString formatMhz(int value)
{
    return QString::number(value) + " MHz";
}

QString formatPower(qint64 microwatt)
{
    return QString::number(microwatt / 1000000.0, 'f', 2) + " W";
}

QString formatLink(const DeviceStat &stat)
{
    return stat.linkSpeed + " × " + stat.linkWidth;
}

QString formatMemBandwidth(const DeviceStat &stat)
{
    const qint64 bw = stat.extras.value("memory_bandwidth").toLongLong();
    return bw != 0 ? formatUnit_memory_disk(bw, B, 1) + "/s" : dash();
}

QString formatMemType(const DeviceStat &stat)
{
    const QString type = stat.extras.value("memory_type").toString();
    return !type.isEmpty() ? type : dash();
}

// GPU values require both the capability flag and a real value, in case a driver declares a cap without data
QString gpuValue(const DeviceStat &stat, MetricCap cap, bool valid, const QString &text)
{
    return (stat.caps.testFlag(cap) && valid) ? text : dash();
}

} // namespace

QList<DeviceMetricField> buildGpuMetricFields()
{
    return {
        { QStringLiteral("utilization"),
          QCoreApplication::translate("GpuSummaryTableModel", "GPU utilization"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapUtilization, !DeviceStat::isNaN(s.utilization),
                              formatPercent(s.utilization));
          } },
        { QStringLiteral("temperature"),
          QCoreApplication::translate("GpuSummaryTableModel", "Temperature"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapTemperature, !DeviceStat::isNaN(s.temperature),
                              formatTemp(s.temperature));
          } },
        { QStringLiteral("mem_usage"),
          QCoreApplication::translate("GpuSummaryTableModel", "Memory usage"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapMemUsage, !DeviceStat::isNaN(s.memUsage),
                              formatPercent(s.memUsage));
          } },
        { QStringLiteral("mem_used"),
          QCoreApplication::translate("GpuSummaryTableModel", "Used memory"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapMemUsed, !DeviceStat::isNaN(s.memUsed), formatMem(s.memUsed));
          } },
        { QStringLiteral("mem_available"),
          QCoreApplication::translate("GpuSummaryTableModel", "Available memory"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapMemAvailable, !DeviceStat::isNaN(s.memAvailable),
                              formatMem(s.memAvailable));
          } },
        { QStringLiteral("mem_total"),
          QCoreApplication::translate("GpuSummaryTableModel", "Total memory"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapMemTotal, !DeviceStat::isNaN(s.memTotal), formatMem(s.memTotal));
          } },
        { QStringLiteral("core_freq"),
          QCoreApplication::translate("GpuSummaryTableModel", "Core frequency"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapCoreFreq, !DeviceStat::isNaN(s.coreFrequency),
                              formatMhz(s.coreFrequency));
          } },
        { QStringLiteral("mem_freq"),
          QCoreApplication::translate("GpuSummaryTableModel", "Memory frequency"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapMemFreq, !DeviceStat::isNaN(s.memFrequency),
                              formatMhz(s.memFrequency));
          } },
        { QStringLiteral("power"),
          QCoreApplication::translate("GpuSummaryTableModel", "Power"),
          [](const DeviceStat &s) {
              return gpuValue(s, CapPower, !DeviceStat::isNaN(s.power), formatPower(s.power));
          } },
        { QStringLiteral("fan_speed"),
          QCoreApplication::translate("GpuSummaryTableModel", "Fan speed"),
          [](const DeviceStat &s) {
              const int fan = s.extras.value(QStringLiteral("fan_speed"), -1).toInt();
              return (s.caps.testFlag(CapFanSpeed) && fan >= 0)
                      ? QString::number(fan) + "%" : dash();
          } },
        { QStringLiteral("hotspot_temp"),
          QCoreApplication::translate("GpuSummaryTableModel", "GPU hotspot temperature"),
          [](const DeviceStat &s) {
              const double temp = s.extras.value(QStringLiteral("hotspot_temp"),
                                                 std::numeric_limits<double>::quiet_NaN()).toDouble();
              return (s.caps.testFlag(CapHotspotTemp) && !DeviceStat::isNaN(temp))
                      ? formatTemp(temp) : dash();
          } },
        { QStringLiteral("mem_temp"),
          QCoreApplication::translate("GpuSummaryTableModel", "Memory temperature"),
          [](const DeviceStat &s) {
              const double temp = s.extras.value(QStringLiteral("mem_temp"),
                                                 std::numeric_limits<double>::quiet_NaN()).toDouble();
              return (s.caps.testFlag(CapMemTemp) && !DeviceStat::isNaN(temp))
                      ? formatTemp(temp) : dash();
          } },
        { QStringLiteral("pcie_link"),
          QCoreApplication::translate("GpuSummaryTableModel", "PCIe link"),
          [](const DeviceStat &s) {
              return s.caps.testFlag(CapPcieLink) ? formatLink(s) : dash();
          } },
    };
}

QList<DeviceMetricField> buildNpuMetricFields()
{
    return {
        { QStringLiteral("utilization"),
          QCoreApplication::translate("NpuSummaryTableModel", "Compute utilization"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.utilization) ? formatPercent(s.utilization) : dash();
          } },
        { QStringLiteral("temperature"),
          QCoreApplication::translate("NpuSummaryTableModel", "Temperature"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.temperature) ? formatTemp(s.temperature) : dash();
          } },
        { QStringLiteral("mem_usage"),
          QCoreApplication::translate("NpuSummaryTableModel", "Memory usage"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.memUsage) ? formatPercent(s.memUsage) : dash();
          } },
        { QStringLiteral("mem_used"),
          QCoreApplication::translate("NpuSummaryTableModel", "Used memory"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.memUsed) ? formatMem(s.memUsed) : dash();
          } },
        { QStringLiteral("mem_available"),
          QCoreApplication::translate("NpuSummaryTableModel", "Available memory"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.memAvailable) ? formatMem(s.memAvailable) : dash();
          } },
        { QStringLiteral("mem_total"),
          QCoreApplication::translate("NpuSummaryTableModel", "Total memory"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.memTotal) ? formatMem(s.memTotal) : dash();
          } },
        { QStringLiteral("core_freq"),
          QCoreApplication::translate("NpuSummaryTableModel", "Realtime frequency"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.coreFrequency) ? formatMhz(s.coreFrequency) : dash();
          } },
        { QStringLiteral("mem_bandwidth"),
          QCoreApplication::translate("NpuSummaryTableModel", "Memory bandwidth"),
          [](const DeviceStat &s) { return formatMemBandwidth(s); } },
        { QStringLiteral("mem_type"),
          QCoreApplication::translate("NpuSummaryTableModel", "Memory type"),
          [](const DeviceStat &s) { return formatMemType(s); } },
        { QStringLiteral("power"),
          QCoreApplication::translate("NpuSummaryTableModel", "Power"),
          [](const DeviceStat &s) {
              return !DeviceStat::isNaN(s.power) ? formatPower(s.power) : dash();
          } },
        { QStringLiteral("pcie_link"),
          QCoreApplication::translate("NpuSummaryTableModel", "PCIe link"),
          [](const DeviceStat &s) {
              return !s.linkSpeed.isEmpty() ? formatLink(s) : dash();
          } },
    };
}
