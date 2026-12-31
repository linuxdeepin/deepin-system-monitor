// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "shot_hook.h"
#include "deepin-system-monitor-main/gui/detail_view_stacked_widget.h"

#include <DButtonBox>
#include <DMainWindow>
#include <DStackedWidget>
#include <DTitlebar>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif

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

// This app's logging rule is *.warning=false, so qWarning of the default category is
// swallowed by DTK; hook logs go straight to stderr (emitted when the temporary
// object is destroyed, one line per statement)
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

// Input clamping: DM_SHOT_SIZE=99999x99999 would take the machine down; same for DM_SHOT_MARGIN
constexpr int kMaxShotEdge = 8192;
constexpr int kMaxShotMargin = 512;

struct Step {
    QString tab;    // top tab: proc / perf / service / account (or index)
    QString cat;    // in-page filter button: index or display name (e.g. Apps/My Processes/All Processes)
    QString out;    // output file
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
        m_margin = qBound(0, envInt("DM_SHOT_MARGIN", 0), kMaxShotMargin);
        m_popup = qEnvironmentVariable("DM_SHOT_POPUP");
        m_dialog = qEnvironmentVariable("DM_SHOT_DIALOG");
        m_dialogCat = qEnvironmentVariable("DM_SHOT_CAT");   // dialog group: all / index / name
        m_perfDetail = qEnvironmentVariable("DM_SHOT_PERF_DETAIL");   // perf sub-page: cpu|memory|network|disk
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
        const QString size = qEnvironmentVariable("DM_SHOT_SIZE").trimmed();
        if (size.isEmpty()) {
            return;
        }
        if (size.compare(QLatin1String("auto"), Qt::CaseInsensitive) == 0) {
            m_sizeAuto = true;   // stretch to content height once the page is ready
            return;
        }
        int w = m_win->width();
        int h = 0;
        const QStringList wh = size.split(QLatin1Char('x'), Qt::SkipEmptyParts);
        if (wh.size() == 2) {
            w = wh.at(0).toInt();
            h = wh.at(1).toInt();
        } else if (wh.size() == 1) {
            h = wh.at(0).toInt();   // height only: keep the width
        }
        if (w <= 0 || h <= 0) {
            SHOTLOG << "[shot] bad DM_SHOT_SIZE:" << size;
            return;
        }
        const int cw = qMin(w, kMaxShotEdge);
        const int ch = qMin(h, kMaxShotEdge);
        if (cw != w || ch != h) {
            SHOTLOG << "[shot] DM_SHOT_SIZE clamped to" << cw << "x" << ch;
        }
        m_win->resize(cw, ch);
    }

    void applyAutoSize()
    {
        if (!m_sizeAuto) {
            return;
        }
        m_sizeAuto = false;
        const int h = qMin(m_win->sizeHint().height(), kMaxShotEdge);
        if (h > m_win->height()) {
            m_win->resize(m_win->width(), h);
            SHOTLOG << "[shot] auto size ->" << m_win->width() << "x" << h;
        }
    }

    bool isReady() const
    {
        if (!m_win->isVisible()) {
            return false;
        }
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
            // The dialog is exec() modal: schedule the "grab dialog + close it" timer first
            // (it fires inside the nested loop), then make the blocking call
            QTimer::singleShot(m_settleMs * 2, this, &Runner::grabDialogAndClose);   // dialog builds widgets slower than pages
            QTimer::singleShot(m_settleMs / 4, this, &Runner::invokeDialog);
            return;
        }
        if (!m_popup.isEmpty()) {
            QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::applyPopup);
        }
        QTimer::singleShot(m_settleMs / 5, this, &Runner::applyPerfDetail);
        QTimer::singleShot(m_settleMs / 4, this, &Runner::applyClick);
        QTimer::singleShot(m_settleMs / 4 + 100, this, &Runner::applyRowForCurrentShot);
        QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::applyHoverAndTooltip);
        QTimer::singleShot(m_settleMs / 2, this, &Runner::applyContextMenu);
        if (!m_context.isEmpty()) {
            // The context menu is a QMenu::exec() nested loop: close it on time so exec()
            // returns, then applyContextMenu pops the menu up again (non-blocking), so it is
            // visible when the shot is taken
            QTimer::singleShot(m_settleMs * 2 / 3, this, &Runner::closeMenus);
        }
        QTimer::singleShot(m_settleMs, this, &Runner::grabAndAdvance);
    }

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
            return;   // row hook disabled / no table on this page
        }
        const int row = m_rows.at(m_rowIdx);
        QAbstractItemView *view = nullptr;
        int rows = 0;
        if (!findTable(&view, &rows) || row >= rows) {
            return;
        }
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
        applyScroll();   // layout may recompute the range; re-scroll before grab (idempotent)
        applyAutoSize(); // DM_SHOT_SIZE=auto: stretch to content once ready
        const QString path = currentShotPath();
        QPixmap pix = m_grabScreen ? grabScreen() : QPixmap();
        if (pix.isNull()) {
            pix = m_win->grab();   // widget grab: works offscreen, but no window decoration/shadow
        }
        if (pix.isNull()) {
            SHOTLOG << "[shot] grab failed:" << path;
        } else {
            paintOverlays(pix);   // bubbles/menus are top-level windows missed by the grab; paste them back
            if (!pix.save(path)) {
                SHOTLOG << "[shot] save failed:" << path;
            } else {
                ++m_shots;
                SHOTLOG << "[shot] saved" << path << pix.width() << "x" << pix.height();
            }
        }
        closePopups();   // context menu is a QMenu::exec() nested loop; close it or the process cannot exit
        if (m_rowIdx + 1 < m_rows.size()) {
            ++m_rowIdx;       // next row on the same page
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

    void applySubButton(const QString &cat)
    {
        if (cat.isEmpty()) {
            return;
        }
        const QList<DButtonBox *> boxes = m_win->findChildren<DButtonBox *>();
        for (DButtonBox *box : boxes) {
            if (box == m_buttonBox || !box->isVisible()) {
                continue;   // skip the toolbar itself and hidden pages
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
            // Then open the View submenu (Expand/Compact), positioned right next to its parent menu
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

    void grabDialogAndClose()
    {
        QWidget *dlg = visibleDialog();
        if (dlg == nullptr) {
            SHOTLOG << "[shot] no visible dialog, aborting shot run";
            closePopups();
            QCoreApplication::quit();
            return;
        }
        QString base = currentShotPath();
        if (base.endsWith(QLatin1String(".png"))) {
            base.chop(4);
        }
        saveDialogShot(base + QStringLiteral(".png"));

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
        dlg->close();   // let exec() return
    }

    QAbstractScrollArea *dialogScrollArea(QWidget *dlg) const
    {
        if (dlg == nullptr) {
            return nullptr;
        }
        const QList<QAbstractScrollArea *> areas = dlg->findChildren<QAbstractScrollArea *>();
        for (QAbstractScrollArea *a : areas) {
            QScrollBar *bar = a->verticalScrollBar();
            if (a->isVisible() && bar != nullptr) {
                return a;
            }
        }
        return nullptr;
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
            const QString base = QStringLiteral("%1-g%2-%3")
                                     .arg(m_dialogBase)
                                     .arg(row, 2, 10, QChar('0'))
                                     .arg(slugify(name));
            if (dlg != nullptr) {
                dlg->resize(dlg->width(), 760);
            }
            saveDialogShot(base + QStringLiteral(".png"));
            QAbstractScrollArea *area = dialogScrollArea(dlg);
            QScrollBar *bar = (area != nullptr) ? area->verticalScrollBar() : nullptr;
            if (bar == nullptr || bar->maximum() <= 0) {
                advanceDialogGroup();
                return;
            }
            bar->setValue(bar->maximum());
            QTimer::singleShot(qMax(200, m_settleMs / 4), this, [this, base]() {
                saveDialogShot(base + QStringLiteral("-btm.png"));
                advanceDialogGroup();
            });
        });
    }

    void advanceDialogGroup()
    {
        ++m_dialogRowIdx;
        grabNextDialogGroup();
    }

    void applyScroll()
    {
        if (m_scroll.isEmpty()) {
            return;
        }
        // Note: DTK's DScrollArea inherits QAbstractScrollArea directly (not QScrollArea),
        // so it must be looked up as QAbstractScrollArea, or the right scroll area is never found
        const QList<QAbstractScrollArea *> areas = m_win->findChildren<QAbstractScrollArea *>();
        for (QAbstractScrollArea *area : areas) {
            if (!area->isVisible()) {
                continue;   // hidden page (overview/single/multi coexist, only one is visible)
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
        // Find DetailViewStackedWidget on the performance monitor page and switch to the
        // requested detail sub-page.
        // Note: the DetailViewStackedWidget class does not declare Q_OBJECT:
        // (1) metaObject()->className() returns the parent class name, so string
        // comparison never matches; (2) subclass slots are not in the meta object,
        // so invokeMethod fails with
        // "No such method AnimationStackedWidget::onDbusSendMsgChangeDetailInfoWidget".
        // Therefore we must dynamic_cast and call the member function directly (same as a PMF
        // connect, bypassing the meta object).
        const QList<QWidget *> stacks = m_win->findChildren<QWidget *>();
        for (QWidget *w : stacks) {
            DetailViewStackedWidget *sv = dynamic_cast<DetailViewStackedWidget *>(w);
            if (sv == nullptr || !w->isVisible()) {
                continue;
            }
            // Product code defect: onDbusSendMsgChangeDetailInfoWidget only creates + insertWidget
            // the first time it hits a detail page and does not setCurrent (only the else branch
            // does), so the first call does not switch the page.
            // Call it twice: the first creates, the second actually switches.
            sv->onDbusSendMsgChangeDetailInfoWidget(code);
            sv->onDbusSendMsgChangeDetailInfoWidget(code);
            SHOTLOG << "[shot] perf detail" << m_perfDetail << "->" << code
                    << "current="
                    << (sv->currentWidget() ? sv->currentWidget()->metaObject()->className() : "?");
            QTimer::singleShot(600, this, [this, sv] {
                SHOTLOG << "[shot] perf detail settled current="
                        << (sv->currentWidget() ? sv->currentWidget()->metaObject()->className() : "?");
            });
            return;
        }
        for (QWidget *w : stacks) {
            if (dynamic_cast<DetailViewStackedWidget *>(w) != nullptr) {
                SHOTLOG << "[shot] stack dump: visible=" << w->isVisible()
                        << " hidden=" << w->isHidden()
                        << " parent=" << (w->parentWidget() ? w->parentWidget()->metaObject()->className() : "null")
                        << " pvis=" << (w->parentWidget() ? w->parentWidget()->isVisible() : false);
            }
        }
        SHOTLOG << "[shot] DetailViewStackedWidget not found for perf detail switch";
        SHOTLOG << "[shot] DetailViewStackedWidget not found for perf detail switch";
    }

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
            QHelpEvent help(QEvent::ToolTip, local, target->mapToGlobal(local));
            QCoreApplication::sendEvent(target, &help);
        }
        SHOTLOG << "[shot] hover" << winPos << "->" << target->metaObject()->className()
                   << "local" << local << (m_tooltip.isEmpty() ? "" : "(+tooltip)");
    }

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
                // QMenu is a translucent popup: grabbing it alone yields only the text without
                // the backdrop; paint a themed backdrop underneath first, otherwise the menu is
                // "invisible" on a white page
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
    DButtonBox *m_buttonBox = nullptr;      // top tab button group
    DStackedWidget *m_pages = nullptr;      // the three pages: process / service / account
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
    bool m_sizeAuto = false;
    QElapsedTimer m_elapsed;
    QElapsedTimer m_stepElapsed;
};

} // namespace

