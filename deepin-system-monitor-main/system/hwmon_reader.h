// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HWMON_READER_H
#define HWMON_READER_H

#include <QMap>
#include <QString>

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

private:
    double readHwmonTemp(const QString &hwmonPath) const;
    QString readSysfsFile(const QString &path) const;
    QString resolvePciBdf(const QString &hwmonDeviceLink) const;
};

} // namespace system
} // namespace core

#endif // HWMON_READER_H
