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

    // Single sensor reading: label comes from tempN_label (may be empty)
    struct TempReading {
        QString label;
        double value = 0.0;
    };

private:
    // All valid temperature readings in a hwmon dir; unusable channels (unused / out of range / faulty) are filtered
    QList<TempReading> readTemps(const QString &hwmonPath) const;
    double readHwmonTemp(const QString &hwmonPath) const;
    QStringList hwmonPaths() const;
    QString readSysfsFile(const QString &path) const;
    QString resolvePciBdf(const QString &hwmonDeviceLink) const;
};

} // namespace system
} // namespace core

#endif // HWMON_READER_H
