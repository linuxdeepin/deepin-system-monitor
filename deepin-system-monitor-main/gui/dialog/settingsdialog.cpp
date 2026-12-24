// Copyright (C) 2011-2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <DSettings>
#include <QObject>

/*!
 * \brief 设置对话框翻译条目标记函数
 *
 * 设置对话框内的文案来自 settings.json（分组名/选项名），运行时才取到原文，
 * lupdate 无法静态提取，因此在这里逐条列出以生成 QObject 上下文翻译条目。
 *
 * 注意：上下文必须与设置对话框其他文案一致（QObject），
 * main_window.cpp 调用 DSettingsDialog::updateSettings() 时使用默认上下文。
 * 曾误用 "Settings.Dialog" 上下文，导致全部既有翻译（78 种语言）失效。
 * 本函数仅用于标记，无需在运行时调用。
 */
void GenerateSettingTranslate()
{
    // 顶层分组
    QObject::tr("Settings");
    QObject::tr("System Protection");
    QObject::tr("Notifications");
    QObject::tr("List Display");
    QObject::tr("Services Columns");
    QObject::tr("Users Columns");
    // 列表显示卡片内的小节标题（承载复选框网格的 QLabel 分组）
    QObject::tr("Process columns");
    QObject::tr("Service columns");
    QObject::tr("User columns");
    // 系统防护选项
    QObject::tr("Show warnings when the usage exceeds the thresholds");
    QObject::tr("CPU warning threshold (%)");
    QObject::tr("Memory warning threshold (%)");
    QObject::tr("Warning interval (min)");
    QObject::tr("GPU warning threshold (%)");
    QObject::tr("NPU warning threshold (%)");
    QObject::tr("Temperature warning threshold (°C)");
    // 监控设置选项
    QObject::tr("Monitor Settings");
    QObject::tr("Monitor Duration");
    QObject::tr("Sample Interval");
    QObject::tr("1 minute");
    QObject::tr("5 minutes");
    QObject::tr("15 minutes");
    QObject::tr("30 minutes");
    QObject::tr("60 minutes");
    QObject::tr("1 second");
    QObject::tr("2 seconds");
    QObject::tr("5 seconds");
    QObject::tr("Remember last monitoring layout, indicator selection and preference settings");
    // 程序进程列选项
    QObject::tr("CPU");
    QObject::tr("User");
    QObject::tr("Memory");
    QObject::tr("Share Memory");
    QObject::tr("Virtual Memory");
    QObject::tr("Upload");
    QObject::tr("Download");
    QObject::tr("Disk Read");
    QObject::tr("Disk Write");
    QObject::tr("PID");
    QObject::tr("Nice");
    QObject::tr("Priority");
    // 系统服务列选项
    QObject::tr("Load State");
    QObject::tr("Active State");
    QObject::tr("Sub State");
    QObject::tr("State");
    QObject::tr("Description");
    QObject::tr("Startup Mode");
}
