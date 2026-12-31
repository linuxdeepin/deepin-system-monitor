// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WM_PROPERTY_H
#define WM_PROPERTY_H

#include <xcb/xcb.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace core {
namespace wm {

constexpr uint32_t kMaxWindowPropertyAtoms = 64;

/**
 * @brief Check that an X11 property reply uses 32-bit items and has at least
 *        \a minItems complete items in its value buffer.
 */
inline bool propertyHas32BitItems(const xcb_get_property_reply_t *reply, uint32_t minItems = 0)
{
    if (!reply || reply->format != 32 || reply->value_len < minItems)
        return false;

    const int valueBytes = xcb_get_property_value_length(reply);
    return valueBytes >= 0
            && static_cast<uint64_t>(valueBytes) >= static_cast<uint64_t>(reply->value_len) * sizeof(uint32_t);
}

/**
 * @brief Read item \a index from a validated 32-bit X11 property reply.
 *        Uses memcpy so callers never rely on the reply buffer alignment.
 */
inline bool readProperty32(const xcb_get_property_reply_t *reply, size_t index, uint32_t *value)
{
    if (!value || !reply || reply->format != 32 || index >= reply->value_len)
        return false;

    const int valueBytes = xcb_get_property_value_length(reply);
    if (valueBytes < 0
            || static_cast<uint64_t>(valueBytes) < (static_cast<uint64_t>(index) + 1) * sizeof(uint32_t))
        return false;

    const auto *data = static_cast<const uint8_t *>(xcb_get_property_value(reply));
    if (!data)
        return false;

    std::memcpy(value, data + index * sizeof(uint32_t), sizeof(uint32_t));
    return true;
}

} // namespace wm
} // namespace core

#endif // WM_PROPERTY_H
