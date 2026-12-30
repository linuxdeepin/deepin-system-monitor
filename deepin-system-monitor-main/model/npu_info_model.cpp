// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "npu_info_model.h"
#include "system/system_monitor.h"
#include "system/device_db.h"
#include "system/npu_info.h"
#include "ddlog.h"

using namespace core::system;
using namespace DDLog;

NPUInfoModel::NPUInfoModel(QObject *parent)
    : QObject(parent)
{
    connect(SystemMonitor::instance(), &SystemMonitor::statInfoUpdated, this, &NPUInfoModel::updateModel);
}

Q_GLOBAL_STATIC(NPUInfoModel, theInstanceN )

NPUInfoModel *NPUInfoModel::instance()
{
    return theInstanceN ();
}

NPUInfoModel::~NPUInfoModel()
{
}

QList<DeviceStat> NPUInfoModel::devices() const
{
    return m_devices;
}

int NPUInfoModel::deviceCount() const
{
    return m_devices.size();
}

DeviceStat NPUInfoModel::deviceAt(int index) const
{
    if (index < 0 || index >= m_devices.size())
        return DeviceStat();
    return m_devices.at(index);
}

void NPUInfoModel::updateModel()
{
    auto *db = DeviceDB::instance();
    if (!db || !db->npuInfo())
        return;
    m_devices = db->npuInfo()->devices();
    emit modelUpdated();
}
