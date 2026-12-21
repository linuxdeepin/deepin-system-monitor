// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "shot_hook.h"

#include <DButtonBox>
#include <DMainWindow>
#include <DStackedWidget>
#include <DTitlebar>

#include <QAbstractItemModel>
#include <QAbstractScrollArea>
#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QHoverEvent>
#include <QCursor>
#include <QMenu>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
#include <QTranslator>
#include <QWidget>
#include <QtDebug>

#include <QAbstractItemView>
#include <QAction>
#include <QDialog>
#include <cstdio>
#include <QDebug>

DWIDGET_USE_NAMESPACE

namespace ShotHook {
namespace {

// 本应用的日志规则是 *.warning=false，默认 category 的 qWarning 会被 DTK 吞掉，
// 钩子日志直接写 stderr（临时对象析构时输出，一条语句一行）
class ShotLogger
{
public:
    ShotLogger() : m_dbg(&m_text) {}
    ~ShotLogger()
    {
        fprintf(stderr, "%s\n", qPrintable(m_text));
        fflush(stderr);
    }
    template <typename T>
    ShotLogger &operator<<(const T &v)
    {
        m_dbg << v << " ";
        return *this;
    }

private:
    QString m_text;
    QDebug m_dbg;
};

#define SHOTLOG ShotLogger()

struct Step {
    QString tab;    // 顶部 tab：proc / perf / service / account（或序号）
    QString cat;    // 页内子筛选按钮：序号或显示名（如进程页的 应用/我的进程/所有进程）
    QString out;    // 输出文件
};

int envInt(const char *key, int defVal)
{
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(key, &ok);
    return ok ? v : defVal;
}

QString slugify(const QString &text)
{
    QString out;
    for (const QChar &ch : text) {
        out.append(ch.isLetterOrNumber() ? ch : QChar('_'));
    }
    return out.isEmpty() ? QStringLiteral("item") : out;
}

class Runner : public QObject
{
public:
    explicit Runner(QWidget *win)
        : QObject(win)
        , m_win(win)
    {
        m_buttonBox = win->findChild<DButtonBox *>(QStringLiteral("SwitchFuncTabBtnGrp"));
        m_pages = win->findChild<DStackedWidget *>(QString(), Qt::FindDirectChildrenOnly);

        m_settleMs = envInt("DM_SHOT_SETTLE_MS", 900);
        m_readyTimeoutMs = envInt("DM_SHOT_READY_TIMEOUT_MS", 30000);
        m_stepTimeoutMs = envInt("DM_SHOT_STEP_TIMEOUT_MS", 15000);
        m_keep = qgetenv("DM_SHOT_KEEP") == QByteArray("1");
        m_scroll = qEnvironmentVariable("DM_SHOT_SCROLL");
        m_row = qEnvironmentVariable("DM_SHOT_ROW");
        m_rowsAll = qEnvironmentVariable("DM_SHOT_ROWS") == QLatin1String("all");
        m_hover = qEnvironmentVariable("DM_SHOT_HOVER");
        m_tooltip = qEnvironmentVariable("DM_SHOT_TOOLTIP");
        m_context = qEnvironmentVariable("DM_SHOT_CONTEXT");
        m_click = qEnvironmentVariable("DM_SHOT_CLICK");
        m_grabScreen = qEnvironmentVariable("DM_SHOT_GRAB") == QLatin1String("screen");
        m_margin = envInt("DM_SHOT_MARGIN", 0);
        m_popup = qEnvironmentVariable("DM_SHOT_POPUP");
        m_dialog = qEnvironmentVariable("DM_SHOT_DIALOG");
        m_dialogCat = qEnvironmentVariable("DM_SHOT_CAT");   // 对话框分组：all / 序号 / 名称
        m_perfDetail = qEnvironmentVariable("DM_SHOT_PERF_DETAIL");   // 性能监控页子页面：cpu|memory|network|disk
        m_elapsed.start();
    }

    void start()
    {
        applySize();
        SHOTLOG << "[shot] armed, single:" << qEnvironmentVariable("DM_SHOT")
                   << "dir:" << qEnvironmentVariable("DM_SHOT_DIR")
                   << "settle(ms):" << m_settleMs;
        waitReady();
    }

private:
    // ── 环境变量 → 抓图步骤 ────────────────────────────────────────────
    void buildSteps()
    {
        m_steps.clear();

        const QString single = qEnvironmentVariable("DM_SHOT");
        const QString tab = qEnvironmentVariable("DM_SHOT_TAB").isEmpty()
                            ? QStringLiteral("proc")
                            : qEnvironmentVariable("DM_SHOT_TAB");

        if (!single.isEmpty()) {
            m_steps << Step{tab, qEnvironmentVariable("DM_SHOT_CAT"), single};
            return;
        }

        const QString dir = qEnvironmentVariable("DM_SHOT_DIR");
        if (dir.isEmpty()) {
            return;
        }
        QDir().mkpath(dir);
        // 批量：顶部 tab 各一张（顺序与工具栏按钮一致）
        const QStringList tabs = {QStringLiteral("proc"), QStringLiteral("perf"),
                                  QStringLiteral("service"), QStringLiteral("account")};
        int seq = 0;
        for (const QString &name : tabs) {
            const QString out = QDir(dir).filePath(
                QStringLiteral("%1-%2.png").arg(seq, 2, 10, QChar('0')).arg(name));
            m_steps << Step{name, qEnvironmentVariable("DM_SHOT_CAT"), out};
            ++seq;
        }
    }

