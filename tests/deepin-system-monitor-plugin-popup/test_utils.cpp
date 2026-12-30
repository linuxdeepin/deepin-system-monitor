// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// popup 模块 Utils 自由函数单元测试
// 被测文件：deepin-system-monitor-plugin-popup/common/utils.cpp
//
// 覆盖函数：
//   getDesktopfileMap / getStatusBarMaxWidth / startWithHanzi / getDesktopFileIcon /
//   getRenderSize / getProcessCmdline / getProcessEnvironmentVariable / getQrcPath /
//   fileExists / getFlatpakAppPath / getFlatpakAppIcon /
//   drawRing / drawLoadingRing / drawTooltipBackground / drawTooltipText /
//   removeChildren / removeLayoutChild / setFontSize

#include <gtest/gtest.h>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QPixmap>
#include <QString>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QWidget>

#include "common/utils.h"

#include <unistd.h>

// utils.h 未声明这两个自由函数（仅 utils.cpp 内定义、符号可见），测试侧补充声明
namespace Utils {
void removeChildren(QWidget *widget);
void removeLayoutChild(QLayout *layout, int index);
}  // namespace Utils

using namespace Utils;

namespace {

// 生成一个绘制目标 QImage + 配套 QPainter（RAII 由用例作用域管理）
struct PaintTarget {
    QImage image { 100, 100, QImage::Format_ARGB32_Premultiplied };
    QPainter painter { &image };
};

}  // namespace

// ═══════════════════ 纯查询类 ═══════════════════

TEST(PopupUtilsTest, GetDesktopfileMap_HasThreeWpsEntries)
{
    // Act
    const QMap<QString, QString> map = getDesktopfileMap();
    // Assert：wps 三个可执行文件的映射路径与 key 精确匹配
    ASSERT_EQ(map.size(), 3);
    EXPECT_EQ(map.value("/opt/kingsoft/wps-office/office6/wps"),
              QStringLiteral("/usr/share/applications/wps-office-wps.desktop"));
    EXPECT_EQ(map.value("/opt/kingsoft/wps-office/office6/wpp"),
              QStringLiteral("/usr/share/applications/wps-office-wpp.desktop"));
    EXPECT_EQ(map.value("/opt/kingsoft/wps-office/office6/et"),
              QStringLiteral("/usr/share/applications/wps-office-et.desktop"));
}

TEST(PopupUtilsTest, GetStatusBarMaxWidth_ReturnsFixed300)
{
    // Act + Assert：固定常量 300，重复调用稳定
    EXPECT_EQ(getStatusBarMaxWidth(), 300);
    EXPECT_EQ(getStatusBarMaxWidth(), 300);
}

TEST(PopupUtilsTest, StartWithHanzi_EmptyAndNonHanzi_ReturnsFalse)
{
    // Act + Assert：空串、拉丁字母、符号均返回 false
    EXPECT_FALSE(startWithHanzi(QString()));
    EXPECT_FALSE(startWithHanzi(QStringLiteral("abc")));
    EXPECT_FALSE(startWithHanzi(QStringLiteral("123")));
}

TEST(PopupUtilsTest, StartWithHanzi_HanziFirstChar_ReturnsTrue)
{
    // Act + Assert：首字符为汉字返回 true
    EXPECT_TRUE(startWithHanzi(QStringLiteral("中文")));
    EXPECT_TRUE(startWithHanzi(QStringLiteral("好")));
    // 非首字符为汉字时仍按首字符判定
    EXPECT_FALSE(startWithHanzi(QStringLiteral("a中文")));
}

TEST(PopupUtilsTest, GetRenderSize_SingleLine_HeightEqualsOneLineHeight)
{
    // Act
    const QSize oneLine = getRenderSize(12, QStringLiteral("hello"));
    const QSize twoLines = getRenderSize(12, QStringLiteral("hello\nworld"));
    // Assert：单行宽高为正；两行高度为单行两倍
    EXPECT_GT(oneLine.width(), 0);
    EXPECT_GT(oneLine.height(), 0);
    EXPECT_EQ(twoLines.height(), oneLine.height() * 2);
    EXPECT_GT(twoLines.width(), 0);
}

TEST(PopupUtilsTest, GetQrcPath_PrefixesImageResource)
{
    // Act + Assert：拼出 Qt 资源绝对路径
    EXPECT_EQ(getQrcPath(QStringLiteral("cpu.png")), QStringLiteral(":/image/cpu.png"));
    EXPECT_EQ(getQrcPath(QString()), QStringLiteral(":/image/"));
}

TEST(PopupUtilsTest, FileExists_FileDirAndMissing_Distinguishes)
{
    // Arrange
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString filePath = dir.path() + "/a.txt";
    QFile f(filePath);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.close();
    // Act + Assert：普通文件 true，目录 false，不存在 false
    EXPECT_TRUE(fileExists(filePath));
    EXPECT_FALSE(fileExists(dir.path()));
    EXPECT_FALSE(fileExists(dir.path() + "/missing.txt"));
}

// ═══════════════════ desktop 文件图标 ═══════════════════

