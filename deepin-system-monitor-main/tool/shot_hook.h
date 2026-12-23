// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 静态截图钩子（仅供调试/验证，不参与业务逻辑）
//

#ifndef SHOT_HOOK_H
#define SHOT_HOOK_H

class QWidget;

namespace ShotHook {

/**
 * @brief armed: 是否启用了截图钩子（DM_SHOT 或 DM_SHOT_DIR 非空）
 */
bool armed();

/**
 * @brief installDebugTranslator: 在主窗口创建**之前**调用一次，安装指定的调试翻译
 *  DM_SHOT_QM=<file.qm>   直接加载这个 qm（临时改一份翻译来核对时用）
 *  DM_SHOT_LANG=<lang>    按语言名找 <app>_<lang>.qm（安装树 / 源码树 translations）
 *  后安装的 translator 优先，会覆盖 DApplication::loadTranslator() 装进去的系统翻译。
 *  两者都没设时为空操作。
 */
void installDebugTranslator();

/**
 * @brief applyDebugTheme: 在主窗口创建**之前**调用一次，按 DM_SHOT_THEME 强制调色板
 *  DM_SHOT_THEME=dark|light  只影响本进程，用于固定深/浅色截图
 *  未 armed 时为空操作（只设辅助变量不影响正常运行）
 */
void applyDebugTheme();

/**
 * @brief arm: 在主窗口构造完成后调用一次；未启用钩子时为空操作
 * @param mainWindow 应用主窗口（DMainWindow）
 */
void arm(QWidget *mainWindow);

} // namespace ShotHook

#endif // SHOT_HOOK_H
