// Copyright (C) 2019 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_manager.h"
#include "base_thread.h"
#include "ddlog.h"

namespace common {
namespace core {

using namespace DDLog;

Q_GLOBAL_STATIC(ThreadManager, theInstance)
ThreadManager *ThreadManager::instance()
{
    // qCDebug(app) << "ThreadManager instance";
    return theInstance();
}

ThreadManager::~ThreadManager()
{
    cleanup();
}

void ThreadManager::cleanup()
{
    for (auto it = m_threadDB.begin(); it != m_threadDB.end(); ++it) {
        BaseThread *thread = it.value();
        if (!thread)
            continue;

        if (thread->isRunning()) {
            // 先请求协作式停止（如设置退出标志、唤醒等待中的条件变量），
            // 避免线程在条件变量 wait() 中被 terminate() 强杀——强杀会留下
            // 被毒化的锁状态，导致后续析构中的 requestQuit()/wakeAll() 永久死锁，
            // 进程无法退出并残留占用单实例 DBus 名。
            thread->requestStop();
            thread->quit();
            if (!thread->wait(200)) {
                qCWarning(app) << "Thread" << thread->threadKey()
                               << "failed to quit in time, terminating";
                thread->terminate();
                thread->wait(100);
            }
        }

        delete thread;
        it.value() = nullptr;
    }

    m_threadDB.clear();
}

void ThreadManager::attach(BaseThread *thread)
{
    // qCDebug(app) << "ThreadManager attach thread with key:" << thread->threadKey();
    if (m_threadDB.contains(thread->threadKey())) {
        // qCDebug(app) << "thread already exists";
        return;
    }

    m_threadDB[thread->threadKey()] = thread;
}

} // namespace core
} // namespace common
