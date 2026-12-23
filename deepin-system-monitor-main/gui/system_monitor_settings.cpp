// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system_monitor_settings.h"

#include "dialog/systemprotectionsetting.h"
#include "settings.h"
#include "ddlog.h"

#include <DSettings>

using namespace DDLog;

namespace systemMonitorSettings {

DTK_CORE_NAMESPACE::DSettingsOption *columnOption(const QString &key)
{
    DSettings *settings = SystemProtectionSetting::instance()->getDSettingPointor();
    if (settings == nullptr) {
        qCWarning(app) << "DSettings is not ready, column option unavailable:" << key;
        return nullptr;
    }
    return settings->option(key);
}

bool columnDisplayMigrated(const QString &markerKey)
{
    Settings *s = Settings::instance();
    return s != nullptr && s->getOption(markerKey, false).toBool();
}

void setColumnDisplayMigrated(const QString &markerKey, bool migrated)
{
    Settings *s = Settings::instance();
    if (s == nullptr) {
        qCWarning(app) << "Settings instance unavailable, cannot record migration marker";
        return;
    }
    qCDebug(app) << "column display migration marker" << markerKey << "=" << migrated;
    s->setOption(markerKey, migrated);
    s->flush();
}

}  // namespace systemMonitorSettings
