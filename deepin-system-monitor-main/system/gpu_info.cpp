// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu_info.h"
#include "provider/data_provider_registry.h"
#include "provider/device_stat_merger.h"
#include "ddlog.h"

using namespace DDLog;

namespace core {
namespace system {

GPUInfo::GPUInfo()
{
}

GPUInfo::~GPUInfo()
{
}

QList<DeviceStat> GPUInfo::devices() const
{
    return m_devices;
}

void GPUInfo::update()
{
    QStringList deviceIds = DataProviderRegistry::instance()->discoverAllDevices(GPU);
    QList<DeviceStat> newDevices;

    for (const QString &deviceId : deviceIds) {
        QList<IDeviceDataProvider *> providers = DataProviderRegistry::instance()->findProviders(GPU, deviceId);
        if (providers.isEmpty())
            continue;

        DeviceStat merged;
        merged.valid = false;
        bool anyValid = false;
        for (IDeviceDataProvider *provider : providers) {
            DeviceStat stat = provider->collect(deviceId);
            if (stat.valid)
                anyValid = true;
            merged = mergeDeviceStat(merged, stat);
        }
        merged.valid = anyValid;
        newDevices.append(merged);
    }

    m_devices = newDevices;
}

} // namespace system
} // namespace core
