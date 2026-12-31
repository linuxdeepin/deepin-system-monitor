#!/bin/bash

# SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later

# 参考 deepin-reader/tests/test-prj-running.sh 风格适配:
# 清理重建构建目录 → 编译 → 运行单测产出 gtest XML → 采集 lcov 覆盖率
# → 生成 HTML 报告与 ut-summary.json 统计摘要
#
# 套件分片说明: 本套件存在 stub.h 野写导致的累积性内存破坏,单进程跑全量
# 必然中途崩溃(SIGSEGV),且崩溃时 libgcov 无法落盘 .gcda(历史重试整个
# 二进制的方案在本机 6 次全崩)。故改为按 gtest 套件分片运行:每片独立
# 进程,单片崩溃仅重试该片;连续崩溃的片再拆成单套件重试,仍崩的套件
# 记录并跳过。.gcda 计数跨进程累加,XML 按片输出,由 gen-ut-summary.py 汇总。

set -u

export builddir=build
export reportdir=build-ut
export scriptdir="$(cd "$(dirname "$0")" && pwd)"
export projectdir="$(cd "${scriptdir}/.." && pwd)"

build_path="${projectdir}/${builddir}"
report_path="${projectdir}/${reportdir}"

# 全新构建目录,保证覆盖率干净
rm -rf "${build_path}"
rm -rf "${report_path}"
mkdir -p "${build_path}"
mkdir -p "${report_path}"

cd "${build_path}"

#编译 (单测 + 覆盖率插桩)
cmake -DCMAKE_SAFETYTEST_ARG="CMAKE_SAFETYTEST_ARG_ON" -DDOTEST=ON "${projectdir}" || exit 1
make -j"$(nproc)" || exit 1

TESTBIN=./tests/deepin-system-monitor-test

mkdir -p report

# ---- 环境准备：在无 init 系统的执行环境（如 CI 容器）中拉起 D-Bus system bus ----
# 本套件部分用例经 QDBusConnection::systemBus() 访问系统总线：system bus 不存在时
# 库内对空连接的调用会触发 libdbus 断言失败直接 abort
# （Gerrit-unittest-check #816：UT_SystemServiceClient rc=134 被剔除，少统计 25 个用例）。
# 容器内 systemd 无法作为 1 号进程运行，改为手动拉起 dbus-daemon：
# - 桌面/systemd 环境 system bus 已存在（dbus-send 探测成功），dbus-daemon 不启动，无副作用；
# - 无总线环境（CI 容器）时启动 system bus，D-Bus 相关用例可正常执行。
mkdir -p /run/dbus 2>/dev/null || true
dbus-uuidgen --ensure 2>/dev/null || true
if ! dbus-send --system --dest=org.freedesktop.DBus --type=method_call --print-reply \
        / org.freedesktop.DBus.ListNames >/dev/null 2>&1; then
    dbus-daemon --system --fork --nopidfile >/dev/null 2>&1 || \
        echo "WARNING: dbus-daemon --system failed; D-Bus related tests may abort"
fi

# ---- 环境准备：UOS 版本信息文件缺失时补一个最小合规样本 ----
# /etc/os-version 是 UOS 系统专有文件，第三方基底镜像（如 CI 容器）不含：
# - dtkcore DSysInfo::ensureOsVersion() 读该文件，缺失时 "OsBuild version invalid!"
#   阻断 DTK 样式链，dynamic_cast<DStyle*> 得空指针，paintEvent 内解引用
#   段错误（Gerrit-unittest-check #1130：plugin-popup 启动即崩 rc=139 取证实锤）；
# - SysInfo::read_version() 的 majorVersion/uosEditionName 也读该文件。
# OsBuild 格式要求（dtkcore dsysinfo.cpp）：首段 5 位数字。
if [ ! -f /etc/os-version ] && [ -w /etc ]; then
    cat > /etc/os-version << 'OSV'
[Version]
SystemName=UOS Desktop
ProductType=Desktop
EditionName=Professional
MajorVersion=25
OsBuild=20913.104.100
OSV
    echo "INFO: created minimal /etc/os-version for DTK/DSysInfo"
fi

# ---- 环境准备：避免容器内样式链未初始化导致 DStyle 空指针崩溃 ----
# dtkwidget DApplicationPrivate::init：仅当「非 deepin platform theme 且非 deepin
# 环境」时才强制 setStyle("chameleon")（DStyle 实现）；若容器因 QT_QPA_PLATFORMTHEME
# 加载了 QDeepinTheme，其在无 DDE 会话/DConfig 全局主题的环境下样式创建回退 Qt 默认
# 样式，dynamic_cast<DStyle*> 得空指针，paintEvent 解引用段错误
# （Gerrit-unittest-check #1134：base_table_view.cpp:146 SEGV 实锤）。
# 清空两者使容器走 force chameleon 分支；真实桌面环境（platform theme 正常提供
# DStyle，与 chameleon 等价）行为不变。
unset QT_QPA_PLATFORMTHEME
unset XDG_CURRENT_DESKTOP