    void applySize()
    {
        const QString size = qEnvironmentVariable("DM_SHOT_SIZE");
        if (size.isEmpty()) {
            return;
        }
        const QStringList wh = size.split(QLatin1Char('x'), Qt::SkipEmptyParts);
        if (wh.size() != 2) {
            SHOTLOG << "[shot] bad DM_SHOT_SIZE:" << size;
            return;
        }
        m_win->resize(wh.at(0).toInt(), wh.at(1).toInt());
    }

    // ── 等设备信息加载完成（分类列表填充 + 已切到设备页）─────────────────
    bool isReady() const
    {
        if (!m_win->isVisible()) {
            return false;
        }
        // 进程/服务表异步填充：等到可见表格有行数再抓，避免抓到空表
        const QList<QAbstractItemView *> views = m_win->findChildren<QAbstractItemView *>();
        for (QAbstractItemView *view : views) {
            if (view->isVisible() && view->model() && view->model()->rowCount() > 0) {
                return true;
            }
        }
        return false;
    }

    void waitReady()
    {
        if (!isReady() && m_elapsed.elapsed() <= m_readyTimeoutMs) {
            QTimer::singleShot(200, this, &Runner::waitReady);
            return;
        }
        if (isReady()) {
            SHOTLOG << "[shot] ready after" << m_elapsed.elapsed() << "ms";
        } else {
            SHOTLOG << "[shot] ready timeout after" << m_elapsed.elapsed() << "ms, shooting anyway";
        }
        buildSteps();
        if (m_steps.isEmpty()) {
            SHOTLOG << "[shot] nothing to shoot, abort";
            finish();
            return;
        }
        QTimer::singleShot(300, this, &Runner::nextStep);
    }

    // ── 抓图主流程 ───────────────────────────────────────────────────
    // 一个 step = 一次菜单/分类切换；开启 DM_SHOT_ROWS=all 时再按表格行展开成多张
    void nextStep()
    {
        if (m_index >= m_steps.size()) {
            finish();
            return;
        }
        const Step &s = m_steps.at(m_index);
        applyTab(s.tab);
        applySubButton(s.cat);
        m_stepElapsed.start();
        m_rowsResolved = false;
        m_rows.clear();
        m_rowIdx = 0;
        waitStepReady();
    }

    // 当前可见页的表格有数据了吗（进程/服务页都是异步填表）
    bool currentPageHasRows() const
    {
        const QList<QAbstractItemView *> views = m_win->findChildren<QAbstractItemView *>();
        for (QAbstractItemView *v : views) {
            if (v->isVisible() && v->model() && v->model()->rowCount() > 0) {
                return true;
            }
        }
        return false;
    }

    void waitStepReady()
    {
        if (currentPageHasRows() || m_stepElapsed.elapsed() > m_stepTimeoutMs) {
            if (!currentPageHasRows()) {
                SHOTLOG << "[shot] step ready timeout, shooting anyway";
            } else {
                SHOTLOG << "[shot] step ready after" << m_stepElapsed.elapsed() << "ms";
            }
            scheduleShot();
            return;
        }
        QTimer::singleShot(150, this, &Runner::waitStepReady);
    }