namespace {
QTranslator *g_debugTranslator = nullptr;

// Source language (no .qm): en / en_US / C
bool isSourceLanguage(const QString &lang)
{
    return lang.isEmpty() || lang.startsWith(QStringLiteral("en"), Qt::CaseInsensitive)
           || lang.compare(QStringLiteral("C"), Qt::CaseInsensitive) == 0;
}

QString findQm(const QString &lang, QString *tried = nullptr)
{
    const QString app = QCoreApplication::applicationName();
    const QString dir = QCoreApplication::applicationDirPath();

    QStringList candidates;
    const QString qmDir = qEnvironmentVariable("DM_SHOT_QM_DIR");
    if (!qmDir.isEmpty()) {
        candidates << qmDir;
    }
    candidates << dir
               << dir + QStringLiteral("/translations")                 // install tree / packaging layout
               << dir + QStringLiteral("/../translations")              // build/<target>/../translations
               << dir + QStringLiteral("/../../deepin-system-monitor/translations")   // source tree
               << QStringLiteral("/usr/share/") + app + QStringLiteral("/translations");

    const QStringList names = {app + QStringLiteral("_") + lang + QStringLiteral(".qm"),
                               lang + QStringLiteral(".qm")};
    QStringList paths;
    for (const QString &d : candidates) {
        for (const QString &n : names) {
            const QString path = d + QStringLiteral("/") + n;
            paths << path;
            if (QFileInfo::exists(path)) {
                if (tried != nullptr) {
                    *tried = paths.join(QLatin1Char(' '));
                }
                return path;
            }
        }
    }
    if (tried != nullptr) {
        *tried = paths.join(QLatin1Char(' '));
    }
    return QString();
}

void forcePaletteType(bool dark)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    DApplicationHelper::instance()->setPaletteType(
            dark ? DApplicationHelper::DarkType : DApplicationHelper::LightType);
#else
    // Do not use setPaletteType(): dtkgui's implementation persists the theme into dconfig
    //   src/kernel/dguiapplicationhelper.cpp:
    //     if (!testAttribute(DontSaveApplicationTheme)) _d_dconfig->setThemeType(...)
    // The result: "take one dark screenshot → every subsequent run is dark". Here we only
    // swap the palette and touch no persistent state.
    DGuiApplicationHelper::instance()->setApplicationPalette(
            DGuiApplicationHelper::standardPalette(
                    dark ? DGuiApplicationHelper::DarkType : DGuiApplicationHelper::LightType));
#endif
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

