// Copyright (C) 2011 ~ 2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "environments.h"
#include "accessible.h"
#include "common/common.h"
#include "application.h"
#include "settings.h"
#include "gui/main_window.h"
#include "common/perf.h"
#include "dbus/dbus_object.h"
#include "dbus/dbusalarmnotify.h"
#include "system/dmi_info.h"
#include "ddlog.h"

#include <DApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationSettings>
#endif
#include <DGuiApplicationHelper>
#include <DMainWindow>
#include <DWidgetUtil>
#include <DLog>

#include <QApplication>
#include <QDateTime>
#include <QAccessible>
#include <QSocketNotifier>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include "logger.h"

#ifdef ENABLE_SHOT_HOOK
#include "tool/shot_hook.h"
#endif
DWIDGET_USE_NAMESPACE
DCORE_USE_NAMESPACE

using namespace common::init;

static Application *g_app = nullptr;

// SIGTERM 自管道（self-pipe）的写端：信号处理器中只允许使用 async-signal-safe 的接口
static int g_sigPipeFds[2] = { -1, -1 };

void signalHandler(int signal)
{
    Q_UNUSED(signal)
    // 信号处理器中不能调用 QTimer::singleShot()、qCDebug() 等非 async-signal-safe
    // 的接口：信号可能恰好打断事件循环内部的中间状态，导致定时器事件永不触发、
    // 进程收到 SIGTERM 后不退出。残留进程会一直占用单实例 DBus 名
    // （com.deepin.systemMonitor），下一次启动时被 registerOrNotify() 误判为
    // 已有实例而静默退出，表现为“系统监视器启动不起来”。
    // 这里仅通过 write() 向自管道写入一个触发字节，真正的退出由主事件循环
    // 通过 QSocketNotifier 感知后调用 quit() 完成。
    const char trigger = 1;
    ssize_t ret = ::write(g_sigPipeFds[1], &trigger, sizeof(trigger));
    Q_UNUSED(ret)
}

int main(int argc, char *argv[])
{
    MLogger();   // 日志处理要放在app之前，否则QApplication
            // 内部可能进行了日志打印，导致环境变量设置不生效
// 为了兼容性
#if (DTK_VERSION >= DTK_VERSION_CHECK(5, 6, 8, 0))
    Dtk::Core::DLogManager::registerJournalAppender();
#else
    Dtk::Core::DLogManager::registerFileAppender();
#endif
#ifdef QT_DEBUG
    Dtk::Core::DLogManager::registerConsoleAppender();
#endif
    qCDebug(DDLog::app) << "Starting deepin-system-monitor";

    //Judge if Wayland
    WaylandSearchCentered();
    if (!QString(qgetenv("XDG_CURRENT_DESKTOP")).toLower().startsWith("deepin")) {
        qCDebug(DDLog::app) << "XDG_CURRENT_DESKTOP is not deepin, setting it.";
        setenv("XDG_CURRENT_DESKTOP", "Deepin", 1);
    }

    Application::setAttribute(Qt::AA_UseHighDpiPixmaps, true);
    Application app(argc, argv);
    g_app = &app;

    // 注册 SIGTERM 处理器以确保优雅退出：信号处理器内仅做 async-signal-safe 的
    // write()（自管道），由主事件循环通过 QSocketNotifier 感知后调用 quit()，
    // 保证 QApplication 正常析构、DBus 服务名随进程退出而释放。
    if (::pipe(g_sigPipeFds) == 0) {
        for (int fd : g_sigPipeFds) {
            ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
            ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) | FD_CLOEXEC);
        }
        auto *sigNotifier = new QSocketNotifier(g_sigPipeFds[0], QSocketNotifier::Read, &app);
        QObject::connect(sigNotifier, &QSocketNotifier::activated, &app, [sigNotifier] {
            sigNotifier->setEnabled(false);
            char buf[64];
            while (::read(g_sigPipeFds[0], buf, sizeof(buf)) > 0) {
            }
            sigNotifier->setEnabled(true);
            qCDebug(DDLog::app) << "Received SIGTERM, quitting gracefully";
            if (g_app) {
                g_app->quit();
            }
        });
        ::signal(SIGTERM, signalHandler);
    } else {
        // 自管道创建失败时保持系统默认 SIGTERM 行为（直接终止），避免残留进程占用单实例 DBus 名
        qCWarning(DDLog::app) << "Failed to create self-pipe for SIGTERM handling, fallback to default handler";
    }
    
    qCDebug(DDLog::app) << "Application object created";
    QCommandLineParser parser;
    parser.process(app);
    QStringList allArguments = parser.positionalArguments();
    if (allArguments.size() == 3 && allArguments.first().compare("alarm", Qt::CaseInsensitive) == 0) {
        qCDebug(DDLog::app) << "Alarm command detected, showing notification and exiting.";
        app.loadTranslator();
        DBusAlarmNotify::getInstance().showAlarmNotify(allArguments);
        return 0;
    }

    //=======通知已经打开的进程
