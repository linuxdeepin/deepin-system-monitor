// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GPU_INFO_H
#define GPU_INFO_H

#include "provider/device_stat.h"

#include <QList>

namespace core {
namespace system {

class GPUInfo
{
public:
    GPUInfo();
    ~GPUInfo();

    QList<DeviceStat> devices() const;
    void update();

private:
    QList<DeviceStat> m_devices;
};

} // namespace system
} // namespace core

#endif // GPU_INFO_H
