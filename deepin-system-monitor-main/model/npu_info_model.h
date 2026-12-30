// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NPU_INFO_MODEL_H
#define NPU_INFO_MODEL_H

#include <QObject>
#include <QList>

#include "system/provider/device_stat.h"

namespace core {
namespace system {
class NPUInfo;
class SystemMonitor;
}
}

class NPUInfoModel : public QObject
{
    Q_OBJECT

public:
    explicit NPUInfoModel(QObject *parent = nullptr);
    ~NPUInfoModel();

    // Shared instance for lightweight existence checks (menus, visibility)
    static NPUInfoModel *instance();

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

#endif // NPU_INFO_MODEL_H
