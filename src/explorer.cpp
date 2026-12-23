// Eksplorator plików (menu i teksty z browseui/shell32).
#include "ros.h"
#include "disks.h"
#include "model3d.h"
#include "secrets.h"
#include <QFileSystemModel>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QImageReader>
#include <QPainterPath>
#include <QShortcut>
#include <QTextLayout>
#include <QThreadPool>
#include <QXmlStreamReader>
#include <atomic>
#include <QPixmapCache>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QWindow>
#include <qdrawutil.h>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandshellsurface_p.h>
#include <QtWaylandClient/private/qwaylandwindow_p.h>
#include <QStorageInfo>
#include <sys/stat.h>
using namespace ros;
static QString S(const char *id) { return str("shell32", id); }
static QString trashFiles() { return QDir::homePath() + "/.local/share/Trash/files"; }
static QString trashInfo() { return QDir::homePath() + "/.local/share/Trash/info"; }
static void emptyTrash() { for (auto d : {trashFiles(), trashInfo()}) { QDir(d).removeRecursively(); QDir().mkpath(d); } playSound("ReactOS_Recycle.wav"); }

class Icons : public QAbstractFileIconProvider {
public:
    QIcon icon(IconType t) const override { return ros::icon(t == Folder ? "shell4" : t == Computer ? "shell16" : t == Drive ? "shell9" : "shell1"); }
    QIcon icon(const QFileInfo &f) const override {
        if (f.isDir()) return ros::icon("shell4");
        QString m = QMimeDatabase().mimeTypeForFile(f, QMimeDatabase::MatchExtension).name(), s = f.suffix().toLower();
        if (m.startsWith("image/")) return ros::icon("shell226"); if (m.startsWith("audio/")) return ros::icon("shell225"); if (m.startsWith("video/")) return ros::icon("shell224"); if (m.contains("font")) return ros::icon("shell156");
        if (s == "conf" || s == "cfg" || s == "ini") return ros::icon("shell151"); if (s == "so" || f.fileName().contains(".so.")) return ros::icon("shell154"); if (s == "sh") return ros::icon("shell153");
        if (m.startsWith("text/")) return ros::icon("shell152"); if (f.isExecutable()) return ros::icon("shell3"); return ros::icon("shell1");
    }
    QString type(const QFileInfo &f) const override { return f.isDir() ? TR("Folder plików") : QMimeDatabase().mimeTypeForFile(f, QMimeDatabase::MatchExtension).comment(); }
};
class Model : public QFileSystemModel {
public:
    using QFileSystemModel::QFileSystemModel;
    QVariant headerData(int s, Qt::Orientation o, int r) const override {
        static const char *h[] = {"IDS_SHV_COLUMN_NAME", "IDS_SHV_COLUMN_SIZE", "IDS_SHV_COLUMN_TYPE", "IDS_SHV_COLUMN_MODIFIED"};
        if (o == Qt::Horizontal && r == Qt::DisplayRole && s < 4) return S(h[s]);
        return r == Qt::DecorationRole ? QVariant() : QFileSystemModel::headerData(s, o, r);
    }
};

struct SolidIcons : QStyledItemDelegate {   // układ ReactOS: duże ikony modeli 3D pokazują model
    QListView *lv; QFileSystemModel *md; mutable m3::Stills stills; SolidIcons(QListView *l, QFileSystemModel *m) : QStyledItemDelegate(l), lv(l), md(m), stills([l] { l->viewport()->update(); }) { new m3::Peek(l, [m](const QModelIndex &i) { return m->filePath(i); }, [l] { return l->gridSize(); }, [l] { return l->viewMode() == QListView::IconMode; }); }
    void initStyleOption(QStyleOptionViewItem *o, const QModelIndex &i) const override { QStyledItemDelegate::initStyleOption(o, i); if (lv->viewMode() != QListView::IconMode) return; const QFileInfo f = md->fileInfo(i); if (!m3::is(f)) return; const QPixmap p = stills.get(f, lv->iconSize().width()); if (!p.isNull()) o->icon = QIcon(p); }
};

