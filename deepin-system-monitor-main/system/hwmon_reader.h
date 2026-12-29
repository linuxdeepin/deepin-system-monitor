// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HWMON_READER_H
#define HWMON_READER_H

#include <QList>
#include <QString>
#include <QStringList>

namespace core {
namespace system {

class HwmonReader
{
public:
    HwmonReader();
    ~HwmonReader() = default;

    double readDeviceTemperature(const QString &pciBdf) const;
    double readCpuTemperature() const;
    double readMemTemperature() const;
    double readDiskTemperature(const QString &deviceName) const;
    double readNetifTemperature(const QString &ifaceName) const;

    static QString sysfsRoot();

    // 单个传感器的读数：label 来自 tempN_label（可能为空）
    struct TempReading {
        QString label;
        double value = 0.0;
    };

private:
    // 读取 hwmon 目录下全部有效温度读数，无效通道（未接/越界/故障）已过滤
    QList<TempReading> readTemps(const QString &hwmonPath) const;
    double readHwmonTemp(const QString &hwmonPath) const;
    QStringList hwmonPaths() const;
    QString readSysfsFile(const QString &path) const;
    QString resolvePciBdf(const QString &hwmonDeviceLink) const;
};

} // namespace system
} // namespace core

#endif // HWMON_READER_H
