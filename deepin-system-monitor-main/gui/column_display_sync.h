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
 * \brief Two-way synchronizer between header column visibility and the DSettings
 * column display options.
 *
 * The process table and the system service table used to carry two nearly duplicate
 * initColumnDisplaySync() implementations; this class extracts them into one place with
 * a single copy of the sync logic:
 *   - DSettings checkbox change → header column display (saving the header snapshot when needed);
 *   - header context menu change → the view connects columnVisibilityChanged to
 *     onColumnVisibilityChanged(), which writes back to DSettings;
 *   - first-upgrade migration: when DSettings has no column records yet, backfill from
 *     the restored header snapshot so json defaults never overwrite a long-time user's
 *     customization (legacy versions stored visibility only in the snapshot).
 *
 * The receiver of every connection context is this object (its lifetime follows the view);
 * the option is a long-lived singleton that outlives the settings dialog. Qt disconnects
 * automatically when the view is destroyed, leaving no dangling lambdas.
 */
class ColumnDisplaySync : public QObject
{
    Q_OBJECT
public:
    //! Column mapping: header logical index (= model column) ↔ column display option index
    struct Entry {
        int column = 0;
        int optIndex = 0;
    };

    /*!
     * \param header target header view
     * \param optionKeyPrefix option key prefix, e.g. "setting.processes_columns.proc_col_"
     * \param migrationMarkerKey marker key (see systemMonitorSettings::columnDisplayMigrated)
     * \param entries column mapping table (the name column is fixed and excluded)
     * \param persistHeaderState saves the header snapshot (usually the view's saveSettings)
     */
    ColumnDisplaySync(QHeaderView *header,
                      const QString &optionKeyPrefix,
                      const QString &migrationMarkerKey,
                      const QList<Entry> &entries,
                      std::function<void()> persistHeaderState,
                      QObject *parent = nullptr);

    //! Whether DSettings is available (when not, no syncing; column config never fails silently)
    bool isActive() const { return m_active; }

public Q_SLOTS:
    //! Header column visibility change (columnVisibilityChanged signal) → write back to DSettings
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
