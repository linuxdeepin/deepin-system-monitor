// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SYSTEM_MONITOR_SETTINGS_H
#define SYSTEM_MONITOR_SETTINGS_H

#include <DSettingsOption>

#include <QString>

/*!
 * \brief 「列表显示」列配置的统一访问门面。
 *
 * ProcessTableView / SystemServiceTableView 通过本门面读写列显示配置，
 * 不再直接依赖设置对话框模块（gui/dialog/systemprotectionsetting.h），
 * 后续替换持久化后端（例如改为表头快照单一事实源）时只需改本门面。
 */
namespace systemMonitorSettings {

/*!
 * \brief 取列显示配置项
 * \param key DSettings 选项 key，例如 setting.processes_columns.proc_col_0
 * \return 配置项指针；DSettings 未就绪或 key 不存在时返回 nullptr
 */
DTK_CORE_NAMESPACE::DSettingsOption *columnOption(const QString &key);

/*!
 * \brief 列配置是否已完成「从表头快照迁移」。
 *
 * 历史版本只把列可见性存在表头快照（QHeaderView::saveState）里，
 * DSettings 中没有 *_col_* 记录。首次升级启动时需以快照为准回填 DSettings，
 * 否则会用 json 默认值覆盖用户自定义。
 * \param markerKey 迁移标记 key（进程/服务/用户各一份）
 */
bool columnDisplayMigrated(const QString &markerKey);

/*!
 * \brief 记录列配置迁移标记
 */
void setColumnDisplayMigrated(const QString &markerKey, bool migrated = true);

}  // namespace systemMonitorSettings

#endif  // SYSTEM_MONITOR_SETTINGS_H
