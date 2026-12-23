// Copyright (C) 2011-2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <DSettings>
#include <QObject>

/*!
 * \brief Marker function for the settings dialog translation entries
 *
 * The texts inside the settings dialog come from settings.json (group/option names) and
 * are only resolved at runtime, so lupdate cannot extract them statically; list them
 * here one by one to generate the QObject-context translation entries.
 *
 * Note: the context must match the rest of the settings dialog texts (QObject), and
 * main_window.cpp relies on the default context when calling
 * DSettingsDialog::updateSettings().
 * A "Settings.Dialog" context was once used by mistake, which broke all existing
 * translations (78 languages).
 * This function is only a marker and never needs to be called at runtime.
 */
void GenerateSettingTranslate()
{
    // top-level groups
    QObject::tr("Settings");
    QObject::tr("System Protection");
    QObject::tr("Notifications");
    QObject::tr("List Display");
    QObject::tr("Services Columns");
    QObject::tr("Users Columns");
    // section titles inside the List Display card (the QLabel groups hosting the checkbox grid)
    QObject::tr("Process columns");
    QObject::tr("Service columns");
    QObject::tr("User columns");
    // system protection options
    QObject::tr("Show warnings when the usage exceeds the thresholds");
    QObject::tr("CPU warning threshold (%)");
    QObject::tr("Memory warning threshold (%)");
    QObject::tr("Warning interval (min)");
    // process column options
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
    // system service column options
    QObject::tr("Load State");
    QObject::tr("Active State");
    QObject::tr("Sub State");
    QObject::tr("State");
    QObject::tr("Description");
    QObject::tr("Startup Mode");
}