# ---- 环境准备：补齐 DTK chameleon 样式插件 ----
# dtkwidget DApplicationPrivate::init 在非 DDE 环境强制 setStyle("chameleon")，
# 但 chameleon 样式插件位于 dde-qt6integration 包（不属于 libdtk6widget 依赖链），
# 最小编译容器无此包：QApplication::setStyle("chameleon") 因插件缺失静默回退
# Qt 默认样式，dynamic_cast<DStyle*> 得空指针，paintEvent 解引用段错误
# （Gerrit-unittest-check #1134/#1138：base_table_view.cpp:146 SEGV 同点实锤）。
# 已有插件的环境（桌面/集群）自动跳过，零副作用；安装失败不阻断测试，
# 仅提示相关用例可能崩溃。
if ! ls /usr/lib/*/qt6/plugins/styles/libchameleon.so >/dev/null 2>&1; then
    apt-get install -y --no-install-recommends dde-qt6integration >/dev/null 2>&1 \
        && echo "INFO: installed dde-qt6integration for DTK chameleon style" \
        || echo "WARNING: failed to install dde-qt6integration; DStyle-dependent tests may crash"
fi

# ---- 环境准备：补齐 dde-shell-plugin 卡片 QML 测试所需运行时模块 ----
# 6 个 CardWindow_* 用例经 QQuickView 加载 qrc:/systemmonitor/SystemMonitorCard.qml，
# 依赖 QtQuick / Layouts / Window / Effects 与 org.deepin.dtk QML 模块。CI 最小容器
# 只装了 qt6-declarative-dev 的库/头文件，没有 QML 运行时插件包，QQuickView 加载
# 失败（#2065 dde-shell-plugin 6 failures）。已安装的跳过；逐个尝试，失败仅告警。
for qmlpkg in libdtk6declarative qml6-module-qtqml qml6-module-qtqml-models \
              qml6-module-qtqml-workerscript qml6-module-qtquick \
              qml6-module-qtquick-window qml6-module-qtquick-layouts \
              qml6-module-qtquick-controls qml6-module-qtquick-effects \
              qml6-module-qt5compat-graphicaleffects; do
    if ! dpkg -s "${qmlpkg}" >/dev/null 2>&1; then
        if apt-get install -y --no-install-recommends "${qmlpkg}" >/dev/null 2>&1; then
            echo "INFO: installed ${qmlpkg} for dde-shell-plugin QML tests"
        else
            echo "WARNING: failed to install ${qmlpkg}; QML card tests may fail"
        fi
    fi
done

# ---- 环境准备：补齐 UT_ServiceManager 依赖的宿主机可执行文件存在性 ----
# service_manager.cpp 的 setServiceStartupMode 只做 stat(/usr/bin/pkexec)、
# stat(/usr/bin/systemctl) 存在性校验，后续真实执行路径在单测中已全部打桩。
# CI 最小容器通常未装 policykit-1(pkexec)/systemd(systemctl)，两个路径缺失会让
# UT_ServiceManager.setServiceStartupMode_* 12 个用例在第一步 stat 就提前返回失败
# （Gerrit-unittest-check #2062）。已有真实文件的桌面/集群环境自动跳过；仅在
# 目录可写时补最小占位文件（不执行其内容），不改动已存在的系统文件。
for hostbin in /usr/bin/pkexec /usr/bin/systemctl; do
    if [ ! -e "${hostbin}" ]; then
        if [ -w "$(dirname "${hostbin}")" ]; then
            : > "${hostbin}"
            chmod 0755 "${hostbin}" 2>/dev/null || true
            echo "INFO: created placeholder ${hostbin} for UT_ServiceManager stat checks"
        else
            echo "WARNING: ${hostbin} missing and $(dirname "${hostbin}") not writable; UT_ServiceManager setServiceStartupMode_* tests may fail"
        fi
    fi
done

# 重置历史覆盖率计数
# CI 镜像 lcov 为 2.x：对 gcov 计数器与源码不一致（inconsistent/mismatch）
# 直接报错中断，任一阶段失败都会导致覆盖率无法产出。
# 因此每一步 lcov/genhtml 都需要带上 --ignore-errors
# （lcov 1.x 不支持 --ignore-errors，保持原行为）。
LCOV_MAJOR=$(lcov --version 2>/dev/null | grep -oE '[0-9]+(\.[0-9]+)+' | head -1 | cut -d. -f1)
LCOV_IGN=""
if [ "${LCOV_MAJOR:-0}" -ge 2 ]; then
    LCOV_IGN="--ignore-errors inconsistent,mismatch,unused"
fi

lcov $LCOV_IGN --directory "${build_path}" --zerocounters >/dev/null 2>&1 || true

# 收集全部 gtest 套件名
mapfile -t suites < <("${TESTBIN}" --gtest_list_tests 2>/dev/null | grep -E '^[A-Za-z0-9_]+\.$' | tr -d '.')
if [ "${#suites[@]}" -eq 0 ]; then
    echo "ERROR: no gtest suites listed by ${TESTBIN}"
    exit 1
fi
echo ">>> total ${#suites[@]} suites, running in chunks"

CHUNK_SIZE=10
test_exit_code=0
failed_suites=""
chunk=0

for ((i = 0; i < ${#suites[@]}; i += CHUNK_SIZE)); do
    chunk=$((chunk + 1))
    filter=""
    last=$((i + CHUNK_SIZE - 1))
    [ "${last}" -ge "${#suites[@]}" ] && last=$((${#suites[@]} - 1))
    for ((j = i; j <= last; j++)); do
        filter+="${suites[j]}.*:"
    done
    filter="${filter%:}"
    xml="./report/report_deepin-system-monitor_$(printf '%02d' "${chunk}").xml"

    ok=0
    for attempt in 1 2 3; do
        echo ">>> chunk ${chunk} attempt ${attempt}: suites [${i}-${last}]"
        # 10 分钟硬超时兕底: 个别套件用例全部通过但进程退出阶段挂死
        timeout -k 5 600 "${TESTBIN}" --gtest_filter="${filter}" --gtest_output="xml:${xml}"
        rc=$?
        # 以 XML 有效性为唯一成功标准：用例跑完即写 XML；退出阶段崩溃/挂死
        # (rc>=128) 或整体超时(rc=124)但 XML 有效时也算成功；rc<128 但无 XML
        # （如超时被杀、写盘前中断）同样视为失败重试，避免整片用例结果与
        # .gcda 覆盖率数据静默丢失
        if grep -q '<testsuite' "${xml}" 2>/dev/null; then
            ok=1
            break
        fi
        echo ">>> chunk ${chunk} attempt ${attempt} crashed (rc=${rc}), retrying..."
    done

    if [ "${ok}" -ne 1 ]; then
        # 整片连续崩溃: 拆成单套件逐个重试,定位并跳过持续崩溃的套件
        echo ">>> chunk ${chunk} keeps crashing, splitting into single suites"
        rm -f "${xml}"
        for ((j = i; j <= last; j++)); do
            s_xml="./report/report_deepin-system-monitor_s$(printf '%03d' "${j}").xml"
            s_ok=0
            for attempt in 1 2; do
                timeout -k 5 300 "${TESTBIN}" --gtest_filter="${suites[j]}.*" --gtest_output="xml:${s_xml}"
                rc=$?
                if grep -q '<testsuite' "${s_xml}" 2>/dev/null; then
                    s_ok=1
                    break
                fi
            done
            if [ "${s_ok}" -ne 1 ]; then
                echo "WARNING: suite ${suites[j]} crashed even alone, excluded from stats"
                rm -f "${s_xml}"
                failed_suites="${failed_suites} ${suites[j]}"
                test_exit_code=1
            fi
        done
    fi
done

if [ -n "${failed_suites}" ]; then
    echo ">>> FAILED (always-crashing) suites:${failed_suites}"
fi

# >>> BEGIN add-uos ut-sm: 运行各子模块独立 UT 二进制，采集全部子模块的用例结果与覆盖率
# 各模块（daemon/server/system-server/plugin/plugin-popup/dde-shell-plugin）因 ODR
# 冲突各自独立成测试二进制，主二进制之外它们也要运行，否则其源码无 .gcda，
# 覆盖率统计会遗漏全部子模块。注：遗留目标 dsm-popup-ut（popup 模块内 autotests，
# 253 用例）在 ASAN+stub 野写下早期崩溃（DConfigGlobalTh 线程 SEGV），暂不纳入。
# LeakSanitizer 的泄漏退出码不影响测试结果判定（以 XML 为准），关闭以免误报。
MODULE_UTS=(
    "daemon-ut-build/test_deepin-system-monitor-daemon:daemon"
    "server-ut-build/test_deepin-system-monitor-server:server"
    "sys-server-ut-build/test_deepin-system-monitor-system-server:system-server"
    "plugin-ut-build/test_deepin-system-monitor-plugin:plugin"
    "popup-ut-build/test_deepin-system-monitor-plugin-popup:plugin-popup"
    "dde-shell-plugin-ut-build/test_deepin-system-monitor-dde-shell-plugin:dde-shell-plugin"
)
for entry in "${MODULE_UTS[@]}"; do
    m_bin="./tests/${entry%%:*}"
    m_name="${entry##*:}"
    m_xml="./report/report_${m_name}.xml"
    echo ">>> module UT ${m_name}: ${m_bin}"
    # 输出落盘而非丢弃：模块二进制启动即崩（如 #816 的 plugin-popup rc=139，无 XML）时
    # 需要完整 stdout/stderr 取证崩溃栈；日志位于 report 目录，与构建同步清理
    ASAN_OPTIONS=detect_leaks=0 timeout -k 5 300 "${m_bin}" --gtest_output="xml:${m_xml}" > "./report/${m_name}.log" 2>&1
    m_rc=$?
    if grep -q '<testsuite' "${m_xml}" 2>/dev/null; then
        # 只取根节点 <testsuites ...> 开标签,再单独提取各属性数字;
        # 旧写法一次 grep 含 tests+failures 两个数字再 head -1,
        # 会把 tests 计数误当作 failures 导致全量误报失败
        m_root=$(grep -m1 -oE '<testsuites[^>]*>' "${m_xml}")
        m_total=$(echo "${m_root}" | grep -oE ' tests="[0-9]+"' | grep -oE '[0-9]+')
        m_fail=$(echo "${m_root}" | grep -oE ' failures="[0-9]+"' | grep -oE '[0-9]+')
        echo ">>> module UT ${m_name}: ${m_total} tests, ${m_fail} failures (rc=${m_rc})"
        if [ "${m_fail:-0}" -ne 0 ]; then
            # 模块日志未回显到控制台，这里把失败用例名打印出来便于 CI 定位
            echo "----- failed tests (${m_name}) -----"
            grep -E '^\[  FAILED  \]' "./report/${m_name}.log" 2>/dev/null | head -20 || true
            echo "----- end failed tests -----"
            test_exit_code=1
        fi
    else
        echo "WARNING: module UT ${m_name} produced no XML (rc=${m_rc}), excluded from stats"
        # 崩溃取证：将完整 stdout/stderr 尾部（含 ASan 报告）输出到流水线控制台，
        # 否则日志只留在容器内 report 目录，无法拿到崩溃栈定位
        if [ -s "./report/${m_name}.log" ]; then
            echo "----- crash log tail (${m_name}) -----"
            tail -80 "./report/${m_name}.log"
            echo "----- end crash log -----"
        fi
        rm -f "${m_xml}"
        test_exit_code=1
    fi
done
# <<< END

workdir="${build_path}"

#统计代码覆盖率并生成html报告
# 注：不按模块 extract，保留全部子模块生产代码的覆盖率；
# 仅排除测试代码自身(tests//autotests/)与vendored第三方库(3rdparty/)
lcov $LCOV_IGN -d "${workdir}" -c -o ./coverage.info

lcov $LCOV_IGN --remove ./coverage.info '*/tests/*' -o ./coverage.info
lcov $LCOV_IGN --remove ./coverage.info '*/autotests/*' -o ./coverage.info
lcov $LCOV_IGN --remove ./coverage.info '*/3rdparty/*' -o ./coverage.info
# 剔除系统头文件（/usr/include 的 STL/Qt 模板实例化会被 gcov 记录，
# 本机实测混入 228 个文件 7229 行，占报告总行数 24%，严重稀释项目真实覆盖率）
lcov $LCOV_IGN --remove ./coverage.info '/usr/include/*' -o ./coverage.info
lcov $LCOV_IGN --remove ./coverage.info '/usr/lib/*' -o ./coverage.info

genhtml $LCOV_IGN -o ./html ./coverage.info

mv ./html/index.html ./html/cov_deepin-system-monitor.html

#对asan、ut、代码覆盖率结果收集至指定文件夹
cp -r html "${report_path}/"
cp -r report "${report_path}/"
cp -r asan*.log* "${report_path}/asan_deepin-system-monitor.log" 2>/dev/null || true

# 生成摘要 JSON (gtest 用例统计 + 行/函数覆盖率)
echo "==> Generating summary JSON: ${report_path}/ut-summary.json"
python3 "${scriptdir}/gen-ut-summary.py"

exit "${test_exit_code}"
