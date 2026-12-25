// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "device_stat_merger.h"

namespace core {
namespace system {

DeviceStat mergeDeviceStat(const DeviceStat &base, const DeviceStat &overlay)
{
    DeviceStat result = base;

    if (DeviceStat::isNaN(result.utilization) && !DeviceStat::isNaN(overlay.utilization))
        result.utilization = overlay.utilization;
    if (DeviceStat::isNaN(result.memUsage) && !DeviceStat::isNaN(overlay.memUsage))
        result.memUsage = overlay.memUsage;
    if (DeviceStat::isNaN(result.memTotal) && !DeviceStat::isNaN(overlay.memTotal))
        result.memTotal = overlay.memTotal;
    if (DeviceStat::isNaN(result.memUsed) && !DeviceStat::isNaN(overlay.memUsed))
        result.memUsed = overlay.memUsed;
    if (DeviceStat::isNaN(result.memAvailable) && !DeviceStat::isNaN(overlay.memAvailable))
        result.memAvailable = overlay.memAvailable;
    if (DeviceStat::isNaN(result.coreFrequency) && !DeviceStat::isNaN(overlay.coreFrequency))
        result.coreFrequency = overlay.coreFrequency;
    if (DeviceStat::isNaN(result.memFrequency) && !DeviceStat::isNaN(overlay.memFrequency))
        result.memFrequency = overlay.memFrequency;
    if (DeviceStat::isNaN(result.temperature) && !DeviceStat::isNaN(overlay.temperature))
        result.temperature = overlay.temperature;
    if (DeviceStat::isNaN(result.power) && !DeviceStat::isNaN(overlay.power))
        result.power = overlay.power;
    if (result.linkSpeed.isEmpty() && !overlay.linkSpeed.isEmpty())
        result.linkSpeed = overlay.linkSpeed;
    if (result.linkWidth.isEmpty() && !overlay.linkWidth.isEmpty())
        result.linkWidth = overlay.linkWidth;
    if (result.vendorName.isEmpty() && !overlay.vendorName.isEmpty())
        result.vendorName = overlay.vendorName;
    if (result.productName.isEmpty() && !overlay.productName.isEmpty())
        result.productName = overlay.productName;

    for (auto it = overlay.extras.constBegin(); it != overlay.extras.constEnd(); ++it) {
        if (!result.extras.contains(it.key()))
            result.extras[it.key()] = it.value();
    }

    if (overlay.valid)
        result.valid = true;
    result.caps |= overlay.caps;

    return result;
}

} // namespace system
} // namespace core
