// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "systemmonitorplugin.h"

#include "systemmonitorcontroller.h"

#include <QQuickView>
#include <QQmlContext>
#include <QQmlEngine>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCoreApplication>
#include <DGuiApplicationHelper>
#include <DStandardPaths>

DGUI_USE_NAMESPACE
DCORE_USE_NAMESPACE

#define SYSTEM_MONITOR_KEY "system-monitor"
#define STATE_KEY "enable"

SystemMonitorPlugin::SystemMonitorPlugin(QObject *parent)
    : QObject(parent)
{
}

SystemMonitorPlugin::~SystemMonitorPlugin()
{
    if (m_cardView) {
        delete m_cardView;
        m_cardView = nullptr;
    }
}

const QString SystemMonitorPlugin::pluginName() const
{
    return QStringLiteral("system-monitor");
}

const QString SystemMonitorPlugin::pluginDisplayName() const
{
    return QCoreApplication::translate("Plugin.DisplayName", "System Monitor");
}

void SystemMonitorPlugin::init(PluginProxyInterface *proxyInter)
{
    m_proxyInter = proxyInter;

    // Load translations via DTK helper (searches standard data dirs)
    const QString trName = QStringLiteral("deepin-system-monitor-dde-shell-plugin");
    QStringList trDirs;
    const auto dataDirs = DStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for (const auto &dir : dataDirs) {
        trDirs << QDir(dir).filePath(QStringLiteral("deepin-system-monitor-dde-shell-plugin/translations"));
    }
    DGuiApplicationHelper::loadTranslator(trName, trDirs, { QLocale::system() });

    // Create controller (card data model)
    m_controller.reset(new SystemMonitorController(this));

    refreshPluginItemsVisible();
}

QWidget *SystemMonitorPlugin::itemWidget(const QString &itemKey)
{
    // 纯卡片插件：不提供任何停靠/托盘/快捷面板控件，卡片 surface 由加载器
    // 经 cardWindow() 直接创建，不经过 itemWidget。
    Q_UNUSED(itemKey)
    return nullptr;
}

Dock::PluginFlags SystemMonitorPlugin::flags() const
{
    // 仅声明 Attribute_HasCard：不声明 Type_Quick/Type_Tray，不向托盘/快捷
    // 面板暴露任何项。卡片 surface 由加载器直接创建，其 create_plugin 应答
    // 携带 MSG_DOCK_FASHION_MODE，加载器据此决定卡片显隐（见 dde-tray-loader
    // WidgetPlugin::itemAdded 对纯卡片插件的处理）。
    return Dock::Attribute_HasCard;
}

bool SystemMonitorPlugin::pluginIsDisable()
{
    return !m_proxyInter->getValue(this, STATE_KEY, true).toBool();
}

void SystemMonitorPlugin::pluginStateSwitched()
{
    m_proxyInter->saveValue(this, STATE_KEY, pluginIsDisable());
    refreshPluginItemsVisible();
}

int SystemMonitorPlugin::itemSortKey(const QString &itemKey)
{
    const QString key = QString("pos_%1_%2").arg(itemKey).arg(Dock::Efficient);
    return m_proxyInter->getValue(this, key, -1).toInt();
}

void SystemMonitorPlugin::setSortKey(const QString &itemKey, const int order)
{
    const QString key = QString("pos_%1_%2").arg(itemKey).arg(Dock::Efficient);
    m_proxyInter->saveValue(this, key, order);
}

const QString SystemMonitorPlugin::itemContextMenu(const QString &itemKey)
{
    Q_UNUSED(itemKey)

    QJsonObject menuObj;
    QJsonArray items;

    QJsonObject openItem;
    openItem["itemId"] = "open";
    openItem["itemText"] = QCoreApplication::translate("Plugin.OpenSystemMonitor", "Open");
    openItem["isActive"] = true;
    items.append(openItem);

    menuObj["items"] = items;
    return QJsonDocument(menuObj).toJson();
}

void SystemMonitorPlugin::invokedMenuItem(const QString &itemKey, const QString &menuId, const bool checked)
{
    Q_UNUSED(itemKey)
    Q_UNUSED(checked)

    if (menuId == QLatin1String("open")) {
        m_controller->openSystemMonitor();
    }
}

void SystemMonitorPlugin::refreshIcon(const QString &itemKey)
{
    Q_UNUSED(itemKey)
}

QString SystemMonitorPlugin::cardItemKey() const
{
    return QStringLiteral("system-monitor-card");
}

QWindow *SystemMonitorPlugin::cardWindow() const
{
    if (m_cardView) {
        return m_cardView;
    }

    auto view = new QQuickView;
    view->setColor(Qt::transparent);
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->rootContext()->setContextProperty(QStringLiteral("systemMonitorController"), m_controller.data());
    view->setSource(QUrl(QStringLiteral("qrc:/systemmonitor/SystemMonitorCard.qml")));
    if (view->status() == QQuickView::Error) {
        // 卡片 QML 加载失败会导致 dock 静默回退邮件卡片，这里必须留下可追查的日志
        qWarning() << "system-monitor: load card qml failed:" << view->errors();
        delete view;
        return nullptr;
    }

    // Parent to this plugin so the window is destroyed before unload
    QQmlEngine::setObjectOwnership(view, QQmlEngine::CppOwnership);
    connect(this, &QObject::destroyed, view, [view](QObject*){ delete view; });

    m_cardView = view;
    return m_cardView;
}

void SystemMonitorPlugin::refreshPluginItemsVisible()
{
    if (!m_proxyInter) {
        return;
    }

    if (pluginIsDisable()) {
        m_proxyInter->itemRemoved(this, SYSTEM_MONITOR_KEY);
        return;
    }

    m_proxyInter->itemAdded(this, SYSTEM_MONITOR_KEY);
}