TEST(PopupUtilsTest, GetDesktopFileIcon_IconWithSlashPath_UsesPathIcon)
{
    // Arrange：Icon= 为绝对路径（含 "/"），走路径图标分支；构造一个真实 png
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString iconPath = dir.path() + "/icon.png";
    {
        QImage img(16, 16, QImage::Format_ARGB32);
        img.fill(Qt::red);
        ASSERT_TRUE(img.save(iconPath));
    }
    const QString desktopPath = dir.path() + "/a.desktop";
    QFile f(desktopPath);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write(QStringLiteral("[Desktop Entry]\nIcon=%1\n").arg(iconPath).toUtf8());
    f.close();
    // Act
    const QPixmap pix = getDesktopFileIcon(desktopPath.toStdString(), 16);
    // Assert：成功取到图标像素，不崩溃
    EXPECT_FALSE(pix.isNull());
}

TEST(PopupUtilsTest, GetDesktopFileIcon_IconThemeName_ReturnsDefaultWhenThemeMissing)
{
    // Arrange：Icon= 为不存在的主题名 → 回退默认可执行文件图标
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString desktopPath = dir.path() + "/b.desktop";
    QFile f(desktopPath);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write(QStringLiteral("[Desktop Entry]\nIcon=ut-nonexistent-theme-icon\n").toUtf8());
    f.close();
    // Act
    const QPixmap pix = getDesktopFileIcon(desktopPath.toStdString(), 24);
    // Assert：回退到 QIcon::fromTheme 默认图标（主题缺失时两者尺寸一致，均为空/请求尺寸）
    const QPixmap expected = QIcon::fromTheme(QStringLiteral("application-x-executable")).pixmap(24, 24);
    EXPECT_EQ(pix.size(), expected.size());
}

TEST(PopupUtilsTest, GetDesktopFileIcon_NoIconLine_ReturnsDefaultPixmapSize)
{
    // Arrange：desktop 文件无 Icon= 行（foundIconLine 保持 false）
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString desktopPath = dir.path() + "/c.desktop";
    QFile f(desktopPath);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write(QStringLiteral("[Desktop Entry]\nName=NoIcon\n").toUtf8());
    f.close();
    // Act
    const QPixmap pix = getDesktopFileIcon(desktopPath.toStdString(), 32);
    // Assert：无 Icon= 行时使用默认可执行文件图标（与 fromTheme 默认图标一致）
    const QPixmap expected = QIcon::fromTheme(QStringLiteral("application-x-executable")).pixmap(32, 32);
    EXPECT_EQ(pix.size(), expected.size());
}

TEST(PopupUtilsTest, GetDesktopFileIcon_MissingFile_ReturnsDefaultPixmapWithoutHang)
{
    // Arrange：desktop 文件不存在（ifstream 打开失败）
    //  回归点：原实现 while (!in.eof()) 在 open 失败时 eofbit 恒为 false、getline 为
    //  no-op，会导致死循环；现改为 while (std::getline(in, line)) 正常退出并回退默认图标
    // Act
    const QPixmap pix = getDesktopFileIcon("/nonexistent/ut.desktop", 16);
    // Assert：返回默认可执行文件图标（与 fromTheme 默认图标尺寸一致）
    const QPixmap expected = QIcon::fromTheme(QStringLiteral("application-x-executable")).pixmap(16, 16);
    EXPECT_EQ(pix.size(), expected.size());
}

// ═══════════════════ /proc 查询 ═══════════════════

TEST(PopupUtilsTest, GetProcessCmdline_CurrentProcess_ReturnsNonEmpty)
{
    // Act：读取本进程 cmdline
    const QString cmd = getProcessCmdline(::getpid());
    // Assert：非空且不含 '\0' 残留（已被替换为空格）
    EXPECT_FALSE(cmd.isEmpty());
    EXPECT_FALSE(cmd.contains(QChar('\0')));
}

TEST(PopupUtilsTest, GetProcessCmdline_InvalidPid_ReturnsEmpty)
{
    // Act：不存在的 pid → ifstream 打开失败/读到空内容 → 返回空串
    const QString cmd = getProcessCmdline(-1);
    // Assert
    EXPECT_TRUE(cmd.isEmpty());
}

TEST(PopupUtilsTest, GetProcessEnvironmentVariable_MissingKeyOrPid_ReturnsEmpty)
{
    // Act + Assert：环境变量不存在 → 空串；非法 pid → 空串
    EXPECT_TRUE(getProcessEnvironmentVariable(::getpid(), QStringLiteral("DSM_UT_NO_SUCH_VAR_XYZ")).isEmpty());
    EXPECT_TRUE(getProcessEnvironmentVariable(-1, QStringLiteral("PATH")).isEmpty());
}

// ═══════════════════ flatpak 查询（不依赖 flatpak 安装） ═══════════════════