static void properties(const QString &path, QWidget *parent) {
    QFileInfo f(path); Dialog d("shell32", "IDD_FILE_PROPERTIES", parent); d.setWindowTitle(TR("Właściwości: ") + f.fileName()); d.setFixedHeight(d.height() + 34);
    QStringList val = {f.fileName(), Icons().type(f), f.absolutePath(), humanSize(f.size()) + " (" + QLocale().toString(f.size()) + TR(" bajtów)"), QLocale().toString(f.birthTime(), QLocale::LongFormat), QLocale().toString(f.lastModified(), QLocale::LongFormat), QLocale().toString(f.lastRead(), QLocale::LongFormat)};
    // własny, czytelny układ: pola .rc opisują atrybuty FAT, których ext4 nie ma
    for (auto w : d.findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) delete w;
    auto v = new QVBoxLayout(&d); auto g = new QGridLayout; v->addLayout(g); auto ic = new QLabel; ic->setPixmap(Icons().icon(f).pixmap(32)); g->addWidget(ic, 0, 0);
    auto nm = new QLineEdit(f.fileName()); g->addWidget(nm, 0, 1); QStringList lab = {"", TR("Typ:"), TR("Lokalizacja:"), TR("Rozmiar:"), TR("Utworzony:"), TR("Zmodyfikowany:"), TR("Ostatnio używany:")};
    for (int i = 1; i < lab.size(); i++) { g->addWidget(new QLabel(lab[i]), i + (i > 1), 0); auto l = new QLabel(val[i]); l->setTextInteractionFlags(Qt::TextSelectableByMouse); l->setWordWrap(true); g->addWidget(l, i + (i > 1), 1); }
    if (std::pair<QString, QIcon> o; openWithInfo(path, o.first, o.second)) {   // jak w Windows: program, który otwiera ten typ plików
        auto h = new QHBoxLayout; auto ai = new QLabel, al = new QLabel; auto ch = new QPushButton(TR("&Zmień…")); ch->setAutoDefault(false); ch->setEnabled(openWithCanChange(path)); al->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto show = [=] { QString n; QIcon i; openWithInfo(path, n, i); ai->setPixmap(i.pixmap(16)); ai->setVisible(!i.isNull()); al->setText(n); al->setToolTip(n.toHtmlEscaped()); }; h->addWidget(ai); h->addWidget(al, 1); h->addWidget(ch); g->addWidget(new QLabel(TR("Otwierany za pomocą:")), 2, 0); g->addLayout(h, 2, 1); show();
        QObject::connect(ch, &QPushButton::clicked, &d, [=, &d] { if (openWithChange(path, &d)) show(); }); d.setFixedHeight(d.height() + 34);
    }
    g->addWidget(new QLabel(TR("Właściciel:")), 8, 0); g->addWidget(new QLabel(f.owner() + " : " + f.group()), 8, 1); g->addWidget(new QLabel(TR("Atrybuty:")), 9, 0);
    auto h = new QHBoxLayout; auto ro = new QCheckBox(TR("Tylko do &odczytu")), ex = new QCheckBox(TR("Wykonywalny")); ro->setChecked(!(f.permissions() & QFile::WriteOwner)); ex->setChecked(f.permissions() & QFile::ExeOwner); ex->setEnabled(!f.isDir()); h->addWidget(ro); h->addWidget(ex); g->addLayout(h, 9, 1); g->setColumnStretch(1, 1);
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); v->addStretch(); v->addWidget(bb); QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return;
    auto p = f.permissions(); p.setFlag(QFile::WriteOwner, !ro->isChecked()); p.setFlag(QFile::WriteUser, !ro->isChecked()); if (!f.isDir()) { p.setFlag(QFile::ExeOwner, ex->isChecked()); p.setFlag(QFile::ExeUser, ex->isChecked()); }
    if (p != f.permissions()) QFile::setPermissions(path, p);
    if (nm->text() != f.fileName() && !nm->text().isEmpty() && !nm->text().contains('/') && !QFile::rename(path, f.absolutePath() + "/" + nm->text())) QMessageBox::warning(parent, TR("Błąd"), TR("Nie można zmienić nazwy."));
}

static void swapExplorer(bool files, const QString &path) { cfg().setValue("explorer/style", files ? "files" : "reactos"); cfg().sync(); QProcess::startDetached(QCoreApplication::applicationFilePath(), {"explorer", path}); }

