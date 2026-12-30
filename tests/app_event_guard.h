// Copyright (C) 2026 UnionTech Software Technology Co., Ltd.
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 进程级 Application::event 守卫
//
// 多个 GUI 套件的用例会经 MainWindow::showEvent → singleShot → onStartMonitorJob
// 向 qApp 投递 kMonitorStartEventType / kNetifStartEventType；事件投递时机晚于
// 单个测试体（定时器在下一个用例甚至下一个套件的事件循环里才触发），若此时
// 真实 Application::event 生效，监控线程会在测试中途/退出阶段启动并与静态对象
// 析构竞态导致段错误。因此除 ApplicationTest 外，整个测试进程都吞掉这两个
// 启动事件；ApplicationTest 在 SetUp 临时还原真实函数以验证事件分发，
// TearDown 停止线程后重新打上。
// 守卫桩有意存活至进程结束，且必须先于各套件自己的成员 Stub 安装，这样成员
// Stub 析构还原时回到的是本守卫而非真实函数。
#include "application.h" // NOLINT(build/include): 位于 deepin-system-monitor-main

#include <QApplication>
#include <QEvent>

#include "stub.h"

namespace app_event_guard {

inline bool swallowMonitorStart(Application *self, QEvent *event)
{
    if (event && (event->type() == kMonitorStartEventType || event->type() == kNetifStartEventType)) {
        return true;
    }
    return self->QApplication::event(event);
}

using AppEventFptr = bool (*)(Application *, QEvent *);

inline AppEventFptr realAppEvent()
{
    // 成员函数指针到普通函数指针的转换属条件支持特性，沿用本仓库桩代码的 C 风格强转
    return (AppEventFptr)(&Application::event);
}

inline Stub &stub()
{
    static Stub s;
    return s;
}

inline bool &installed()
{
    static bool flag = false;
    return flag;
}

// 幂等安装吞事件桩（首次安装记录原始字节，重复调用不覆盖记录）
inline void installSwallow()
{
    if (!installed()) {
        stub().set(realAppEvent(), &swallowMonitorStart);
        installed() = true;
    }
}

// 还原真实 Application::event（供 ApplicationTest 使用）
inline void restoreReal()
{
    if (installed()) {
        stub().reset(realAppEvent());
        installed() = false;
    }
}

} // namespace app_event_guard
