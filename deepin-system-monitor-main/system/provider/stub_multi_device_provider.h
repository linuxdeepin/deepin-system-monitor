// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STUB_MULTI_DEVICE_PROVIDER_H
#define STUB_MULTI_DEVICE_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

/**
 * @brief Environment-gated stub provider for multi-GPU / multi-NPU testing.
 *
 * Enabled only when DSM_STUB_GPUS / DSM_STUB_NPUS is set, e.g.
 *
 *     DSM_STUB_GPUS=3 DSM_STUB_NPUS=2 ./deepin-system-monitor
 *
 * Generated devices use reserved PCI BDFs (domain 0xff, bus 0xf0+) that never
 * collide with real hardware, carry distinguishable per-device metrics and
 * model names, and disappear completely when the variables are unset.
 * Compiled into the production binary but inert without the variables, so
 * GUI-level multi-device verification needs no code changes.
 */
class StubMultiDeviceProvider : public IDeviceDataProvider
{
public:
    explicit StubMultiDeviceProvider(DeviceType type);

    QString name() const override;
    DeviceType deviceType() const override;
    QStringList discoverDevices() override;
    bool match(const QString &deviceId) override;
    MetricCaps capabilities(const QString &deviceId) override;
    DeviceStat collect(const QString &deviceId) override;
    bool isAvailable() override;

    // Test helpers: deterministic device count from the environment
    static int stubDeviceCount(DeviceType type);
    // BDF of the n-th stub device, e.g. 0000:f0:00.0
    static QString stubDeviceId(DeviceType type, int index);
    // Parse of the env variable, exposed for unit tests
    static int parseEnvCount(const char *envName);

private:
    DeviceType m_type;
    QStringList m_devices;
    bool m_available = false;

    int deviceIndex(const QString &deviceId) const;
};

} // namespace system
} // namespace core

#endif // STUB_MULTI_DEVICE_PROVIDER_H
