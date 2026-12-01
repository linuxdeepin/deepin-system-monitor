# SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later
#
# 单元测试构建 + 覆盖率报告生成脚本
# 用法：从 tests/ 目录执行 bash cmake-lcov-test.sh

utdir=build-ut
rm -rf $utdir
rm -rf ../$utdir
mkdir -p ../$utdir
cd ../$utdir

# NOTE: 必须 -DDOTEST=ON 才会编译 tests/ 子目录（顶层 CMakeLists option(DOTEST) 默认 OFF）
cmake -DCMAKE_BUILD_TYPE=Debug -DDOTEST=ON ..
make -j16

workdir=$(pwd)

# 清理上次遗留的 .gcda 计数文件，避免二进制重编后 libgcov "different checksum" 报错污染覆盖率
find . -name "*.gcda" -delete

# 运行测试（offscreen 平台避免无显示环境下的 GUI 崩溃）；生成 JUnit XML 报告
QT_QPA_PLATFORM=offscreen ./tests/deepin-system-monitor-test --gtest_output=xml:./report/report.xml

mkdir -p report
# 采集 gcov 覆盖率数据
# CI 镜像 lcov 为 2.x：对 gcov 计数器与源码不一致（inconsistent/mismatch）
# 直接报错中断，任一阶段失败都会导致覆盖率无法产出。
# 因此每一步 lcov/genhtml 都需要带上 --ignore-errors
# （lcov 1.x 不支持 --ignore-errors，保持原行为）。
LCOV_MAJOR=$(lcov --version 2>/dev/null | grep -oE '[0-9]+(\.[0-9]+)+' | head -1 | cut -d. -f1)
LCOV_IGN=""
if [ "${LCOV_MAJOR:-0}" -ge 2 ]; then
    LCOV_IGN="--ignore-errors inconsistent,mismatch,unused"
fi

lcov $LCOV_IGN -d $workdir -c -o ./report/coverage.info
# 仅保留主程序源码覆盖率，剔除测试代码与三方库
lcov $LCOV_IGN --extract ./report/coverage.info '*/deepin-system-monitor-main/*' -o ./report/coverage.info
lcov $LCOV_IGN --remove ./report/coverage.info '*/tests/*' '*/3rdparty/*' -o ./report/coverage.info

# 生成 HTML 报告
genhtml $LCOV_IGN -o ./report ./report/coverage.info

# 打印总体覆盖率摘要
lcov $LCOV_IGN --summary ./report/coverage.info 2>&1 | grep -E "lines|functions"

exit 0
