// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "column_display_sync.h"

#include "system_monitor_settings.h"
#include "ddlog.h"

#include <DSettingsOption>

#include <QHeaderView>

using namespace DDLog;

ColumnDisplaySync::ColumnDisplaySync(QHeaderView *header,
                                     const QString &optionKeyPrefix,
                                     const QString &migrationMarkerKey,
                                     const QList<Entry> &entries,
                                     std::function<void()> persistHeaderState,
                                     QObject *parent)
    : QObject(parent)
    , m_header(header)
    , m_keyPrefix(optionKeyPrefix)
    , m_markerKey(migrationMarkerKey)
    , m_entries(entries)
    , m_persist(std::move(persistHeaderState))
{
    qCDebug(app) << "ColumnDisplaySync created, prefix:" << m_keyPrefix
                 << "marker:" << m_markerKey << "entries:" << m_entries.size();

    if (m_header == nullptr || m_entries.isEmpty()) {
        qCWarning(app) << "ColumnDisplaySync disabled: header or entries invalid";
        return;
    }

    // Migrate/apply first, then connect: migration writes options, and an already-connected
    // option would refresh the header in the other direction
    migrateFromHeaderSnapshot();
    connectSettings();
    applySettingsToHeader();
    m_active = true;
}

void ColumnDisplaySync::migrateFromHeaderSnapshot()
{
    if (systemMonitorSettings::columnDisplayMigrated(m_markerKey)) {
        return;
    }

    qCInfo(app) << "migrating column display config from header snapshot, marker:" << m_markerKey;
    for (const Entry &entry : m_entries) {
        auto *option = systemMonitorSettings::columnOption(
                m_keyPrefix + QString::number(entry.optIndex));
        if (option == nullptr) {
            qCWarning(app) << "missing column option during migration, marker not written:"
                           << m_keyPrefix + QString::number(entry.optIndex);
            return;
        }
        // Legacy versions stored column visibility only in the header snapshot: backfill
        // DSettings from it after upgrade so json defaults never overwrite user choices
        option->setValue(!m_header->isSectionHidden(entry.column));
    }
    systemMonitorSettings::setColumnDisplayMigrated(m_markerKey);
}

void ColumnDisplaySync::connectSettings()
{
    for (const Entry &entry : m_entries) {
        auto *option = systemMonitorSettings::columnOption(
                m_keyPrefix + QString::number(entry.optIndex));
        if (option == nullptr) {
            qCWarning(app) << "missing column display option:" << m_keyPrefix + QString::number(entry.optIndex);
            continue;
        }
        connect(option, &DTK_CORE_NAMESPACE::DSettingsOption::valueChanged, this,
                [this, entry](const QVariant &value) {
                    const bool visible = value.toBool();
                    if (m_header->isSectionHidden(entry.column) == !visible) {
                        return;   // header already matches; skip to avoid a redundant write
                    }
                    m_header->setSectionHidden(entry.column, !visible);
                    if (m_persist) {
                        m_persist();
                    }
                });
    }
}

void ColumnDisplaySync::applySettingsToHeader()
{
    for (const Entry &entry : m_entries) {
        auto *option = systemMonitorSettings::columnOption(
                m_keyPrefix + QString::number(entry.optIndex));
        if (option == nullptr) {
            continue;
        }
        m_header->setSectionHidden(entry.column, !option->value().toBool());
    }
}

void ColumnDisplaySync::onColumnVisibilityChanged(int column, bool visible)
{
    if (!m_active) {
        return;
    }
    for (const Entry &entry : m_entries) {
        if (entry.column != column) {
            continue;
        }
        auto *option = systemMonitorSettings::columnOption(
                m_keyPrefix + QString::number(entry.optIndex));
        if (option != nullptr && option->value().toBool() != visible) {
            option->setValue(visible);
        }
        return;
    }
}