static bool panel11(); static void panelWatch(QWidget *e, std::function<void()> f);   // settings11.h
class Explorer : public QMainWindow {
    Q_OBJECT
public:
    Model *md = new Model(this); Icons ip; QStackedWidget *st = new QStackedWidget; QTreeWidget *pc = new QTreeWidget; QListWidget *cp = new QListWidget; QTreeView *tv = new QTreeView; QListView *lv = new QListView; QTreeView *tree = new QTreeView; Model *tm = new Model(this);
    QComboBox *addr = new QComboBox; QString cur; QStringList back, fwd; Menus x; QAction *aBack, *aFwd, *aUp; QLabel *info = new QLabel; bool details = false; Disks *dk = new Disks(this); QList<Disk> disks;
    // osadzony w oknie w stylu Files (files.h): bez własnych pasków, ze stroną główną i powiadomieniami o zmianach
    const bool embed; QScrollArea *home = nullptr; std::function<void()> moved, stat; std::function<void(QString)> leaving; std::function<void(QMenu *, QStringList)> extra;
    explicit Explorer(bool inside = false) : embed(inside) {
        setWindowIcon(icon("shell4")); resize(800, 520); md->setIconProvider(&ip); md->setReadOnly(false); md->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot); md->setRootPath("/");
        tm->setIconProvider(&ip); tm->setFilter(QDir::Dirs | QDir::NoDotAndDotDot); tm->setRootPath("/"); tree->setModel(tm); tree->setHeaderHidden(true); for (int i = 1; i < 4; i++) tree->hideColumn(i); tree->setRootIndex(tm->index("/")); tree->setIndentation(16);
        connect(tree, &QTreeView::clicked, this, [this](const QModelIndex &i) { go(tm->filePath(i)); });
        lv->setModel(md); lv->setViewMode(QListView::IconMode); lv->setResizeMode(QListView::Adjust); lv->setWordWrap(true); tv->setModel(md); tv->setRootIsDecorated(false); tv->setItemsExpandable(false); tv->setSortingEnabled(true); tv->sortByColumn(0, Qt::AscendingOrder);
        for (QAbstractItemView *v : {(QAbstractItemView *)lv, (QAbstractItemView *)tv}) {
            v->setSelectionMode(QAbstractItemView::ExtendedSelection); v->setEditTriggers(QAbstractItemView::EditKeyPressed); v->setDragEnabled(true); v->setAcceptDrops(true); v->setDropIndicatorShown(true); v->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(v, &QAbstractItemView::activated, this, [this](const QModelIndex &i) { QString p = md->filePath(i); if (QFileInfo(p).isDir()) go(p); else openPath(p); });
            connect(v, &QWidget::customContextMenuRequested, this, [this, v](QPoint p) { if (!v->indexAt(p).isValid()) tv->clearSelection(); context(v->viewport()->mapToGlobal(p)); });
        }
        if (!embed) lv->setItemDelegate(new SolidIcons(lv, md)); lv->setSelectionModel(tv->selectionModel()); connect(tv->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { status(); });
        pc->setHeaderLabels({S("IDS_SHV_COLUMN_NAME"), S("IDS_SHV_COLUMN_TYPE"), S("IDS_SHV_COLUMN_DISK_CAPACITY"), S("IDS_SHV_COLUMN_DISK_AVAILABLE")}); pc->setRootIsDecorated(false); pc->setIconSize({32, 32}); pc->setColumnWidth(0, 205); pc->setColumnWidth(1, 195); pc->setColumnWidth(2, 95); pc->setTextElideMode(Qt::ElideRight);
        connect(pc, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *i) { QString p = i->data(0, Qt::UserRole).toString(); if (p.startsWith("cmd:")) launch(p.mid(4)); else if (p.startsWith("disk:")) openDisk(diskOf(i)); else go(p); });
        pc->setContextMenuPolicy(Qt::CustomContextMenu); connect(pc, &QWidget::customContextMenuRequested, this, [this](QPoint p) { diskMenu(pc->itemAt(p), pc->viewport()->mapToGlobal(p)); });
        connect(dk, &Disks::changed, this, [this] { if (cur == "computer:") { fillPc(); status(); } else if (!cur.isEmpty() && !cur.endsWith(':') && !QFileInfo::exists(cur)) go("computer:", false); });
        st->addWidget(lv); st->addWidget(tv); st->addWidget(pc); st->addWidget(cp); explainDisabled(cp, {}); cp->setViewMode(QListView::IconMode); cp->setIconSize({32, 32}); cp->setGridSize({110, 78}); cp->setMovement(QListView::Static); cp->setResizeMode(QListView::Adjust); cp->setWordWrap(true); connect(cp, &QListWidget::itemActivated, this, [](QListWidgetItem *i) { launch(i->data(Qt::UserRole).toString()); }); auto sp = new QSplitter; sp->addWidget(tree); sp->addWidget(st); sp->setSizes({190, 570}); setCentralWidget(sp); sp->setStretchFactor(1, 1);

        x.build(menuBar(), "browseui", "IDM_CABINET_MAINMENU"); auto tb = addToolBar(TR("Standardowy")); tb->setMovable(false); tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        aBack = tb->addAction(icon("explorer250"), TR("Wstecz"), [this] { if (!back.isEmpty()) { fwd << cur; go(back.takeLast(), false); } }); aFwd = tb->addAction(icon("explorer251"), TR("Dalej"), [this] { if (!fwd.isEmpty()) { back << cur; go(fwd.takeLast(), false); } }); aUp = tb->addAction(icon("shell146"), TR("W górę"), [this] { up(); });
        tb->addSeparator(); auto fo = tb->addAction(icon("shell4"), TR("Foldery")); fo->setCheckable(true); fo->setChecked(true); connect(fo, &QAction::toggled, tree, &QWidget::setVisible);
        auto vb = new QToolButton; vb->setText(TR("Widok")); vb->setIcon(icon("shell40")); vb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); vb->setPopupMode(QToolButton::InstantPopup); auto vm = new QMenu(vb); vb->setMenu(vm); tb->addWidget(vb); Menus vx; vx.build(vm, "shell32", "MENU_001", false);
        vx.on("FCIDM_SHVIEW_BIGICON", [this] { view(32); }); vx.on("FCIDM_SHVIEW_SMALLICON", [this] { view(16); }); vx.on("FCIDM_SHVIEW_LISTVIEW", [this] { view(0); }); vx.on("FCIDM_SHVIEW_REPORTVIEW", [this] { view(-1); });
        addToolBarBreak(); auto ab = addToolBar(TR("Adres")); ab->setMovable(false); ab->addWidget(new QLabel(TR(" Adres: "))); addr->setEditable(true); addr->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); ab->addWidget(addr); ab->addAction(icon("shell290"), TR("Idź"), [this] { typed(); });
        addr->addItem(icon("shell16"), S("IDS_MYCOMPUTER"), "computer:"); for (auto &s : {QDir::homePath(), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), QString("/")}) addr->addItem(icon("shell4"), s, s); addr->addItem(icon("shell137"), S("IDS_CONTROLPANEL"), "control:"); addr->addItem(icon("shell32"), S("IDS_RECYCLEBIN_FOLDER_NAME"), "trash:");
        connect(addr, &QComboBox::activated, this, [this](int i) { QString d = addr->itemData(i).toString(); if (addr->currentText() == addr->itemText(i) && !d.isEmpty()) go(d); }); connect(addr->lineEdit(), &QLineEdit::returnPressed, this, [this] { typed(); });

        auto fm = x.m["FCIDM_MENU_FILE"]; auto f0 = fm->actions().value(0);
        auto ins = [&](QMenu *m, QAction *b, const QString &t, QKeySequence k, std::function<void()> f) { auto a = new QAction(t, this); a->setShortcut(k); connect(a, &QAction::triggered, this, [f] { f(); }); if (b) m->insertAction(b, a); else m->addAction(a); return a; };
        ins(fm, f0, TR("Nowy &folder"), QKeySequence("Ctrl+Shift+N"), [this] { newFolder(); }); ins(fm, f0, TR("&Usuń"), QKeySequence("Del"), [this] { del(); }); ins(fm, f0, TR("Z&mień nazwę"), QKeySequence("F2"), [this] { rename(); }); ins(fm, f0, TR("&Właściwości"), QKeySequence("Alt+Return"), [this] { props(); });
        auto em = x.m["FCIDM_MENU_EDIT"]; ins(em, nullptr, TR("Wy&tnij"), QKeySequence::Cut, [this] { clip(true); }); ins(em, nullptr, TR("&Kopiuj"), QKeySequence::Copy, [this] { clip(false); }); ins(em, nullptr, TR("Wkl&ej"), QKeySequence::Paste, [this] { paste(); }); em->addSeparator(); ins(em, nullptr, TR("Zaznacz &wszystko"), QKeySequence::SelectAll, [this] { view()->selectAll(); });
        x.on("IDM_FILE_CLOSE", [this] { close(); }); x.toggle("IDM_VIEW_STATUSBAR", true, [this](bool b) { statusBar()->setVisible(b); }); x.toggle("IDM_EXPLORERBAR_FOLDERS", true, [fo](bool b) { fo->setChecked(b); });
        x.on("IDM_GOTO_BACK", [this] { aBack->trigger(); }); x.on("IDM_GOTO_FORWARD", [this] { aFwd->trigger(); }); x.on("IDM_GOTO_UPONELEVEL", [this] { up(); }); x.on("IDM_GOTO_HOMEPAGE", [this] { go(QDir::homePath()); }); x.on("IDM_VIEW_REFRESH", [this] { go(cur, false); })->setShortcut(QKeySequence("F5"));
        auto hid = new QAction(TR("Pokaż &ukryte pliki"), this); hid->setCheckable(true); connect(hid, &QAction::toggled, this, [this](bool b) { auto f = md->filter(); f.setFlag(QDir::Hidden, b); md->setFilter(f); }); x.m["FCIDM_MENU_VIEW"]->addAction(hid);
        auto ha = x.on("IDM_HELP_ABOUT", [this] { about(this, TR("Eksplorator"), icon("shell4")); }); ha->setText(TR("&Eksplorator - informacje")); x.m["FCIDM_MENU_FAVORITES"]->menuAction()->setVisible(false); x.m["FCIDM_MENU_TOOLS"]->menuAction()->setVisible(false);
        statusBar()->addPermanentWidget(info); view(embed ? cfg().value("files/view", 96).toInt() : cfg().value("explorer/view", 32).toInt());
        if (embed) {
            for (auto t : findChildren<QToolBar *>()) t->hide(); tree->hide(); statusBar()->hide(); menuBar()->hide(); home = new QScrollArea; home->setWidgetResizable(true); home->setFrameShape(QFrame::NoFrame); home->viewport()->setAutoFillBackground(false); st->addWidget(home); setWindowFlags(Qt::Widget);
            for (auto c : findChildren<QAction *>()) { if (c->shortcut() == QKeySequence("F5")) c->setShortcut({}); if (!c->shortcut().isEmpty()) { c->setShortcutContext(Qt::WidgetWithChildrenShortcut); addAction(c); } } auto f = md->filter(); f.setFlag(QDir::Hidden, cfg().value("files/hidden", false).toBool()); md->setFilter(f);
        } else { auto vm = x.m["FCIDM_MENU_VIEW"]; vm->addSeparator(); vm->addAction(TR("Układ w stylu &Files"), this, [this] { swapExplorer(true, cur); close(); }); } connect(md, &QFileSystemModel::directoryLoaded, this, [this] { status(); });
    }
    QAbstractItemView *view() { return details ? (QAbstractItemView *)tv : lv; }
    void view(int s) {
        details = s < 0; if (const char *k = embed ? "files/view" : "explorer/view"; cfg().value(k).toString() != QString::number(s)) cfg().setValue(k, s);
        if (!details) { bool list = s == 0; lv->setViewMode(s == 32 ? QListView::IconMode : QListView::ListMode); lv->setWrapping(true); lv->setFlow(list ? QListView::TopToBottom : QListView::LeftToRight); lv->setIconSize(s == 32 ? QSize(32, 32) : QSize(16, 16)); lv->setGridSize(s == 32 ? QSize(90, 78) : s == 16 ? QSize(190, 22) : QSize()); lv->setResizeMode(QListView::Adjust); lv->setWordWrap(s == 32); lv->setMovement(QListView::Static); lv->setDragEnabled(true);
            if (embed) { const bool big = s >= 64; lv->setViewMode(big ? QListView::IconMode : QListView::ListMode); lv->setFlow(big ? QListView::LeftToRight : QListView::TopToBottom); lv->setWrapping(true); lv->setResizeMode(QListView::Adjust); lv->setIconSize(big ? QSize(s, s) : QSize(16, 16)); lv->setGridSize(s == 96 ? QSize(128, 150) : s == 64 ? QSize(104, 116) : QSize(230, 32)); lv->setWordWrap(big); lv->setMovement(QListView::Static); lv->setDragEnabled(true); } }
        if (st->currentWidget() != pc && st->currentWidget() != cp && (!home || st->currentWidget() != home)) st->setCurrentWidget(view());
    }
    bool watched = false;
    bool virt() const { return cur == "computer:" || cur == "control:" || cur == "home:"; }   // foldery bez plików na dysku
    QString real(const QString &p) const { return p == "trash:" ? trashFiles() : p; }
    void go(const QString &p0, bool hist = true) {
        QString p = p0.isEmpty() ? QDir::homePath() : p0; if (embed && p == "computer:") p = "home:"; if (p == "control:" && panel11()) { launch("control"); return; }
        if (p != "computer:" && p != "control:" && p != "trash:" && (!embed || p != "home:")) { p = QDir::cleanPath(p); if (!QFileInfo(p).isDir()) { QMessageBox::critical(this, TR("Eksplorator"), QString(TR("Nie można odnaleźć „%1”. Sprawdź pisownię i spróbuj ponownie.")).arg(p)); return; } if (!QFileInfo(p).isReadable() || !QFileInfo(p).isExecutable()) { QMessageBox::critical(this, TR("Eksplorator"), p + TR("\n\nOdmowa dostępu.")); return; } }
        if (leaving && !cur.isEmpty() && cur != p) leaving(p);
        if (hist && !cur.isEmpty() && cur != p) { back << cur; fwd.clear(); }
        cur = p; aBack->setEnabled(!back.isEmpty()); aFwd->setEnabled(!fwd.isEmpty()); aUp->setEnabled(p != "computer:");
        QString title = p == "computer:" ? S("IDS_MYCOMPUTER") : p == "control:" ? S("IDS_CONTROLPANEL") : p == "trash:" ? S("IDS_RECYCLEBIN_FOLDER_NAME") : p == "/" ? "/" : QFileInfo(p).fileName(); if (embed) title = p; setWindowTitle(title); addr->setCurrentText(p.endsWith(':') ? title : p); setWindowIcon(icon(p == "control:" ? "shell137" : p == "computer:" ? "shell16" : p == "trash:" ? "shell32" : "shell4"));
        if (embed && p == "home:") { st->setCurrentWidget(home); home->setFocus(); }
        else if (p == "computer:") { fillPc(); st->setCurrentWidget(pc); if (!pc->currentItem()) pc->setCurrentItem(pc->topLevelItem(0)); pc->setFocus(); }
        else if (p == "control:") { if (!watched) { watched = true; panelWatch(this, [this] { if (cur != "control:" || !panel11()) return; launch("control"); if (embed) go("home:", false); else close(); }); } cp->clear(); for (auto &c : controlItems()) { auto i = new QListWidgetItem(c.icon, c.name, cp); i->setData(Qt::UserRole, c.cmd); if (!c.why.isEmpty()) { i->setFlags(i->flags() & ~Qt::ItemIsEnabled); i->setData(WhyRole, c.why); } } st->setCurrentWidget(cp); cp->setCurrentRow(0); cp->setFocus(); }
        else { if (p == "trash:") QDir().mkpath(trashFiles()); auto i = md->index(real(p)); if (tv->rootIndex() != i) tv->selectionModel()->clear();   // zaznaczenie z poprzedniego folderu byłoby niewidoczne
            md->setRootPath(real(p)); lv->setRootIndex(i); tv->setRootIndex(i); tv->setColumnWidth(0, 230); tv->setColumnWidth(2, 150); st->setCurrentWidget(view()); view()->setFocus(); if (p != "trash:" && !embed) { auto ti = tm->index(p); tree->setCurrentIndex(ti); tree->expand(ti); tree->scrollTo(ti); } }
        status(); if (moved) moved();
    }
    void typed() { QString t = addr->currentText().trimmed(); if (t == S("IDS_MYCOMPUTER")) t = "computer:"; if (t == S("IDS_RECYCLEBIN_FOLDER_NAME")) t = "trash:"; if (t == S("IDS_CONTROLPANEL")) t = "control:"; if (t.startsWith('~')) t = QDir::homePath() + t.mid(1); if (QFileInfo(t).isFile() || t.contains("://")) openPath(t); else go(t); }
    void up() { if (cur == "home:") return; if (cur == "/" || cur == "trash:" || cur == "control:") go("computer:"); else if (cur != "computer:") go(QFileInfo(cur).path()); }
    void fillPc() {
        QString was = pc->currentItem() ? pc->currentItem()->data(0, Qt::UserRole).toString() : QString(); pc->clear(); auto add = [this](QStringList t, const char *ic, const QString &p) { auto i = new QTreeWidgetItem(pc, t); i->setIcon(0, icon(ic)); i->setData(0, Qt::UserRole, p); };
        add({S("IDS_PERSONAL"), TR("Folder plików")}, "shell235", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)); add({TR("Katalog użytkownika ") + qEnvironmentVariable("USER"), TR("Folder plików")}, "shell4", QDir::homePath());
        disks = dk->list();
        for (auto &d : disks) { bool m = !d.mount.isEmpty(); QString t = S(d.typeId()); if (d.locked) t += TR(", zaszyfrowany"); else if (!m && !d.empty) t += TR(", niezamontowany"); add({d.name(), t, d.empty ? QString() : humanSize(d.size), m ? humanSize(d.free) : QString()}, d.icon(), "disk:" + (d.path.isEmpty() ? d.mount : d.path)); }
        add({S("IDS_CONTROLPANEL"), TR("Folder systemowy")}, "shell137", "control:");
        for (int i = 0; i < pc->topLevelItemCount(); i++) if (pc->topLevelItem(i)->data(0, Qt::UserRole).toString() == was) pc->setCurrentItem(pc->topLevelItem(i));
    }
    Disk diskOf(QTreeWidgetItem *i) const { QString p = i ? i->data(0, Qt::UserRole).toString().mid(5) : QString(); for (auto &d : disks) if (!p.isEmpty() && p == (d.path.isEmpty() ? d.mount : d.path)) return d; return {}; }
    // brak uprawnień: udisksctl w wierszu poleceń sam zapyta o hasło administratora, a lista odświeży się po zmianie
    void diskError(const QString &e, const QString &what, const QString &dev) { if (e == "auth" && what.isEmpty()) QMessageBox::critical(this, TR("Eksplorator"), TR("Brak uprawnień do sterowania napędem.")); else if (e == "auth") launch("cmd udisksctl " + what + " -b " + dev); else QMessageBox::critical(this, TR("Eksplorator"), e); }
    void openDisk(const Disk &d, bool show = true) {
        if (d.dev.isEmpty()) return; if (!d.mount.isEmpty()) { go(d.mount); return; } if (d.empty) { statusBar()->showMessage(TR("Wysuwanie lub zamykanie tacki napędu…")); dk->tray(d, [=, this](QString e, QString m) { if (!e.isEmpty()) diskError(e, "", d.dev); else statusBar()->showMessage(m); }); return; }
        QPointer<Explorer> me(this);
        dk->open(d, this, true, [=, this](QString e, QString m) { if (!me || e == "cancel") return; if (!e.isEmpty()) diskError(e, d.locked ? "unlock" : "mount", d.dev); else if (show && !m.isEmpty()) go(m); });
    }
    void closeDisk(const Disk &d, bool eject) {
        if (!d.mount.isEmpty() && (cur == d.mount || cur.startsWith(d.mount + "/"))) go("computer:");
        auto done = [=, this](QString e, QString) { if (!e.isEmpty()) diskError(e, eject ? "power-off" : "unmount", d.dev); else if (eject && !d.optical) QMessageBox::information(this, TR("Eksplorator"), TR("Możesz bezpiecznie odłączyć ") + d.name().section(" (", 0, 0) + "."); };
        if (eject) dk->eject(d, done); else dk->unmount(d, done);
    }
    void diskMenu(QTreeWidgetItem *i, QPoint g) {
        QMenu m(this); if (!i) { m.addAction(TR("&Odśwież"), this, [this] { go(cur, false); }); auto am = m.addAction(TR("&Automatycznie montuj dyski wymienne")); am->setCheckable(true); cfg().sync(); am->setChecked(cfg().value("disks/automount", true).toBool()); connect(am, &QAction::toggled, this, [](bool b) { cfg().setValue("disks/automount", b); cfg().sync(); }); m.exec(g); return; }
        m.setDefaultAction(m.addAction(TR("&Otwórz"), this, [=, this] { emit pc->itemActivated(i, 0); })); Disk d = diskOf(i);
        if (!d.path.isEmpty()) {
            bool open = !d.mount.isEmpty(), un = open ? d.canUnmount() : !d.crypto.isEmpty(), ej = !d.drive.isEmpty() && (d.optical || d.removable) && (d.ejectable || d.powerOff) && (!open || d.canUnmount());
            if ((!open && !d.empty) || un || ej) m.addSeparator();
            if (!open && !d.empty) m.addAction(d.locked ? TR("Od&blokuj i zamontuj") : TR("Za&montuj"), this, [=, this] { openDisk(d, false); });
            if (un) m.addAction(open ? TR("O&dmontuj") : TR("Za&blokuj"), this, [=, this] { closeDisk(d, false); });
            if (ej) m.addAction(d.empty ? TR("Wysuń lub &zamknij tackę") : d.optical ? TR("&Wysuń") : TR("&Bezpiecznie odłącz"), this, [=, this] { if (d.empty) openDisk(d); else closeDisk(d, true); });
            QString lu = d.uuid; if (!d.crypto.isEmpty()) lu = dk->uuidOf(d.crypto); bool enc = d.locked || !d.crypto.isEmpty(), sv = enc && Secrets::hasDiskPass(lu);
            if (!d.uuid.isEmpty() && !d.optical && d.mount != "/") { m.addSeparator(); auto am = m.addAction(TR("Montuj &automatycznie")); am->setCheckable(true); Disk box = d; box.uuid = lu; am->setChecked(autoMount(box)); connect(am, &QAction::toggled, this, [d, box](bool b) { setAutoMount(d, b); setAutoMount(box, b); }); }   // odblokowany dysk: wybór dotyczy też szyfrowanej partycji
            if (sv) m.addAction(TR("&Zapomnij hasło"), this, [this, lu] { if (QMessageBox::question(this, TR("Zaszyfrowany dysk"), TR("Usunąć zapisane hasło tego dysku z pęku kluczy?")) == QMessageBox::Yes) Secrets::forgetDiskPass(lu); });
        }
        m.exec(g);
    }
    QStringList sel() { QStringList r; if (virt()) return r; for (auto &i : tv->selectionModel()->selectedIndexes()) if (i.column() == 0 && i.parent() == tv->rootIndex()) r << md->filePath(i); r.removeDuplicates(); return r; }
    void status() {
        if (stat) stat(); if (cur == "home:") return;
        if (cur == "control:") { statusBar()->showMessage(QString(TR("Obiektów: %1")).arg(cp->count())); info->setText(S("IDS_CONTROLPANEL")); return; }
        if (cur == "computer:") { statusBar()->showMessage(QString(TR("Obiektów: %1")).arg(pc->topLevelItemCount())); info->setText(S("IDS_MYCOMPUTER")); return; }
        auto s = sel(); qint64 b = 0; for (auto &p : s) if (QFileInfo(p).isFile()) b += QFileInfo(p).size();
        statusBar()->showMessage(s.isEmpty() ? QString(TR("Obiektów: %1")).arg(md->rowCount(tv->rootIndex())) : QString(TR("Zaznaczono obiektów: %1")).arg(s.size())); info->setText(b ? humanSize(b) : TR("Wolne: ") + humanSize(QStorageInfo(real(cur)).bytesAvailable()));
    }
    void newFolder() { if (cur.endsWith(':')) return; QString n = S("IDS_NEWFOLDER"), p = cur + "/" + n; for (int i = 2; QFileInfo::exists(p); i++) p = QString("%1/%2 (%3)").arg(cur, n).arg(i); if (!QDir().mkdir(p)) { QMessageBox::critical(this, TR("Błąd"), TR("Nie można utworzyć folderu. Odmowa dostępu.")); return; } auto i = md->index(p); view()->setCurrentIndex(i); view()->edit(i); }
    void newText() { QString n = TR("Nowy dokument tekstowy"), p = cur + "/" + n + ".txt"; for (int i = 2; QFileInfo::exists(p); i++) p = QString("%1/%2 (%3).txt").arg(cur, n).arg(i); QFile f(p); if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) { QMessageBox::critical(this, TR("Błąd"), TR("Nie można utworzyć pliku. Odmowa dostępu.")); return; } f.close(); auto i = md->index(p); view()->setCurrentIndex(i); view()->edit(i); }
    void askEmpty() { if (QMessageBox::question(this, S("IDS_RECYCLEBIN_FOLDER_NAME"), TR("Czy na pewno chcesz trwale usunąć wszystkie elementy z Kosza?")) == QMessageBox::Yes) emptyTrash(); }
    void rename() { if (!cur.endsWith(':') && view()->currentIndex().isValid()) view()->edit(view()->currentIndex().siblingAtColumn(0)); }
    void del() {
        auto s = sel(); if (s.isEmpty()) return; bool tr = cur == "trash:" || cur.startsWith(trashFiles());
        QString q = s.size() == 1 ? S("IDS_DELETEITEM_TEXT").replace("%1", QFileInfo(s[0]).fileName()) : S("IDS_DELETEMULTIPLE_TEXT").replace("%1", QString::number(s.size())); if (tr) q += TR("\n\nElementy zostaną usunięte trwale.");
        if (QMessageBox::question(this, S("IDS_DELETEITEM_CAPTION"), q) != QMessageBox::Yes) return; bool ok = true;
        for (auto &p : s) if (tr) { ok &= QFileInfo(p).isDir() && !QFileInfo(p).isSymLink() ? QDir(p).removeRecursively() : QFile::remove(p); QFile::remove(trashInfo() + "/" + QFileInfo(p).fileName() + ".trashinfo"); } else ok &= QFile::moveToTrash(p);
        if (ok) playSound("ReactOS_Recycle.wav"); else QMessageBox::critical(this, TR("Błąd"), TR("Nie udało się usunąć niektórych elementów. Odmowa dostępu."));
    }
    void restore() { for (auto &p : sel()) { QString n = QFileInfo(p).fileName(), inf = trashInfo() + "/" + n + ".trashinfo"; QFile f(inf); if (!f.open(QIODevice::ReadOnly)) continue; for (auto &l : f.readAll().split('\n')) if (l.startsWith("Path=")) { QString d = QUrl::fromPercentEncoding(l.mid(5)); QDir().mkpath(QFileInfo(d).path()); if (QFile::rename(p, d)) QFile::remove(inf); else QMessageBox::warning(this, TR("Kosz"), TR("Nie można przywrócić: ") + d); } } }
    void clip(bool cut) { auto s = sel(); if (s.isEmpty()) return; auto m = new QMimeData; QList<QUrl> u; QByteArray g = cut ? "cut" : "copy"; for (auto &p : s) { u << QUrl::fromLocalFile(p); g += "\n" + u.last().toEncoded(); } m->setUrls(u); m->setData("x-special/gnome-copied-files", g); QApplication::clipboard()->setMimeData(m); }
    void paste() {
        auto m = QApplication::clipboard()->mimeData(); if (!m || !m->hasUrls() || cur.endsWith(':')) return; bool cut = m->data("x-special/gnome-copied-files").startsWith("cut");
        for (auto &u : m->urls()) {
            if (!u.isLocalFile()) continue; QFileInfo f(u.toLocalFile()); QString d = cur + "/" + f.fileName(); if (cut && QFileInfo(d) == f) continue;
            if ((QFileInfo(cur).canonicalFilePath() + "/").startsWith(f.canonicalFilePath() + "/") && f.isDir()) { QMessageBox::critical(this, S("IDS_COPYERRORTITLE"), S("IDS_COPYERRORSUBFOLDER").replace("%s", f.fileName())); continue; }
            for (int i = 1; QFileInfo::exists(d); i++) d = cur + "/" + (i > 1 ? QString(TR("Kopia (%1) %2")).arg(i).arg(f.fileName()) : TR("Kopia ") + f.fileName());
            auto p = new QProcess(this); p->setProcessChannelMode(QProcess::MergedChannels); connect(p, &QProcess::finished, this, [=, this](int c) { if (c) QMessageBox::critical(this, S("IDS_COPYERRORTITLE"), p->readAll()); p->deleteLater(); });
            p->start(cut ? "mv" : "cp", cut ? QStringList{"-n", "--", f.filePath(), d} : QStringList{"-a", "--", f.filePath(), d});
        }
        if (cut) QApplication::clipboard()->clear();
    }
    void props() { auto s = sel(); if (!s.isEmpty()) properties(s[0], this); else if (virt()) launch("winver"); else properties(real(cur), this); }
    void context(QPoint g) {
        QMenu m(this); auto s = sel(); bool tr = cur == "trash:";
        if (!s.isEmpty()) {
            if (tr) { m.setDefaultAction(m.addAction(TR("&Przywróć"), this, [this] { restore(); })); m.addAction(TR("&Usuń"), this, [this] { del(); }); }
            else {
                m.setDefaultAction(m.addAction(TR("&Otwórz"), this, [=, this] { for (auto &p : s) if (QFileInfo(p).isDir() && s.size() == 1) go(p); else openPath(p); }));
                extractMenu(&m, s); if (s.size() == 1) openWithMenu(&m, s[0]);
                m.addSeparator(); m.addAction(TR("Wy&tnij"), this, [this] { clip(true); }); m.addAction(TR("&Kopiuj"), this, [this] { clip(false); }); m.addSeparator(); m.addAction(TR("&Usuń"), this, [this] { del(); }); m.addAction(TR("Z&mień nazwę"), this, [this] { rename(); });
            }
            m.addSeparator(); m.addAction(TR("&Właściwości"), this, [this] { props(); });
        } else {
            if (tr) m.addAction(TR("&Opróżnij Kosz"), this, [this] { askEmpty(); });
            else {
                auto vm = m.addMenu(TR("&Widok")); Menus vx; vx.build(vm, "shell32", "MENU_001", false); vx.on("FCIDM_SHVIEW_BIGICON", [this] { view(32); }); vx.on("FCIDM_SHVIEW_SMALLICON", [this] { view(16); }); vx.on("FCIDM_SHVIEW_LISTVIEW", [this] { view(0); }); vx.on("FCIDM_SHVIEW_REPORTVIEW", [this] { view(-1); });
                m.addAction(TR("&Odśwież"), this, [this] { go(cur, false); }); m.addSeparator(); m.addAction(TR("Wkl&ej"), this, [this] { paste(); })->setEnabled(QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls()); m.addSeparator();
                auto n = m.addMenu(S("FCIDM_SHVIEW_NEW")); n->addAction(icon("shell4"), S("FCIDM_SHVIEW_NEWFOLDER"), this, [this] { newFolder(); }); n->addAction(icon("shell152"), TR("&Dokument tekstowy"), this, [this] { newText(); });
                m.addAction(TR("Otwórz wiersz poleceń tutaj"), this, [this] { launch("cmd", cur); }); m.addSeparator(); m.addAction(TR("&Właściwości"), this, [this] { props(); });
            }
        }
        if (extra) extra(&m, s);
        m.exec(g);
    }
};
#include "motion.h"
#include "files.h"
#include "settings11.h"

static bool panel11() { return settings11::chosen(); }
static void panelWatch(QWidget *e, std::function<void()> f) { settings11::watch(e, f); }
int explorerMain(const QStringList &a) {
    if (a.value(0) == "--empty-trash") { if (QMessageBox::question(nullptr, S("IDS_RECYCLEBIN_FOLDER_NAME"), TR("Czy na pewno chcesz trwale usunąć wszystkie elementy z Kosza?")) == QMessageBox::Yes) emptyTrash(); return 0; }
    QString p = a.value(0, "computer:"); if (p.startsWith("file://")) p = QUrl(p).toLocalFile();
    if (p == "control:" && settings11::chosen()) return settings11::run();
    if (cfg().value("explorer/style").toString() == "files") { (new motion::Driver)->install(); files::Window w; w.begin(p); w.show(); return qApp->exec(); }
    Explorer e; e.go(p); if (e.cur.isEmpty()) return 1; e.show(); return qApp->exec();
}
#include "explorer.moc"
