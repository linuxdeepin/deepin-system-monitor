// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DEVICE_STAT_MERGER_H
#define DEVICE_STAT_MERGER_H

#include "device_stat.h"

namespace core {
namespace system {

DeviceStat mergeDeviceStat(const DeviceStat &base, const DeviceStat &overlay);

} // namespace system
} // namespace core

#endif // DEVICE_STAT_MERGER_H
