// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GPU_INFO_MODEL_H
#define GPU_INFO_MODEL_H

#include <QObject>
#include <QList>

#include "system/provider/device_stat.h"

namespace core {
namespace system {
class GPUInfo;
class SystemMonitor;
}
}

class GPUInfoModel : public QObject
{
    Q_OBJECT

public:
    explicit GPUInfoModel(QObject *parent = nullptr);
    ~GPUInfoModel();

    // Shared instance for lightweight existence checks (menus, visibility)
    static GPUInfoModel *instance();

    QList<core::system::DeviceStat> devices() const;
    int deviceCount() const;
    core::system::DeviceStat deviceAt(int index) const;

public slots:
    void updateModel();

signals:
    void modelUpdated();

private:
    QList<core::system::DeviceStat> m_devices;
};

#endif // GPU_INFO_MODEL_H