    void scheduleShot()
    {
        if (!m_dialog.isEmpty()) {
            // 对话框是 exec() 模态：先排"抓对话框 + 关掉"的定时器（在嵌套循环里触发），再阻塞调用
            QTimer::singleShot(m_settleMs * 2, this, &Runner::grabDialogAndClose);   // 对话框建控件比页面慢
            QTimer::singleShot(m_settleMs / 4, this, &Runner::invokeDialog);
            return;
        }
        if (!m_popup.isEmpty()) {
            QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::applyPopup);
        }
        // 顺序有讲究：先选表格行（详情会跟着换），再展开"更多"（撑高），
        // 再注入悬停/气泡，最后滚动并抓图
        QTimer::singleShot(m_settleMs / 5, this, &Runner::applyPerfDetail);
        QTimer::singleShot(m_settleMs / 4, this, &Runner::applyClick);
        QTimer::singleShot(m_settleMs / 4 + 100, this, &Runner::applyRowForCurrentShot);
        QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::applyHoverAndTooltip);
        QTimer::singleShot(m_settleMs / 2, this, &Runner::applyContextMenu);
        if (!m_context.isEmpty()) {
            // 右键菜单是 QMenu::exec() 的嵌套循环：到点先把它关掉让 exec 返回，
            // applyContextMenu 再把菜单 popup() 出来（非阻塞），抓图时它才是可见的
            QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::closeMenus);
        }
        QTimer::singleShot(m_settleMs, this, &Runner::grabAndAdvance);
    }

    // 本 step 要抓的行清单：DM_SHOT_ROWS=all 取全部行，否则取 DM_SHOT_ROW 指定的单行
    void resolveRows()
    {
        if (m_rowsResolved) {
            return;
        }
        m_rowsResolved = true;

        QAbstractItemView *view = nullptr;
        int rows = 0;
        if (!findTable(&view, &rows)) {
            if (m_rowsAll || !m_row.isEmpty()) {
                SHOTLOG << "[shot] no visible device table on this page, row hook ignored";
            }
            return;
        }
        if (m_rowsAll) {
            for (int r = 0; r < rows; ++r) {
                m_rows << r;
            }
            SHOTLOG << "[shot] rows=all," << rows << "row(s) on this page";
            return;
        }
        if (m_row.isEmpty()) {
            return;
        }
        bool ok = false;
        const int row = m_row.startsWith(QLatin1String("last")) ? rows - 1 : m_row.toInt(&ok);
        if (!ok && !m_row.startsWith(QLatin1String("last"))) {
            SHOTLOG << "[shot] bad DM_SHOT_ROW:" << m_row;
            return;
        }
        if (row < 0 || row >= rows) {
            SHOTLOG << "[shot] row out of range:" << row << "rows:" << rows;
            return;
        }
        m_rows << row;
    }

    bool findTable(QAbstractItemView **view, int *rows)
    {
        const QList<QAbstractItemView *> views = m_win->findChildren<QAbstractItemView *>();
        for (QAbstractItemView *v : views) {
            if (v->isVisible() && v->model() && v->model()->rowCount() > 0) {
                *view = v;
                *rows = v->model()->rowCount();
                return true;
            }
        }
        return false;
    }

    void applyRowForCurrentShot()
    {
        resolveRows();
        if (m_rowIdx >= m_rows.size()) {
            return;   // 没开行钩子 / 本页没有表格
        }
        const int row = m_rows.at(m_rowIdx);
        QAbstractItemView *view = nullptr;
        int rows = 0;
        if (!findTable(&view, &rows) || row >= rows) {
            return;
        }
        // 选中行：进程/服务表用 currentIndex + selection，够截图看高亮
        const QModelIndex idx = view->model()->index(row, 0);
        view->setCurrentIndex(idx);
        view->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        view->scrollTo(idx);
        SHOTLOG << "[shot] row" << row << "of" << rows;
    }

    QString currentShotPath() const
    {
        const Step &s = m_steps.at(m_index);
        if (m_rows.size() <= 1) {
            return s.out;
        }
        QString base = s.out;
        if (base.endsWith(QLatin1String(".png"))) {
            base.chop(4);
        }
        return QStringLiteral("%1-r%2.png").arg(base).arg(m_rows.at(m_rowIdx), 2, 10, QChar('0'));
    }

    void grabAndAdvance()
    {
        applyScroll();   // 布局在展开后可能重算过滚动范围，抓图前再滚一次（幂等）
        const QString path = currentShotPath();
        QPixmap pix = m_grabScreen ? grabScreen() : QPixmap();
        if (pix.isNull()) {
            pix = m_win->grab();   // 控件抓图：offscreen 可用，但没有窗口装饰/阴影
        }
        if (pix.isNull()) {
            SHOTLOG << "[shot] grab failed:" << path;
        } else {
            paintOverlays(pix);   // 气泡/右键菜单是独立顶层窗口，屏幕里抓不到就贴回来
            if (!pix.save(path)) {
                SHOTLOG << "[shot] save failed:" << path;
            } else {
                ++m_shots;
                SHOTLOG << "[shot] saved" << path << pix.width() << "x" << pix.height();
            }
        }
        closePopups();   // 右键菜单是 exec() 的嵌套循环，不关掉进程退不出去
        if (m_rowIdx + 1 < m_rows.size()) {
            ++m_rowIdx;       // 同一页的下一行
            scheduleShot();
            return;
        }
        ++m_index;
        nextStep();
    }

    void finish()
    {
        SHOTLOG << "[shot] done," << m_shots << "shot(s)";
        if (!m_keep) {
            QCoreApplication::quit();
        }
    }

    // ── 菜单/分类切换（走真实点击链路，保证界面真切过去）────────────────
    // DM_SHOT_TAB=proc|perf|service|account（或 0/1/2/3）：点工具栏 tab（DButtonBoxButton::click）
    void applyTab(const QString &tab)
    {
        if (m_buttonBox == nullptr || tab.isEmpty()) {
            return;
        }
        static const QStringList names = {QStringLiteral("proc"), QStringLiteral("perf"),
                                          QStringLiteral("service"), QStringLiteral("account")};
        bool ok = false;
        int id = names.indexOf(tab);
        if (id < 0) {
            id = tab.toInt(&ok);
        }
        if (id < 0) {
            SHOTLOG << "[shot] unknown tab:" << tab;
            return;
        }
        const QList<QAbstractButton *> buttons = m_buttonBox->buttonList();
        if (id >= buttons.size()) {
            SHOTLOG << "[shot] tab out of range:" << tab << "buttons:" << buttons.size();
            return;
        }
        if (!buttons.at(id)->isEnabled() || !buttons.at(id)->isVisible()) {
            SHOTLOG << "[shot] tab not selectable:" << tab;
            return;
        }
        buttons.at(id)->click();
    }

    // DM_SHOT_CAT=<序号|按钮名>：点当前页里的子筛选按钮（如进程页的 应用/我的进程/所有进程）
    void applySubButton(const QString &cat)
    {
        if (cat.isEmpty()) {
            return;
        }
        const QList<DButtonBox *> boxes = m_win->findChildren<DButtonBox *>();
        for (DButtonBox *box : boxes) {
            if (box == m_buttonBox || !box->isVisible()) {
                continue;   // 跳过工具栏本身和隐藏页
            }
            const QList<QAbstractButton *> buttons = box->buttonList();
            bool ok = false;
            const int wanted = cat.toInt(&ok);
            for (int i = 0; i < buttons.size(); ++i) {
                QAbstractButton *b = buttons.at(i);
                const bool hit = ok ? (i == wanted)
                                    : (b->text().contains(cat, Qt::CaseInsensitive)
                                       || b->objectName().contains(cat, Qt::CaseInsensitive));
                if (hit && b->isVisible() && b->isEnabled()) {
                    b->click();
                    SHOTLOG << "[shot] sub button" << cat << "->" << b->objectName();
                    return;
                }
            }
        }
        SHOTLOG << "[shot] sub button not found:" << cat;
    }

    // DM_SHOT_POPUP=menu|view：把标题栏 ☰ 菜单 popup() 出来（非阻塞，抓图时贴回）
    void applyPopup()
    {
        auto *mw = qobject_cast<DMainWindow *>(m_win);
        QMenu *menu = (mw && mw->titlebar()) ? mw->titlebar()->menu() : nullptr;
        if (menu == nullptr) {
            SHOTLOG << "[shot] titlebar menu not found, DM_SHOT_POPUP ignored";
            return;
        }
        const QPoint pos = m_win->mapToGlobal(QPoint(m_win->width() - 80, 34));
        menu->popup(pos);
        SHOTLOG << "[shot] popup menu" << menu->actions().size() << "action(s)";
        if (m_popup == QLatin1String("view")) {
            // 再展开 View 子菜单（Expand/Compact 两项），位置贴着父菜单右侧
            for (QAction *a : menu->actions()) {
                if (a->menu() != nullptr) {
                    QMenu *sub = a->menu();
                    sub->popup(pos + QPoint(menu->width() + 4, 0));
                    SHOTLOG << "[shot] popup submenu" << sub->actions().size() << "action(s)";
                    return;
                }
            }
        }
    }

    // DM_SHOT_DIALOG=settings：调应用自己的 popupSettingsDialog（exec 模态），抓对话框后关掉
    void invokeDialog()
    {
        QMetaObject::invokeMethod(m_win, "popupSettingsDialog", Qt::DirectConnection);
        SHOTLOG << "[shot] dialog closed (exec returned)";
        ++m_index;
        nextStep();
    }

    QWidget *visibleDialog() const
    {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w != m_win && w->isVisible() && w->windowFlags().testFlag(Qt::Dialog)) {
                return w;
            }
        }
        return nullptr;
    }

    // 对话框左侧"分组"列表：第一个可见且有行数的 item view
    QAbstractItemView *dialogGroupList(QWidget *dlg) const
    {
        if (dlg == nullptr) {
            return nullptr;
        }
        const QList<QAbstractItemView *> views = dlg->findChildren<QAbstractItemView *>();
        for (QAbstractItemView *v : views) {
            if (v->isVisible() && v->model() && v->model()->rowCount() > 0) {
                return v;
            }
        }
        return nullptr;
    }

    void clickDialogGroup(int row)
    {
        QWidget *dlg = visibleDialog();
        QAbstractItemView *v = dialogGroupList(dlg);
        if (v == nullptr || row < 0 || row >= v->model()->rowCount()) {
            return;
        }
        const QModelIndex idx = v->model()->index(row, 0);
        const QString name = idx.data(Qt::DisplayRole).toString();
        v->setCurrentIndex(idx);
        // clicked() 是信号，信号也在元对象里，直接 invoke 等价于用户点了一下
        QMetaObject::invokeMethod(v, "clicked", Qt::DirectConnection, Q_ARG(QModelIndex, idx));
        SHOTLOG << "[shot] dialog group" << row << name;
    }

    bool saveDialogShot(const QString &path)
    {
        QWidget *dlg = visibleDialog();
        if (dlg == nullptr) {
            SHOTLOG << "[shot] no visible dialog, nothing saved";
            return false;
        }
        const QPixmap pix = dlg->grab();
        if (pix.isNull() || !pix.save(path)) {
            SHOTLOG << "[shot] dialog grab/save failed:" << path;
            return false;
        }
        ++m_shots;
        SHOTLOG << "[shot] saved dialog" << path << pix.width() << "x" << pix.height();
        return true;
    }

    // 对话框首张 + 按 DM_SHOT_CAT（all / 序号 / 名称）逐个分组各抓一张
    void grabDialogAndClose()
    {
        QWidget *dlg = visibleDialog();
        if (dlg == nullptr) {
            SHOTLOG << "[shot] no visible dialog, nothing saved";
            return;
        }
        QString base = currentShotPath();
        if (base.endsWith(QLatin1String(".png"))) {
            base.chop(4);
        }
        saveDialogShot(base + QStringLiteral(".png"));

        // 解析要抓的分组
        QAbstractItemView *list = dialogGroupList(dlg);
        const int groups = (list != nullptr) ? list->model()->rowCount() : 0;
        if (groups > 0 && !m_dialogCat.isEmpty()) {
            QStringList rows;
            if (m_dialogCat == QLatin1String("all")) {
                for (int r = 0; r < groups; ++r) {
                    rows << QString::number(r);
                }
            } else {
                bool ok = false;
                const int n = m_dialogCat.toInt(&ok);
                if (ok) {
                    rows << QString::number(n);
                } else {
                    for (int r = 0; r < groups; ++r) {
                        if (list->model()->index(r, 0).data(Qt::DisplayRole).toString() == m_dialogCat) {
                            rows << QString::number(r);
                            break;
                        }
                    }
                }
            }
            m_dialogRows = rows;
            m_dialogBase = base;
            m_dialogRowIdx = 0;
            grabNextDialogGroup();
            return;
        }
        dlg->close();   // 让 exec() 返回
    }

    void grabNextDialogGroup()
    {
        if (m_dialogRowIdx >= m_dialogRows.size()) {
            if (QWidget *dlg = visibleDialog()) {
                dlg->close();
            }
            return;
        }
        const int row = m_dialogRows.at(m_dialogRowIdx).toInt();
        clickDialogGroup(row);
        QTimer::singleShot(m_settleMs / 2, this, [this, row]() {
            QWidget *dlg = visibleDialog();
            QAbstractItemView *v = dialogGroupList(dlg);
            const QString name = (v != nullptr && row < v->model()->rowCount())
                                     ? v->model()->index(row, 0).data(Qt::DisplayRole).toString()
                                     : QString::number(row);
            const QString path = QStringLiteral("%1-g%2-%3.png")
                                     .arg(m_dialogBase)
                                     .arg(row, 2, 10, QChar('0'))
                                     .arg(slugify(name));
            saveDialogShot(path);
            ++m_dialogRowIdx;
            grabNextDialogGroup();
        });
    }

    // DM_SHOT_SCROLL=<像素|bottom>：把右侧滚动区滚到指定位置
    void applyScroll()
    {
        if (m_scroll.isEmpty()) {
            return;
        }
        // 注意：DTK 的 DScrollArea 直接继承 QAbstractScrollArea（不是 QScrollArea），
        // 所以必须按 QAbstractScrollArea 找，否则右侧滚动区根本抓不到
        const QList<QAbstractScrollArea *> areas = m_win->findChildren<QAbstractScrollArea *>();
        for (QAbstractScrollArea *area : areas) {
            if (!area->isVisible()) {
                continue;   // 隐藏页（overview/single/multi 同时存在，只有一个可见）
            }
            QScrollBar *bar = area->verticalScrollBar();
            if (bar == nullptr || bar->maximum() <= 0) {
                continue;
            }
            bar->setValue(m_scroll.startsWith(QLatin1String("bottom"))
                          ? bar->maximum() : qMin(m_scroll.toInt(), bar->maximum()));
            SHOTLOG << "[shot] scroll" << m_scroll << area->metaObject()->className()
                       << "->" << bar->value() << "/" << bar->maximum();
        }
    }

    // DM_SHOT_PERF_DETAIL=cpu|memory|network|disk：直接切换性能监控页的右侧详情子页面
    void applyPerfDetail()
    {
        if (m_perfDetail.isEmpty()) {
            return;
        }
        static const QHash<QString, QString> mapping = {
            {QStringLiteral("cpu"), QStringLiteral("MSG_CPU")},
            {QStringLiteral("memory"), QStringLiteral("MSG_MEM")},
            {QStringLiteral("network"), QStringLiteral("MSG_NET")},
            {QStringLiteral("disk"), QStringLiteral("MSG_DISK")},
        };
        const QString code = mapping.value(m_perfDetail.toLower());
        if (code.isEmpty()) {
            SHOTLOG << "[shot] bad DM_SHOT_PERF_DETAIL:" << m_perfDetail;
            return;
        }
        // 在性能监控页中找到 DetailViewStackedWidget 并直接调用 DBus 消息切换方法
        const QList<QWidget *> stacks = m_win->findChildren<QWidget *>();
        for (QWidget *w : stacks) {
            if (w->isVisible() && w->metaObject()->className() == QByteArray("DetailViewStackedWidget")) {
                QMetaObject::invokeMethod(w, "onDbusSendMsgChangeDetailInfoWidget",
                                          Qt::DirectConnection, Q_ARG(QString, code));
                SHOTLOG << "[shot] perf detail" << m_perfDetail << "->" << code;
                return;
            }
        }
        SHOTLOG << "[shot] DetailViewStackedWidget not found for perf detail switch";
    }

    // DM_SHOT_CLICK=x,y: simulate left-click at window coordinates (e.g. monitor items)
    void applyClick()
    {
        if (m_click.isEmpty()) {
            return;
        }
        const QStringList xy = m_click.split(QLatin1Char(','));
        if (xy.size() != 2) {
            SHOTLOG << "[shot] bad DM_SHOT_CLICK:" << m_click;
            return;
        }
        const QPoint winPos(xy.at(0).toInt(), xy.at(1).toInt());
        QWidget *target = m_win->childAt(winPos);
        if (target == nullptr) {
            target = m_win;
        }
        const QPoint local = target->mapFrom(m_win, winPos);
        const QPointF localF(local);
        QMouseEvent press(QEvent::MouseButtonPress, localF, target->mapToGlobal(local),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, localF, target->mapToGlobal(local),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &release);
        SHOTLOG << "[shot] click" << winPos << "->" << target->metaObject()->className();
    }

    // DM_SHOT_HOVER=x,y / DM_SHOT_TOOLTIP=x,y：向坐标处的控件注入悬停（+ 气泡）
    // 悬停态（列表项/按钮/表格行高亮）是控件自己画的，抓得到；
    // 气泡提示是独立顶层窗口（Qt::ToolTip），grab() 抓不到，抓完由 paintTooltips() 贴回。
    void applyHoverAndTooltip()
    {
        if (m_hover.isEmpty() && m_tooltip.isEmpty()) {
            return;
        }
        const QString spec = m_tooltip.isEmpty() ? m_hover : m_tooltip;
        const QStringList xy = spec.split(QLatin1Char(','));
        if (xy.size() != 2) {
            SHOTLOG << "[shot] bad hover/tooltip coord:" << spec;
            return;
        }
        const QPoint winPos(xy.at(0).toInt(), xy.at(1).toInt());
        QWidget *target = m_win->childAt(winPos);
        if (target == nullptr) {
            target = m_win;
        }
        const QPoint local = target->mapFrom(m_win, winPos);
        const QPointF localF(local);

        QHoverEvent hover(QEvent::HoverMove, localF, localF, QPointF(-1, -1));
        QCoreApplication::sendEvent(target, &hover);
        QMouseEvent move(QEvent::MouseMove, localF, target->mapToGlobal(local), Qt::NoButton,
                         Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &move);

        if (!m_tooltip.isEmpty()) {
            // 直接投递 ToolTip 帮助事件：控件（如 DListView/QAbstractItemView）会
            // 立刻 QToolTip::showText，不必等鼠标停留计时器
            QHelpEvent help(QEvent::ToolTip, local, target->mapToGlobal(local));
            QCoreApplication::sendEvent(target, &help);
        }
        SHOTLOG << "[shot] hover" << winPos << "->" << target->metaObject()->className()
                   << "local" << local << (m_tooltip.isEmpty() ? "" : "(+tooltip)");
    }

    // 整屏抓（含窗口装饰/合成器阴影）：需要真实 X server（xvfb + WM）
    QPixmap grabScreen() const
    {
        QScreen *screen = m_win->screen();
        if (screen == nullptr) {
            return QPixmap();
        }
        const QRect frame = m_win->frameGeometry();
        const QPixmap pix = screen->grabWindow(0, frame.x() - m_margin, frame.y() - m_margin,
                                              frame.width() + 2 * m_margin,
                                              frame.height() + 2 * m_margin);
        if (pix.isNull()) {
            SHOTLOG << "[shot] screen grab failed (需要 xcb/dxcb 平台，offscreen 没有屏幕)";
        }
        return pix;
    }

    // 把可见的气泡提示/右键菜单（Qt::ToolTip / Qt::Popup 顶层窗口）按窗口坐标贴回抓到的图
    void paintOverlays(QPixmap &pix)
    {
        const QPoint origin = m_win->mapToGlobal(QPoint(0, 0));
        const qreal scale = m_win->width() > 0 ? qreal(pix.width()) / qreal(m_win->width()) : 1.0;
        QPainter painter;
        int n = 0;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            const Qt::WindowFlags flags = w->windowFlags();
            if (w == m_win || !w->isVisible()
                    || !(flags.testFlag(Qt::ToolTip) || flags.testFlag(Qt::Popup))) {
                continue;
            }
            const QPixmap tip = w->grab();
            if (tip.isNull()) {
                continue;
            }
            if (!painter.isActive()) {
                painter.begin(&pix);
            }
            const QPoint pos = w->mapToGlobal(QPoint(0, 0)) - origin;
            const QRectF target(QPointF(pos.x() * scale, pos.y() * scale),
                                QSizeF(tip.width(), tip.height()));
            if (flags.testFlag(Qt::Popup)) {
                // QMenu 是半透明背景的弹层，单抓它只有文字没有底板：先铺一层主题色底板再贴，
                // 否则在白底页面上菜单会"看不见"
                painter.fillRect(target, w->palette().color(QPalette::Window));
                painter.setPen(w->palette().color(QPalette::Mid));
                painter.drawRect(target.adjusted(0, 0, -1, -1));
            }
            painter.drawPixmap(target.topLeft(), tip);
            ++n;
        }
        if (painter.isActive()) {
            painter.end();
        }
        if (n > 0) {
            SHOTLOG << "[shot] composited" << n << "popup/tooltip window(s)";
        }
    }

    // DM_SHOT_CONTEXT=x,y：在坐标处的控件上模拟右键，触发应用自己的右键菜单
    // 注意：应用用的是 QMenu::exec()（嵌套事件循环），本函数会一直阻塞到菜单关闭；
    // 抓图定时器在嵌套循环里照样触发，抓完图由 closePopups() 关掉菜单再退出。
    void applyContextMenu()
    {
        if (m_context.isEmpty()) {
            return;
        }
        const QStringList xy = m_context.split(QLatin1Char(','));
        if (xy.size() != 2) {
            SHOTLOG << "[shot] bad DM_SHOT_CONTEXT:" << m_context;
            return;
        }
        const QPoint winPos(xy.at(0).toInt(), xy.at(1).toInt());
        // 往上找带 CustomContextMenu 策略的控件（视图的 viewport 本身没有策略）
        QWidget *target = m_win->childAt(winPos);
        while (target != nullptr && target != m_win
                && target->contextMenuPolicy() != Qt::CustomContextMenu
                && target->contextMenuPolicy() != Qt::ActionsContextMenu) {
            target = target->parentWidget();
        }
        if (target == nullptr || target == m_win) {
            SHOTLOG << "[shot] no context-menu widget at" << winPos;
            return;
        }
        const QPoint point = target->mapFrom(m_win, winPos);
        SHOTLOG << "[shot] context menu at" << winPos << "->" << target->metaObject()->className()
                   << "(阻塞到抓完图)";
        // 直接调应用的私有槽 slotShowMenu(point)：与 customContextMenuRequested 同一条链路，
        // 但绕开了"事件要落到视图 viewport 才触发自定义策略"的不确定性
        bool invoked = false;
        for (QObject *obj = target; obj != nullptr && obj != m_win; obj = obj->parent()) {
            const QMetaObject *mo = obj->metaObject();
            if (mo->indexOfSlot("slotShowMenu(QPoint)") >= 0) {
                invoked = QMetaObject::invokeMethod(obj, "slotShowMenu", Qt::DirectConnection,
                                                    Q_ARG(QPoint, point));
                SHOTLOG << "[shot] slotShowMenu on" << mo->className() << "point" << point
                           << "invoked=" << invoked;
                break;
            }
        }
        if (!invoked) {
            QContextMenuEvent ev(QContextMenuEvent::Mouse, point, target->mapToGlobal(point));
            QCoreApplication::sendEvent(target, &ev);
        }
        SHOTLOG << "[shot] context menu closed (exec returned)";

        // 无人值守环境（没有真实鼠标 grab/焦点）下 exec() 往往立即返回，菜单已关闭；
        // 但菜单对象和动作这时已经建好了，再 popup() 一次把它显示出来以便截图。
        // 注意：这是应用自己的 QMenu（objectName=MpMenu，动作由应用自己的槽添加）。
        const QList<QMenu *> menus = m_win->findChildren<QMenu *>();
        for (QMenu *menu : menus) {
            if (menu->isVisible() || menu->actions().isEmpty()) {
                continue;
            }
            menu->popup(QCursor::pos());
            SHOTLOG << "[shot] menu re-popped for screenshot:"
                       << menu->objectName() << menu->actions().size() << "action(s)";
            return;
        }
    }

    void closeMenus()
    {
        int n = 0;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w == m_win || !w->isVisible() || !w->windowFlags().testFlag(Qt::Popup)) {
                continue;
            }
            w->close();
            ++n;
        }
        if (n > 0) {
            SHOTLOG << "[shot] closed" << n << "menu window(s) so exec() can return";
        }
    }

    void closePopups()
    {
        int n = 0;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w == m_win || !w->isVisible()) {
                continue;
            }
            if (w->windowFlags().testFlag(Qt::Popup) || w->windowFlags().testFlag(Qt::ToolTip)) {
                w->close();
                ++n;
            }
        }
        if (n > 0) {
            SHOTLOG << "[shot] closed" << n << "popup window(s)";
        }
    }

