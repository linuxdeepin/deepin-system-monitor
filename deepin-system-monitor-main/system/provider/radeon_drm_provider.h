// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RADEON_DRM_PROVIDER_H
#define RADEON_DRM_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

/**
 * @brief VRAM size collection for the legacy radeon driver.
 *
 * radeon does not expose mem_info_vram_*, so the size can only be queried via
 * DRM_IOCTL_RADEON_GEM_INFO on the render node. Kept as a separate provider so
 * driver-specific logic does not leak into the generic sysfs provider.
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
    qint64 readVramSize(const QString &deviceId) const;

    QStringList m_devices;
    bool m_available = false;
};

} // namespace system
} // namespace core

#endif // RADEON_DRM_PROVIDER_H
