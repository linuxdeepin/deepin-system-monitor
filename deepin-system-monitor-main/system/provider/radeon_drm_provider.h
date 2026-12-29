// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RADEON_DRM_PROVIDER_H
#define RADEON_DRM_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

/**
 * @brief Metrics for the legacy radeon driver: VRAM, utilization, temperature, clocks.
 *
 * radeon does not expose mem_info_vram_* or gpu_busy_percent, so these values are
 * queried through DRM_IOCTL_RADEON_GEM_INFO / DRM_IOCTL_RADEON_INFO on the render
 * node (utilization is derived from GRBM_STATUS busy bits, same heuristic as nvtop).
 * Kept as a separate provider so driver-specific logic does not leak into the
 * generic sysfs provider.
 */
class RadeonDrmProvider : public IDeviceDataProvider
{
public:
    RadeonDrmProvider();

    QString name() const override { return QStringLiteral("radeon-drm"); }
    DeviceType deviceType() const override { return GPU; }
    QStringList discoverDevices() override;
    bool match(const QString &deviceId) override;
    MetricCaps capabilities(const QString &deviceId) override;
    DeviceStat collect(const QString &deviceId) override;
    bool isAvailable() override;

    static QString sysfsRoot();

private:
    QString renderNodePath(const QString &deviceId) const;
    bool radeonInfo(int fd, quint32 request, quint32 *value) const;
    quint16 pciDeviceId(const QString &deviceId) const;

    QStringList m_devices;
    bool m_available = false;
};

} // namespace system
} // namespace core

#endif // RADEON_DRM_PROVIDER_H