private:
    QWidget *m_win = nullptr;
    DButtonBox *m_buttonBox = nullptr;      // 顶部 tab 按钮组
    DStackedWidget *m_pages = nullptr;      // 进程/服务/账户 三页
    QList<Step> m_steps;
    QList<int> m_rows;
    int m_index = 0;
    int m_rowIdx = 0;
    int m_shots = 0;
    int m_settleMs = 900;
    int m_readyTimeoutMs = 30000;
    int m_stepTimeoutMs = 15000;
    bool m_keep = false;
    bool m_rowsAll = false;
    bool m_rowsResolved = false;
    QString m_scroll;
    QString m_row;
    QString m_hover;
    QString m_tooltip;
    QString m_context;
    QString m_click;
    QString m_popup;
    QString m_dialog;
    QString m_dialogCat;
    QString m_perfDetail;
    QString m_dialogBase;
    QStringList m_dialogRows;
    int m_dialogRowIdx = 0;
    bool m_grabScreen = false;
    int m_margin = 0;
    QElapsedTimer m_elapsed;
    QElapsedTimer m_stepElapsed;
};

} // namespace

namespace {
QTranslator *g_debugTranslator = nullptr;

QString findQm(const QString &lang)
{
    const QString app = QCoreApplication::applicationName();
    const QString dir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        dir + QStringLiteral("/translations"),                    // 安装树 / 打包布局
        dir + QStringLiteral("/../translations"),                 // build/<target>/../translations
        dir + QStringLiteral("/../../deepin-system-monitor/translations"),   // 源码树
        QStringLiteral("/usr/share/") + app + QStringLiteral("/translations"),
    };
    for (const QString &d : candidates) {
        const QString path = d + QStringLiteral("/") + app + QStringLiteral("_") + lang
                             + QStringLiteral(".qm");
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
    return QString();
}
} // namespace

