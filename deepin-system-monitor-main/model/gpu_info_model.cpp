// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu_info_model.h"
#include "system/system_monitor.h"
#include "system/device_db.h"
#include "system/gpu_info.h"
#include "ddlog.h"

#include <QApplication>

using namespace core::system;
using namespace DDLog;

GPUInfoModel::GPUInfoModel(QObject *parent)
    : QObject(parent)
{
    connect(SystemMonitor::instance(), &SystemMonitor::statInfoUpdated, this, &GPUInfoModel::updateModel);
}

Q_GLOBAL_STATIC(GPUInfoModel, theInstanceG )

GPUInfoModel *GPUInfoModel::instance()
{
    return theInstanceG ();
}

GPUInfoModel::~GPUInfoModel()
{
}

QList<DeviceStat> GPUInfoModel::devices() const
{
    return m_devices;
}

int GPUInfoModel::deviceCount() const
{
    return m_devices.size();
}

DeviceStat GPUInfoModel::deviceAt(int index) const
{
    if (index < 0 || index >= m_devices.size())
        return DeviceStat();
    return m_devices.at(index);
}

void GPUInfoModel::updateModel()
{
    auto *db = DeviceDB::instance();
    if (!db || !db->gpuInfo())
        return;
    m_devices = db->gpuInfo()->devices();
    emit modelUpdated();
}
