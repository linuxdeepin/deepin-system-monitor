// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 静态截图钩子（仅供调试/验证，不参与业务逻辑）
//
// 环境变量（未设置 DM_SHOT / DM_SHOT_DIR 时本文件为空操作，零开销）：
//   DM_SHOT=/path/out.png        单张截图：主窗口渲染完成后抓图保存并退出
//   DM_SHOT_DIR=/path/dir        批量截图：顶部 tab（proc/service/account）各抓一张
//   DM_SHOT_TAB=proc|service|account|<0-2>   顶部 tab（进程/服务/账户）
//   DM_SHOT_CAT=<序号|按钮名>     页内子筛选按钮（如进程页的 应用/我的进程/所有进程）
//   DM_SHOT_ROW=<序号|last>      选中表格某一行；DM_SHOT_ROWS=all 逐行各抓一张（-rNN）
//   DM_SHOT_SCROLL=<像素|bottom>  滚动滚动区
//   DM_SHOT_HOVER=x,y / DM_SHOT_TOOLTIP=x,y  注入悬停 / 悬停+气泡提示
//   DM_SHOT_CONTEXT=x,y          触发应用右键菜单（QMenu::exec，抓完自动关）
//   DM_SHOT_GRAB=screen + DM_SHOT_MARGIN=<px> 整屏抓（配 xvfb+kwin 有圆角/阴影）
//   DM_SHOT_LANG=<lang> / DM_SHOT_QM=<file.qm> 覆盖系统翻译
//   DM_SHOT_SIZE=WxH / SETTLE_MS / READY_TIMEOUT_MS / KEEP
//   DM_SHOT_PERF_DETAIL=cpu|memory|network|disk  切换性能监控页右侧详情子页面
//
// 关于"DTK 样式"：默认 offscreen 下平台主题插件不加载，调色板退化；启动前设
// QT_QPA_PLATFORMTHEME=deepin 拿回系统样式；dxcb 无 DISPLAY 会崩，需 xvfb-run。
// 本应用 offscreen 下会段错误，统一用 xcb/dxcb（xvfb）跑。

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
 * @brief arm: 在主窗口构造完成后调用一次；未启用钩子时为空操作
 * @param mainWindow 应用主窗口（DMainWindow）
 */
void arm(QWidget *mainWindow);

} // namespace ShotHook

#endif // SHOT_HOOK_H