bool armed()
{
    return !qEnvironmentVariableIsEmpty("DM_SHOT") || !qEnvironmentVariableIsEmpty("DM_SHOT_DIR");
}

void installDebugTranslator()
{
    const QString qm = qEnvironmentVariable("DM_SHOT_QM");
    const QString lang = qEnvironmentVariable("DM_SHOT_LANG");
    if (qm.isEmpty() && lang.isEmpty()) {
        return;
    }
    const QString path = qm.isEmpty() ? findQm(lang) : qm;
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        SHOTLOG << "[shot] debug translator not found, qm:" << qm << "lang:" << lang;
        return;
    }
    // 后安装的 translator 优先，所以能覆盖 DApplication::loadTranslator() 装进去的系统翻译
    g_debugTranslator = new QTranslator(QCoreApplication::instance());
    if (!g_debugTranslator->load(path)) {
        SHOTLOG << "[shot] debug translator load failed:" << path;
        delete g_debugTranslator;
        g_debugTranslator = nullptr;
        return;
    }
    QCoreApplication::installTranslator(g_debugTranslator);
    SHOTLOG << "[shot] debug translator installed:" << path;
}

void arm(QWidget *mainWindow)
{
    if (mainWindow == nullptr || !armed()) {
        return;
    }
    auto *runner = new Runner(mainWindow);
    runner->start();
}

} // namespace ShotHook