#ifdef ENABLE_SHOT_HOOK
    const bool shotMode = ShotHook::armed();   // shot mode: skip single-instance, allow coexistence
#else
    const bool shotMode = false;
#endif
    if (!shotMode && !DBusObject::getInstance().registerOrNotify()) {
        qCDebug(DDLog::app) << "Another instance is already running, exiting.";
        return 0;
    }

    //获取 SMBIOS/DMI 表中的 CPU 频率信息（惰性加载，仅首次解析一次）
    qCDebug(DDLog::app) << "Getting CPU info from DMI table";
    DmiInfo::instance();
    PERF_PRINT_BEGIN("POINT-01", "");

    app.setAutoActivateWindows(true);
    //设置单例
    DGuiApplicationHelper::setSingleInstanceInterval(-1);
    if (shotMode || DGuiApplicationHelper::setSingleInstance(QString("deepin-system-monitor"),
                                                             DGuiApplicationHelper::UserScope)) {
        qCDebug(DDLog::app) << "Successfully set single instance, starting main application";
        app.loadTranslator();
#ifdef ENABLE_SHOT_HOOK
        ShotHook::installDebugTranslator();   // DM_SHOT_QM / DM_SHOT_LANG / DM_SHOT_QM_DIR
        ShotHook::applyDebugTheme();          // DM_SHOT_THEME (force palette before window creation)
#endif

        const QString descriptionText = DApplication::translate(
                "App.About",
                "System Monitor is a tool to monitor realtime system load, "
                "view and control processes and services running on your system.");

        const QString acknowledgementLink =
                "https://www.deepin.org/acknowledgments/deepin-system-monitor#thanks";

        app.setOrganizationName("deepin");
        app.setApplicationName("deepin-system-monitor");
        app.setApplicationDisplayName(DApplication::translate("App.About", "System Monitor"));
        app.setApplicationVersion(VERSION);

        app.setProductIcon(QIcon::fromTheme("deepin-system-monitor"));
        app.setProductName(DApplication::translate("App.About", "System Monitor"));
        app.setApplicationDescription(descriptionText);
        app.setApplicationAcknowledgementPage(acknowledgementLink);

        //app.setWindowIcon(QIcon::fromTheme("deepin-system-monitor")); //耗时40ms

        QAccessible::installFactory(accessibleFactory);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        DApplicationSettings appSettings;
#endif

        DLogManager::registerConsoleAppender();
        DLogManager::registerFileAppender();

        MainWindow mw;
        gApp->setMainWindow(&mw);
        mw.initDisplay();

        QObject::connect(&app,
                         &DApplication::newInstanceStarted,
                         &mw,
                         &MainWindow::activateWindow);

        Dtk::Widget::moveToCenter(&mw);
        qCDebug(DDLog::app) << "Showing main window";
        mw.show();

        qCDebug(DDLog::app) << "Starting application event loop";
        int result = app.exec();
        g_app = nullptr;
        return result;
    }

    qCDebug(DDLog::app) << "Could not set single instance, exiting.";
    g_app = nullptr;
    return 0;
}
