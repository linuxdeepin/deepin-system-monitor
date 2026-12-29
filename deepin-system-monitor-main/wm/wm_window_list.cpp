// Copyright (C) 2019 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wm_window_list.h"
#include "wm_atom.h"
#include "wm_property.h"
#include "common/thread_manager.h"
#include "system/system_monitor.h"
#include "system/system_monitor_thread.h"
#include "process/process_db.h"
#include "common/common.h"
#include "helper.hpp"
#include "ddlog.h"

#include <QtDBus>

#include <xcb/xcb.h>

using namespace DDLog;
using namespace core::process;
using namespace common::core;
using namespace common::init;
using namespace core::system;

namespace core {
namespace wm {

struct XReplyDeleter {
    void operator()(void *p)
    {
        free(p);
    }
};
using XGetPropertyReply = std::unique_ptr<xcb_get_property_reply_t, XReplyDeleter>;
using XGetAtomNameReply = std::unique_ptr<xcb_get_atom_name_reply_t, XReplyDeleter>;

const int maxImageW = 1024;
const int maxImageH = 1024;
const int offsetImagePointerWH = 2;

WMWindowList::WMWindowList(QObject *parent)
    : QObject(parent)
{
    qCDebug(app) << "WMWindowList created";
}

void WMWindowList::addDesktopEntryApp(Process *proc)
{
    if (!proc)
        return;

    auto pid = proc->pid();
    qCDebug(app) << "Considering pid" << pid << "for desktop entry app cache";

    if (!isTrayApp(pid)
            && !isGuiApp(pid)
            && !m_desktopEntryCache.contains(pid)) {

        // check if cmd is a shell or scripting language
        auto isCmdInList = [ = ](const QString & cmd) {
            auto subCmd = cmd.mid(cmd.lastIndexOf('/') + 1);
            for (auto s : shellList) {
                if (subCmd.startsWith(s.toLocal8Bit())) {
                    return true;
                }
            }
            for (auto s : scriptList) {
                if (cmd.startsWith(s.toLocal8Bit())) {
                    return true;
                }
            }
            return false;
        };

        bool bb = false;
        if (proc->cmdline().size() > 0) {
            auto cmd = proc->cmdline()[0];
            if (cmd.startsWith("/")) {
                // cmd starts with full path
                bb = isCmdInList(cmd);
            } else {
                // cmd starts with raw name
                for (auto p : pathList) {
                    bb = isCmdInList(p.append('/').append(cmd));
                    if (bb) {
                        break;
                    }
                }
            }
        }

        if (!bb) {
            qCDebug(app) << "Pid" << pid << "is a shell/script, not adding to desktop entry cache";
            m_desktopEntryCache << pid;
        }
    }
}

int WMWindowList::getAppCount()
{
    qCDebug(app) << "Calculating app count...";
    //Judge whether the current user is root
    Process proc(static_cast<int>(qApp->applicationPid()));
    //read Process Info
    proc.readProcessInfo();
    bool isRootUser = false;
    //Compare with Root UID 0
    if (0 == proc.userName().compare("root", Qt::CaseInsensitive)) {
        isRootUser = true;
    } else {
        isRootUser = false;
    }
    int trayAppNum = 0;
    unsigned long traySize = m_trayAppcache.size();
    std::multimap<pid_t, WMWindow>::iterator itTray;
    //if uid = 0,read tray apps number
    for (itTray = m_trayAppcache.begin(); itTray != m_trayAppcache.end(); ++itTray) {
        Process proc(itTray->first);
        proc.readProcessInfo();
        uid_t  procUid = proc.uid();
        if (procUid == 0) {
            trayAppNum++;
        }
        // 判断托盘应用缓存大小 如果不想等则退出当前循环
        if (traySize != m_trayAppcache.size())
            break;
    }
    int guiAppNum = 0;
    std::multimap<pid_t, WMWindow>::iterator itGui;
    unsigned long  guiSize = m_guiAppcache.size();
    //if uid = 0,read gui apps number
    for (itGui = m_guiAppcache.begin(); itGui != m_guiAppcache.end(); ++itGui) {
        Process proc(itGui->first);
        proc.readProcessInfo();
        uid_t  procUid = proc.uid();
        if (procUid == 0) {
            guiAppNum++;
        }
        // 判断gui应用缓存大小 如果不想等则退出当前循环
        if (guiSize != m_guiAppcache.size())
            break;
    }
    //if uid = 0, read desktop apps number
    int desktopAppNum = 0;
    int desktopSize = m_desktopEntryCache.size();
    for (int i = 0; i < m_desktopEntryCache.size(); i++) {
        Process proc(m_desktopEntryCache.at(i));
        proc.readProcessInfo();
        uid_t  procUid = proc.uid();
        if (procUid == 0) {
            desktopAppNum++;
        }
        // 判断桌面应用缓存大小 如果不想等则退出当前循环
        if (desktopSize != m_desktopEntryCache.size())
            break;
    }
    //if user is root,add all numbers of app, otherwise, minuse root user's apps
    if (isRootUser) {
        return trayAppNum + guiAppNum + desktopAppNum;
    } else {
        return static_cast<int>(m_trayAppcache.size() + m_guiAppcache.size()) + m_desktopEntryCache.size() - trayAppNum - guiAppNum - desktopAppNum;
    }
}

bool WMWindowList::isTrayApp(pid_t pid) const
{
    bool result = m_trayAppcache.find(pid) != m_trayAppcache.end();
    // qCDebug(app) << "Checking if pid" << pid << "is a tray app:" << result;
    return result;
}

bool WMWindowList::isGuiApp(pid_t pid) const
{
    bool result = m_guiAppcache.find(pid) != m_guiAppcache.end();
    // qCDebug(app) << "Checking if pid" << pid << "is a GUI app:" << result;
    return result;
}

bool WMWindowList::isDesktopEntryApp(pid_t pid) const
{
    bool result = m_desktopEntryCache.contains(pid);
    // qCDebug(app) << "Checking if pid" << pid << "is a desktop entry app:" << result;
    return result;
}

void WMWindowList::removeDesktopEntryApp(pid_t pid)
{
    qCDebug(app) << "Removing pid" << pid << "from desktop entry app cache";
    m_desktopEntryCache.removeAll(pid);
}

QImage WMWindowList::getWindowIcon(pid_t pid) const
{
    qCDebug(app) << "Getting window icon for pid:" << pid;
    auto search = m_guiAppcache.find(pid);
    WMWId winId = UINT32_MAX;
    if (search != m_guiAppcache.end()) {
        winId = search->second->winId;
    }

    auto *conn = m_conn.xcb_connection();
    if (!conn) {
        qCWarning(app) << "No X connection available, cannot get window icon for pid:" << pid;
        return {};
    }
    auto cookie = xcb_get_property(conn, false, winId, m_conn.atom(WMAtom::_NET_WM_ICON), XCB_ATOM_ANY, 0, UINT32_MAX);
    XGetPropertyReply reply(xcb_get_property_reply(conn, cookie, nullptr));

    if (reply) {
        if (!propertyHas32BitItems(reply.get(), offsetImagePointerWH + 1)) {
            qCDebug(app) << "No valid icon data found for pid:" << pid;
            return {};
        }

        const auto *data = reinterpret_cast<const uint32_t *>(xcb_get_property_value(reply.get()));
        if (data) {
            const auto *data_end = data + reply->value_len;
            //get the maximum image from data
            uint32_t max_w = 0;
            uint32_t max_h = 0;

            const uint32_t *max_icon = nullptr;

            while (static_cast<size_t>(data_end - data) >= static_cast<size_t>(offsetImagePointerWH)) {
                const uint32_t w = data[0];
                const uint32_t h = data[1];

                data += offsetImagePointerWH;

                if (w == 0 || h == 0 || w > static_cast<uint32_t>(maxImageW)
                        || h > static_cast<uint32_t>(maxImageH)) {
                    break;
                }

                const size_t size = static_cast<size_t>(w) * h;
                if (size > static_cast<size_t>(data_end - data)) {
                    break;
                }

                if (w > max_w || h > max_h) {
                    max_icon = data;
                    max_w = w;
                    max_h = h;
                }

                data += size;
            }

            if (max_icon != nullptr) {
                QImage img(static_cast<int>(max_w), static_cast<int>(max_h), QImage::Format_ARGB32);
                if (img.isNull()) {
                    return {};
                }

                const size_t byteCount = static_cast<size_t>(max_w) * max_h;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
                if (byteCount != static_cast<size_t>(img.byteCount() / 4)) {
#else
                if (byteCount != static_cast<size_t>(img.sizeInBytes() / 4)) {
#endif
                    return {};
                }

                std::memcpy(img.bits(), max_icon, byteCount * sizeof(uint32_t));
                return img;
            }
        }
    }
    qCDebug(app) << "Failed to get/parse window icon for pid:" << pid;
    return {};
}

QString WMWindowList::getWindowTitle(pid_t pid) const
{
    qCDebug(app) << "Getting window title for pid:" << pid;
    // process may have multiple window opened, each with a different title
    auto range = m_guiAppcache.equal_range(pid);
    QList<QString> titles;
    for (auto i = range.first; i != range.second; ++i)
        titles << i->second->title;

    if (titles.size() > 1) {
        QString title;
        // format: [abc]|[def]|[ghi]...
        for (int j = titles.size() - 1; j >= 0; j--) {
            title.append(QString("[%1]").arg(titles[j]));
            if (j > 0)
                title.append(" | ");
        }
        return title;
    } else if (titles.size() == 1) {
        return titles[0];
    } else {
        qCWarning(app) << "Could not find window ID for pid:" << pid;
        return {};
    }
}

QList<WMWId> WMWindowList::getTrayWindows() const
{
    QDBusInterface busInterface(common::systemInfo().TrayManagerService, common::systemInfo().TrayManagerPath,
                                common::systemInfo().TrayManagerInterface, QDBusConnection::sessionBus());
    QDBusMessage reply = busInterface.call("Get", common::systemInfo().TrayManagerService, "TrayIcons");
    if (reply.arguments().isEmpty()) return {};
    QVariant v = reply.arguments().first();
    const QDBusArgument &argument = v.value<QDBusVariant>().variant().value<QDBusArgument>();

    argument.beginArray();
    QList<WMWId> winIds;
    while (!argument.atEnd()) {
        WMWId winId;

        argument >> winId;
        winIds << winId;
    }
    argument.endArray();

    return winIds;
}

void WMWindowList::updateWindowListCache()
{
    m_desktopEntryCache.clear();

    auto *conn = m_conn.xcb_connection();
    // get window info
    auto cookie = xcb_get_property(conn, 0, m_conn.rootWindow(), m_conn.atom(WMAtom::_NET_CLIENT_LIST_STACKING), XCB_ATOM_WINDOW, 0, UINT_MAX);
    xcb_flush(conn);
    XGetPropertyReply reply(xcb_get_property_reply(conn, cookie, nullptr));
    if (!reply)
        return;

    m_guiAppcache.clear();
    const xcb_get_property_reply_t *R = reply.get();
    if (!propertyHas32BitItems(R)) {
        qCWarning(app) << "Invalid _NET_CLIENT_LIST_STACKING property format";
        return;
    }

    for (uint32_t i = 0; i < R->value_len; ++i) {
        uint32_t rawWid = 0;
        if (!readProperty32(R, i, &rawWid)) {
            break;
        }
        auto wid = static_cast<WMWId>(rawWid);
        auto winfo = getWindowInfo(wid);
        const QStringList &windowtype = getWindowType(wid);
        if (winfo && (windowtype.contains("_NET_WM_WINDOW_TYPE_NORMAL") || windowtype.contains("_NET_WM_WINDOW_TYPE_DIALOG"))) {
            m_guiAppcache.insert({winfo->pid, std::move(winfo)});
        }
    }

    m_trayAppcache.clear();
    const QList<WMWId> &trayWndList = getTrayWindows();
    for (auto i = 0; i < trayWndList.size(); i++) {
        auto wid = trayWndList[i];
        auto winfo = getWindowInfo(wid);
        if (winfo && winfo.get()->pid > 0)
            m_trayAppcache.insert({winfo->pid, std::move(winfo)});
    }
}

pid_t WMWindowList::getWindowPid(WMWId winId) const
{
    qCDebug(app) << "Getting PID for window ID:" << winId;
    auto *conn = m_conn.xcb_connection();
    auto pidCookie = xcb_get_property(conn, 0, winId, m_conn.atom(WMAtom::_NET_WM_PID), XCB_ATOM_CARDINAL, 0, 4);

    XGetPropertyReply pidReply(xcb_get_property_reply(conn, pidCookie, nullptr));
    if (pidReply && pidReply->type == XCB_ATOM_CARDINAL) {
        uint32_t pid = 0;
        if (readProperty32(pidReply.get(), 0, &pid)) {
            return static_cast<pid_t>(pid);
        }
    }
    return -1;
}

QByteArray WMWindowList::getAtomName(xcb_connection_t *conn, xcb_atom_t atom) const
{
    qCDebug(app) << "Getting name for atom ID:" << atom;
    AtomMeta meta(new struct atom_meta());
    meta->atom = atom;

    auto cookie = xcb_get_atom_name(conn, atom);
    XGetAtomNameReply reply(xcb_get_atom_name_reply(conn, cookie, nullptr));
    if (reply) {
        auto len = xcb_get_atom_name_name_length(reply.get());
        auto name = xcb_get_atom_name_name(reply.get());
        meta->name = QByteArray{name, len};
    }

    return meta->name;
}

QStringList WMWindowList::getWindowType(WMWId winId) const
{
    qCDebug(app) << "Getting window type for window ID:" << winId;
    QStringList windowType;
    auto *conn = m_conn.xcb_connection();
    auto windowTypeCookie = xcb_get_property(conn, 0, winId, m_conn.atom(WMAtom::_NET_WM_WINDOW_TYPE), XCB_ATOM_ATOM, 0, BUFSIZ);

    XGetPropertyReply windowTypeReply(xcb_get_property_reply(conn, windowTypeCookie, nullptr));
    if (windowTypeReply && windowTypeReply->type != XCB_NONE && propertyHas32BitItems(windowTypeReply.get(), 1)) {
        const uint32_t count = qMin(windowTypeReply->value_len, kMaxWindowPropertyAtoms);
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t atom = 0;
            if (!readProperty32(windowTypeReply.get(), i, &atom)) {
                break;
            }
            windowType << getAtomName(conn, atom);
        } // !for
    }
    return windowType;
}

WMWindow WMWindowList::getWindowInfo(WMWId winId)
{
    qCDebug(app) << "Getting window info for window ID:" << winId;
    WMWindow window(new struct wm_window_t());
    window->winId = winId;

    auto *conn = m_conn.xcb_connection();
    // pid
    auto pidCookie = xcb_get_property(conn, 0, winId, m_conn.atom(WMAtom::_NET_WM_PID), XCB_ATOM_CARDINAL, 0, 4);
    // title
    auto netNameCookie = xcb_get_property(conn, 0, winId, m_conn.atom(WMAtom::_NET_WM_NAME), m_conn.atom(WMAtom::UTF8_STRING), 0, BUFSIZ);

    xcb_flush(conn);

    XGetPropertyReply pidReply(xcb_get_property_reply(conn, pidCookie, nullptr));
    window->pid = -1;
    if (pidReply && pidReply->type == XCB_ATOM_CARDINAL) {
        uint32_t pid = 0;
        if (readProperty32(pidReply.get(), 0, &pid)) {
            window->pid = static_cast<pid_t>(pid);
        }
    }

    const char *name {};
    int len {};
    xcb_atom_t encoding = XCB_NONE;
    XGetPropertyReply netNameReply(xcb_get_property_reply(conn, netNameCookie, nullptr));
    XGetPropertyReply nameReply;
    if (netNameReply && netNameReply->type != XCB_NONE) {
        name = reinterpret_cast<const char *>(xcb_get_property_value(netNameReply.get()));
        len = xcb_get_property_value_length(netNameReply.get());
        encoding = netNameReply->type;
    } else {
        auto nameCookie = xcb_icccm_get_wm_name(conn, winId);
        nameReply.reset(xcb_get_property_reply(conn, nameCookie, nullptr));
        if (nameReply && nameReply->type != XCB_NONE) {
            name = reinterpret_cast<const char *>(xcb_get_property_value(nameReply.get()));
            len = xcb_get_property_value_length(nameReply.get());
            encoding = nameReply->type;
        }
    }

    if (len > 0 && name != nullptr) {
        qCDebug(app) << "Window name:" << QByteArray::fromRawData(name, len) << "Length:" << len << "Encoding:" << encoding;
        if (encoding == XCB_ATOM_STRING) {
            window->title = QString::fromLocal8Bit(name, len);
        } else if (encoding == m_conn.atom(WMAtom::UTF8_STRING)) {
            window->title = QString::fromUtf8(name, len);
        }
    }

    return window;
}

} // namespace wm
} // namespace core
