// Copyright (C) 2011-2026 ~ 2021 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <DSettings>
#include <QCoreApplication>

void GenerateSettingTranslate()
{
    // 顶层分组
    QCoreApplication::translate("Settings.Dialog", "Settings");
    QCoreApplication::translate("Settings.Dialog", "System Protection");
    QCoreApplication::translate("Settings.Dialog", "Notifications");
    QCoreApplication::translate("Settings.Dialog", "List Display");
    // 列表显示子分组标题
    QCoreApplication::translate("Settings.Dialog", "Processes Columns");
    QCoreApplication::translate("Settings.Dialog", "Services Columns");
    QCoreApplication::translate("Settings.Dialog", "Users Columns");
    // 系统防护选项
    QCoreApplication::translate("Settings.Dialog", "Show warnings when the usage exceeds the thresholds");
    QCoreApplication::translate("Settings.Dialog", "CPU warning threshold (%)");
    QCoreApplication::translate("Settings.Dialog", "Memory warning threshold (%)");
    QCoreApplication::translate("Settings.Dialog", "Warning interval (min)");
    // 程序进程列选项
    QCoreApplication::translate("Settings.Dialog", "CPU");
    QCoreApplication::translate("Settings.Dialog", "User");
    QCoreApplication::translate("Settings.Dialog", "Memory");
    QCoreApplication::translate("Settings.Dialog", "Share Memory");
    QCoreApplication::translate("Settings.Dialog", "Virtual Memory");
    QCoreApplication::translate("Settings.Dialog", "Upload");
    QCoreApplication::translate("Settings.Dialog", "Download");
    QCoreApplication::translate("Settings.Dialog", "Disk Read");
    QCoreApplication::translate("Settings.Dialog", "Disk Write");
    QCoreApplication::translate("Settings.Dialog", "PID");
    QCoreApplication::translate("Settings.Dialog", "Nice");
    QCoreApplication::translate("Settings.Dialog", "Priority");
    // 系统服务列选项
    QCoreApplication::translate("Settings.Dialog", "Load State");
    QCoreApplication::translate("Settings.Dialog", "Active State");
    QCoreApplication::translate("Settings.Dialog", "Sub State");
    QCoreApplication::translate("Settings.Dialog", "State");
    QCoreApplication::translate("Settings.Dialog", "Description");
    QCoreApplication::translate("Settings.Dialog", "Startup Mode");
}
