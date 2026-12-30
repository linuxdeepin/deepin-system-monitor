// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NPU_INFO_H
#define NPU_INFO_H

#include "provider/device_stat.h"

#include <QList>

namespace core {
namespace system {

class NPUInfo
{
public:
    NPUInfo();
    ~NPUInfo();

    QList<DeviceStat> devices() const;
    void update();

private:
    QList<DeviceStat> m_devices;
};

} // namespace system
} // namespace core

#endif // NPU_INFO_H