    // Installing a QTranslator alone does not change QLocale: locale-dependent displays
    // such as dates/numbers/list lookups would keep following the system language, so
    // align the default locale here as well
    if (!lang.isEmpty()) {
        QLocale::setDefault(QLocale(lang));
        SHOTLOG << "[shot] QLocale forced to" << QLocale().name();
    }

    QString tried;
    const QString path = qm.isEmpty() ? findQm(lang, &tried) : qm;
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        if (qm.isEmpty() && isSourceLanguage(lang)) {
            SHOTLOG << "[shot] source language has no .qm; set LANGUAGE=en_US and leave"
                    << "DM_SHOT_LANG empty for source-language shots";
        } else {
            SHOTLOG << "[shot] debug translator not found, qm:" << qm << "lang:" << lang;
        }
        if (!tried.isEmpty()) {
            SHOTLOG << "[shot] tried:" << tried;
        }
        return;
    }
    g_debugTranslator = new QTranslator(QCoreApplication::instance());
    if (!g_debugTranslator->load(path)) {
        SHOTLOG << "[shot] debug translator load failed:" << path;
        delete g_debugTranslator;
        g_debugTranslator = nullptr;
        return;
    }
    QCoreApplication::installTranslator(g_debugTranslator);
    SHOTLOG << "[shot] debug translator installed:" << path;
    // A source-language .qm is usually incomplete: strings it does not cover fall back to
    // the **system language** translator installed earlier, producing mixed-language
    // screenshots. For a pure source language use LANGUAGE=en_US and leave DM_SHOT_LANG unset.
    if (qm.isEmpty() && isSourceLanguage(lang)) {
        SHOTLOG << "[shot] warning: source-language .qm may be incomplete, missing strings"
                << "fall back to system language; prefer LANGUAGE=en_US without DM_SHOT_LANG";
    }
}

void applyDebugTheme()
{
    if (!armed()) {
        return;
    }
    const QString theme = qEnvironmentVariable("DM_SHOT_THEME").trimmed();
    if (theme.isEmpty()) {
        return;
    }
    const bool dark = theme.compare(QLatin1String("dark"), Qt::CaseInsensitive) == 0;
    forcePaletteType(dark);
    SHOTLOG << "[shot] debug theme forced:" << (dark ? "dark" : "light");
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
