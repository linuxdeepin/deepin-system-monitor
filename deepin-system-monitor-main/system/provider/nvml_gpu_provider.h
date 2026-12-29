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
    using GetCountFn = int (*)(unsigned int *);
    using GetHandleFn = int (*)(unsigned int, void *);
    using GetPciInfoFn = int (*)(void *, void *);
    using GetNameFn = int (*)(void *, char *, int);
    using GetUtilFn = int (*)(void *, void *);
    using GetMemFn = int (*)(void *, void *);
    using GetTempFn = int (*)(void *, int, unsigned int *);
    using GetPowerFn = int (*)(void *, unsigned int *);
    using GetClockFn = int (*)(void *, int, unsigned int *);
    using GetUintFn = int (*)(void *, unsigned int *);

    void *m_nvmlLib = nullptr;
    bool m_initialized = false;
    QStringList m_devices;
    bool m_available = false;
    SysfsGpuProvider *m_sysfsProvider = nullptr;

    // Resolved once at load time
    GetCountFn getCount = nullptr;
    GetHandleFn getHandle = nullptr;
    GetPciInfoFn getPciInfo = nullptr;
    GetNameFn getName = nullptr;
    GetUtilFn getUtil = nullptr;
    GetMemFn getMem = nullptr;
    GetTempFn getTemp = nullptr;
    GetPowerFn getPower = nullptr;
    GetClockFn getClockInfo = nullptr;
    GetUintFn getLinkGen = nullptr;
    GetUintFn getLinkWidth = nullptr;

    bool tryLoadNvml();
    void unloadNvml();
};

} // namespace system
} // namespace core

#endif // NVML_GPU_PROVIDER_H
