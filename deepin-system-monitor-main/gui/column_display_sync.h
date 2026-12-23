// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COLUMN_DISPLAY_SYNC_H
#define COLUMN_DISPLAY_SYNC_H

#include <QList>
#include <QObject>
#include <QString>

#include <functional>

class QHeaderView;

/*!
 * \brief 表头列可见性 ↔ DSettings 列显示配置的双向同步器。
 *
 * 进程表与系统服务表原本各有一份近重复的 initColumnDisplaySync() 实现，
 * 这里抽成独立类，只保留一处同步逻辑：
 *   - DSettings 复选框变化 → 表头列显示（并在需要时保存表头快照）；
 *   - 表头右键菜单变化 → 视图把 columnVisibilityChanged 接到
 *     onColumnVisibilityChanged()，由本类写回 DSettings；
 *   - 首次升级迁移：DSettings 中尚无列记录时，以已恢复的表头快照回填，
 *     避免用 json 默认值覆盖老用户自定义（历史版本只把可见性存在快照里）。
 *
 * 连接上下文的 receiver 固定为本对象（生命周期跟随视图），option 是跨越
 * 设置对话框的长生命周期单例，视图析构时 Qt 自动断开，不会残留悬挂 lambda。
 */
class ColumnDisplaySync : public QObject
{
    Q_OBJECT
public:
    //! 列映射：表头 logical index（= model 列号）↔ 列显示 option 序号
    struct Entry {
        int column = 0;
        int optIndex = 0;
    };

    /*!
     * \param header 目标表头
     * \param optionKeyPrefix option key 前缀，例如 "setting.processes_columns.proc_col_"
     * \param migrationMarkerKey 迁移标记 key（见 systemMonitorSettings::columnDisplayMigrated）
     * \param entries 列映射表（名称列固定，不参与）
     * \param persistHeaderState 保存表头快照的回调（通常是视图的 saveSettings）
     */
    ColumnDisplaySync(QHeaderView *header,
                      const QString &optionKeyPrefix,
                      const QString &migrationMarkerKey,
                      const QList<Entry> &entries,
                      std::function<void()> persistHeaderState,
                      QObject *parent = nullptr);

    //! DSettings 是否可用（不可用时不同步，避免列配置静默失效）
    bool isActive() const { return m_active; }

public Q_SLOTS:
    //! 表头列可见性变化（视图 columnVisibilityChanged 信号）→ 写回 DSettings
    void onColumnVisibilityChanged(int column, bool visible);

private:
    void migrateFromHeaderSnapshot();
    void connectSettings();
    void applySettingsToHeader();

    QHeaderView *m_header = nullptr;
    QString m_keyPrefix;
    QString m_markerKey;
    QList<Entry> m_entries;
    std::function<void()> m_persist;
    bool m_active = false;
};

#endif  // COLUMN_DISPLAY_SYNC_H
