// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Static screenshot hook (for debugging/verification only, not part of app logic)
//

#ifndef SHOT_HOOK_H
#define SHOT_HOOK_H

class QWidget;

namespace ShotHook {

/**
 * @brief armed: whether the screenshot hook is enabled (DM_SHOT or DM_SHOT_DIR is set)
 */
bool armed();

/**
 * @brief installDebugTranslator: call once BEFORE the main window is created; installs the
 *  requested debug translation:
 *  DM_SHOT_QM=<file.qm>   load this qm directly (for checking a modified translation copy)
 *  DM_SHOT_LANG=<lang>    look up <app>_<lang>.qm (install tree / source tree translations)
 *  A later-installed translator takes priority and overrides the system translation loaded
 *  by DApplication::loadTranslator().
 *  No-op when neither variable is set.
 */
void installDebugTranslator();

/**
 * @brief applyDebugTheme: call once BEFORE the main window is created; forces the palette
 *  according to DM_SHOT_THEME:
 *  DM_SHOT_THEME=dark|light  affects this process only, for fixed dark/light screenshots
 *  No-op when not armed (only sets helper variables, does not affect normal runs)
 */
void applyDebugTheme();

/**
 * @brief arm: call once after the main window has been constructed; no-op when the hook is disabled
 * @param mainWindow the application main window (DMainWindow)
 */
void arm(QWidget *mainWindow);

} // namespace ShotHook

#endif // SHOT_HOOK_H
