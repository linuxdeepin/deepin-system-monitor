// Copyright (C) 2019 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef BASE_THREAD_H
#define BASE_THREAD_H

#include <QThread>

namespace common {
namespace core {

class BaseThread : public QThread
{
    Q_OBJECT

public:
    enum thread_key_t {
        kUnknowThread,
        kSystemMonitorThread,
        kNetifMonitorThread,

        kUserThread = 0xff
    };

    virtual int threadKey() const { return kUnknowThread; }

    /**
     * @brief 协作式停止请求：在线程管理器回退到 quit()/terminate() 之前调用，
     *        给自定义 run() 循环（不走事件循环的线程）一个设置退出标志、
     *        唤醒内部等待的机会。默认无操作。
     */
    virtual void requestStop() {}

    explicit BaseThread(QObject *parent = nullptr)
        : QThread(parent) {}

    virtual ~BaseThread() {}
};

} // namespace core
} // namespace common

#endif // BASE_THREAD_H
