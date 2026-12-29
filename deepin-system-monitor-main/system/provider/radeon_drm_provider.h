// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RADEON_DRM_PROVIDER_H
#define RADEON_DRM_PROVIDER_H

#include "i_device_data_provider.h"

namespace core {
namespace system {

/**
 * @brief 旧版 radeon 驱动的显存容量采集。
 *
 * radeon 驱动不提供 mem_info_vram_*，只能通过
 * DRM_IOCTL_RADEON_GEM_INFO（render node）查询显存总量。
 * 单独成 provider，避免驱动专有逻辑渗进通用的 sysfs provider。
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
