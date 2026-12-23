// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SYSTEM_MONITOR_SETTINGS_H
#define SYSTEM_MONITOR_SETTINGS_H

#include <DSettingsOption>

#include <QString>

/*!
 * \brief Unified access facade for the "List Display" column options.
 *
 * ProcessTableView / SystemServiceTableView read and write the column display config
 * through this facade instead of depending on the settings dialog module directly
 * (gui/dialog/systemprotectionsetting.h); when the persistence backend is later replaced
 * (e.g. with the header snapshot as single source of truth), only this facade needs to change.
 */
namespace systemMonitorSettings {

/*!
 * \brief Returns a column display option
 * \param key DSettings option key, e.g. setting.processes_columns.proc_col_0
 * \return option pointer, or nullptr when DSettings is not ready or the key does not exist
 */
DTK_CORE_NAMESPACE::DSettingsOption *columnOption(const QString &key);

/*!
 * \brief Whether the column config has already been "migrated from the header snapshot".
 *
 * Legacy versions stored column visibility only in the header snapshot
 * (QHeaderView::saveState); DSettings has no *_col_* records. On the first startup after
 * upgrade, DSettings must be backfilled from the snapshot, otherwise json defaults would
 * overwrite user customization.
 * \param markerKey migration marker key (one each for process/service/user)
 */
bool columnDisplayMigrated(const QString &markerKey);

/*!
 * \brief Records the column config migration marker
 */
void setColumnDisplayMigrated(const QString &markerKey, bool migrated = true);

}  // namespace systemMonitorSettings

#endif  // SYSTEM_MONITOR_SETTINGS_H