TEST(PopupUtilsTest, GetFlatpakAppPath_NotInstalledApp_ReturnsEmptyDir)
{
    // Act：flatpak 不存在或应用不存在 → 输出无 "Location:" → 返回空 QDir
    const QDir dir = getFlatpakAppPath(QStringLiteral("ut.nonexistent.App/x86_64/master"));
    // Assert：未命中 "Location:" 分节时返回默认构造的 QDir
    EXPECT_EQ(dir.path(), QDir().path());
}

TEST(PopupUtilsTest, GetFlatpakAppIcon_NotInstalledApp_ReturnsEmpty)
{
    // Act + Assert：同上路径下图标定位失败返回空串
    EXPECT_TRUE(getFlatpakAppIcon(QStringLiteral("ut.nonexistent.App/x86_64/master")).isEmpty());
}

// ═══════════════════ 绘制辅助 ═══════════════════

TEST(PopupUtilsTest, DrawRing_WithAngles_AppliesPenAndOpacity)
{
    // Arrange
    PaintTarget t;
    // Act
    drawRing(t.painter, 50, 50, 30, 6, 270, 45, QColor("#2CA7F8"), 0.8);
    // Assert：不崩溃且不透明度已写入 painter 状态
    EXPECT_DOUBLE_EQ(t.painter.opacity(), 0.8);
}

TEST(PopupUtilsTest, DrawLoadingRing_DrawsBackgroundAndForeground)
{
    // Arrange
    PaintTarget t;
    // Act：前景占比 0.5，最后绘制前景（opacity 取前景值）
    drawLoadingRing(t.painter, 50, 50, 30, 6, 300, 0, QColor("#2CA7F8"), 0.9,
                    QColor("#FFFFFF"), 0.2, 0.5);
    // Assert：前景 round cap 绘制后 opacity 为前景值
    EXPECT_DOUBLE_EQ(t.painter.opacity(), 0.9);
}

TEST(PopupUtilsTest, DrawTooltipBackground_FillsRoundedRectWithPen)
{
    // Arrange
    PaintTarget t;
    // Act
    drawTooltipBackground(t.painter, QRect(0, 0, 100, 40), 0.4);
    // Assert：不崩溃，画笔颜色为描边色
    EXPECT_EQ(t.painter.pen().color().name(), QStringLiteral("#000000"));
}

TEST(PopupUtilsTest, DrawTooltipText_SetsFontSizeAndDrawsCenteredText)
{
    // Arrange
    PaintTarget t;
    // Act
    drawTooltipText(t.painter, QStringLiteral("tip"), QStringLiteral("#FFFFFF"), 14,
                    QRectF(0, 0, 100, 40));
    // Assert：字号被设置为 14、opacity 复位为 1
    EXPECT_DOUBLE_EQ(t.painter.font().pointSizeF(), 14.0);
    EXPECT_DOUBLE_EQ(t.painter.opacity(), 1.0);
}

TEST(PopupUtilsTest, SetFontSize_UpdatesPainterFont)
{
    // Arrange
    PaintTarget t;
    // Act
    setFontSize(t.painter, 18);
    // Assert
    EXPECT_DOUBLE_EQ(t.painter.font().pointSizeF(), 18.0);
}

// ═══════════════════ 布局/控件辅助 ═══════════════════

TEST(PopupUtilsTest, RemoveChildren_DeletesAllChildWidgets)
{
    // Arrange
    QWidget parent;
    new QLabel(&parent);
    new QLabel(&parent);
    ASSERT_EQ(parent.children().size(), 2);
    // Act
    removeChildren(&parent);
    // Assert：全部子对象被删除，children 清空
    EXPECT_EQ(parent.children().size(), 0);
}

TEST(PopupUtilsTest, RemoveLayoutChild_ValidIndex_DetachesAndHidesWidget)
{
    // Arrange
    QWidget holder;
    auto *layout = new QVBoxLayout(&holder);
    auto *w1 = new QLabel(QStringLiteral("1"), &holder);
    auto *w2 = new QLabel(QStringLiteral("2"), &holder);
    layout->addWidget(w1);
    layout->addWidget(w2);
    w1->show();
    // Act
    removeLayoutChild(layout, 0);
    // Assert：第 0 项被移出布局且 widget 脱离父对象、隐藏
    EXPECT_EQ(layout->count(), 1);
    EXPECT_EQ(layout->itemAt(0)->widget(), w2);
    EXPECT_EQ(w1->parent(), nullptr);
    EXPECT_TRUE(w1->isHidden());
    delete w1;
}

TEST(PopupUtilsTest, RemoveLayoutChild_IndexWithoutWidget_NoOp)
{
    // Arrange
    QWidget holder;
    auto *layout = new QVBoxLayout(&holder);
    layout->addWidget(new QLabel(QStringLiteral("1"), &holder));
    QWidget holder2;
    auto *emptyLayout = new QVBoxLayout(&holder2);
    // Act：空布局越界索引 + 带 spacer 的项（无 widget）
    removeLayoutChild(emptyLayout, 0);
    layout->addItem(new QSpacerItem(10, 10));
    removeLayoutChild(layout, 1);
    // Assert：无崩溃，项数不变
    EXPECT_EQ(emptyLayout->count(), 0);
    EXPECT_EQ(layout->count(), 2);
}
