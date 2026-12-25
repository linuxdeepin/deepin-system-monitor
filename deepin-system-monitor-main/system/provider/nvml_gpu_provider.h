// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NVML_GPU_PROVIDER_H
#define NVML_GPU_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

class SysfsGpuProvider;

class NvmlGpuProvider : public IDeviceDataProvider
{
public:
    NvmlGpuProvider();
    ~NvmlGpuProvider() override;

    QString name() const override { return QStringLiteral("nvml-gpu"); }
    DeviceType deviceType() const override { return GPU; }
    QStringList discoverDevices() override;
    bool match(const QString &deviceId) override;
    MetricCaps capabilities(const QString &deviceId) override;
    DeviceStat collect(const QString &deviceId) override;
    bool isAvailable() override;

private:
    void *m_nvmlLib = nullptr;
    bool m_initialized = false;
    QStringList m_devices;
    bool m_available = false;
    SysfsGpuProvider *m_sysfsProvider = nullptr;

    bool tryLoadNvml();
    void unloadNvml();
};

} // namespace system
} // namespace core

#endif // NVML_GPU_PROVIDER_H
