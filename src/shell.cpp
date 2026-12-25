// Powłoka: pulpit, pasek zadań, menu Start, obszar powiadomień (na podstawie base/shell/explorer).
#include <QVariantAnimation>
#include "model3d.h"
#include "disks.h"
#include "toplevels.h"
#include "skin.h"
#include <LayerShellQt/Window>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStyledItemDelegate>
#include <unistd.h>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandwindow_p.h>
using namespace ros;
using LW = LayerShellQt::Window;

static LW *layer(QWidget *w, LW::Layer l, const char *scope) {
    w->winId(); auto x = LW::get(w->windowHandle());
    x->setLayer(l); x->setScope(scope); return x;
}
static QString browser() { return QStandardPaths::findExecutable("firefox-esr").isEmpty() ? "firefox" : "firefox-esr"; }   // Debian / Ubuntu
static QString desktopDir() { return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation); }
static QString trashDir() { return QDir::homePath() + "/.local/share/Trash/files"; }

// ------------------------------------------------------------------ okna dialogowe
void runDialog() {
    Dialog d("shell32", "IDD_RUN");
    d.setWindowIcon(icon("shell25")); d.get<QLabel>("IDC_RUNDLG_ICON")->setPixmap(icon("shell25").pixmap(32));
    for (auto l : d.findChildren<QLabel *>()) if (l->text().contains("system AtomDE")) l->setText(l->text().replace("system AtomDE", "system"));
    auto c = d.get<QComboBox>("IDC_RUNDLG_EDITPATH");
    QStringList h = cfg().value("runHistory").toStringList(); c->addItems(h); c->setCurrentText(h.value(0)); c->lineEdit()->selectAll();
    d.press("12288", [&] { QString f = QFileDialog::getOpenFileName(&d, strip(str("shell32", "IDS_OPEN_VERB"))); if (!f.isEmpty()) c->setCurrentText(f); });
    d.press("IDOK", [&] {
        QString t = c->currentText().trimmed(); if (t.isEmpty()) return;
        QString p = t.startsWith('~') ? QDir::homePath() + t.mid(1) : t;
        if (p.contains("://") || (p.startsWith('/') && QFileInfo(p).exists())) openPath(p);
        else if (!launch(t.endsWith(".exe") ? t.chopped(4) : t)) { QMessageBox::critical(&d, t, str("shell32", "IDS_INVALID_PROGRAM")); return; }
        h.removeAll(t); h.prepend(t); while (h.size() > 12) h.removeLast(); cfg().setValue("runHistory", h); cfg().sync();
        d.accept();
    });
    d.exec();
}
void shutdownDialog(bool atLogon) {
    Dialog d("shell32", "IDD_SHUTDOWN"); d.setWindowTitle(TR("Zamykanie systemu")); d.setWindowIcon(icon("shell28"));
    auto c = d.get<QComboBox>("8224"); auto l = d.get<QLabel>("8225");
    QStringList help = {TR("Kończy sesję i zamyka wszystkie programy."), TR("Kończy sesję i zamyka system, aby można było bezpiecznie wyłączyć zasilanie."), TR("Kończy sesję, zamyka system i uruchamia go ponownie.")};
    c->addItems({TR("Wyloguj ") + qEnvironmentVariable("USER"), TR("Zamknij system"), TR("Uruchom ponownie")});
    if (atLogon) { c->removeItem(0); help.removeFirst(); help[0] = TR("Zamyka system, aby można było bezpiecznie wyłączyć zasilanie."); help[1] = TR("Zamyka system i uruchamia go ponownie."); }
    QObject::connect(c, &QComboBox::currentIndexChanged, l, [=](int i) { l->setText(help.value(i)); });
    c->setCurrentIndex(atLogon ? 0 : 1); l->setText(help.value(c->currentIndex())); d.get<QPushButton>("IDHELP")->setEnabled(false);
    if (d.exec() != QDialog::Accepted) return;
    QString w = c->currentText();
    if (w.startsWith(TR("Wyloguj"))) QProcess::startDetached("labwc", {"--exit"});
    else QProcess::startDetached("systemctl", {w == TR("Zamknij system") ? "poweroff" : "reboot"});
}
// krawędź ekranu z paskiem zadań, jak w ReactOS (ABE_*): shell.conf [taskbar] position
static const QStringList kEdges{"bottom", "top", "left", "right"};
int taskbarPos() { return qMax(0, int(kEdges.indexOf(cfg().value("taskbar/position", "bottom").toString()))); }
void taskbarProperties() {
    QDialog d; d.setWindowTitle(TR("Właściwości: pasek zadań i menu Start")); d.setWindowIcon(icon("shell40"));
    auto v = new QVBoxLayout(&d); auto tabs = new QTabWidget; v->addWidget(tabs); v->setContentsMargins(7, 7, 7, 7);
    QHash<QString, QCheckBox *> cb;
    auto page = [&](const char *id) { auto w = new QWidget; fill(w, "explorer", id); w->setFixedSize(dialogSize("explorer", id)); return w; };
    auto p1 = page("IDD_TASKBARPROP_TASKBAR"), p2 = page("IDD_TASKBARPROP_NOTIFY");
    tabs->addTab(p1, TR("Pasek zadań")); tabs->addTab(p2, TR("Pasek powiadomień"));
    // ---- motywy paska z RetroBar: lista i podgląd rysowany tym samym kodem co pasek
    auto p3 = new QWidget; p3->setFixedSize(p1->size()); tabs->addTab(p3, TR("Motyw paska"));
    auto v3 = new QVBoxLayout(p3); v3->setContentsMargins(8, 8, 8, 8);
    auto skinBox = new QComboBox; skinBox->addItem(TR("Motyw systemu (ReactOS)"), QString()); skinBox->addItem(Theme::title(Theme::liberDarkName()), "@liber-dark"); skinBox->addItem(Theme::title(Theme::liberName()), "@liber-light");
    for (auto &[n, dir] : Skin::list()) skinBox->addItem(n, dir);
    skinBox->setCurrentIndex(qMax(0, skinBox->findData(cfg().value("taskbar/skin").toString())));
    auto prev = new QLabel; prev->setFrameShape(QFrame::StyledPanel);
    auto info = new QLabel(TR("Motywy pochodzą z projektu RetroBar (github.com/dremin/RetroBar, licencja Apache 2.0). Styl LiberNT: github.com/LiberNT/LiberNT, GPL.")); info->setWordWrap(true);
    v3->addWidget(new QLabel(TR("&Wygląd paska zadań:"))); v3->addWidget(skinBox); v3->addSpacing(6); v3->addWidget(prev); v3->addStretch(); v3->addWidget(info);
    static_cast<QLabel *>(v3->itemAt(0)->widget())->setBuddy(skinBox);
    auto posBox = new QComboBox; posBox->addItems({TR("Dół ekranu"), TR("Góra ekranu"), TR("Lewa krawędź"), TR("Prawa krawędź")}); posBox->setCurrentIndex(taskbarPos()); auto pl = new QLabel(TR("&Położenie na ekranie:")); pl->setBuddy(posBox); v3->insertWidget(4, pl); v3->insertWidget(5, posBox);
    auto side = new QCheckBox(TR("Panel &boczny w prawym górnym rogu ekranu")); side->setChecked(cfg().value("sidepanel/enabled", true).toBool()); cb["sidepanel/enabled"] = side; v3->insertSpacing(6, 6); v3->insertWidget(7, side);
    auto easy = new QCheckBox(TR("&Tryb ułatwiony: kliknięcie kafelka otwiera jego opcje")); easy->setChecked(cfg().value("sidepanel/easy", false).toBool()); cb["sidepanel/easy"] = easy; v3->insertWidget(8, easy); easy->setEnabled(side->isChecked()); QObject::connect(side, &QCheckBox::toggled, easy, &QWidget::setEnabled);
    auto preview = [=] {
        int w = p3->width() - 18, h = 30; QPixmap pm(w, h); pm.fill(Qt::transparent); QPainter p(&pm);
        QString dir = skinBox->currentData().toString();
        if (int k = dir == "@liber-dark" ? 1 : dir == "@liber-light" ? 0 : dir.isEmpty() && Theme::get().liber() ? int(Theme::get().dark()) : -1; k >= 0) {
            p.fillRect(pm.rect(), Theme::get().sys("background", {33, 87, 141})); liber::panel(&p, pm.rect(), k); liber::start(&p, QRect(0, 0, 40, h), k, 1); QStringList ic{"shell46", "shell14", "shell152"};
            for (int i = 0; i < 3; i++) { QRect r(42 + i * 34, 0, 34, h); liber::task(&p, r, k, i == 0, false, false, i < 2); icon(ic[i]).paint(&p, QRect(r.x() + 9, 7, 16, 16)); }
            p.setPen(liber::text(k)); p.setFont(Theme::get().font("TaskBand::Toolbar")); p.drawText(QRect(w - 80, 0, 44, h), Qt::AlignCenter, "12:00"); liber::glyph("alert", k).paint(&p, QRect(w - 30, 7, 16, 16));
        } else if (dir.isEmpty()) {   // motyw ReactOS
            auto &t = Theme::get(); if (!t.draw(&p, pm.rect(), "TaskBar.BackgroundBottom")) p.fillRect(pm.rect(), QColor(0, 80, 135));
            int sw = qMax(43, t.partSize("Start::Button").width()) + 4; t.draw(&p, QRect(0, 0, sw, h), "Start::Button", 1);
            t.draw(&p, QRect(sw + 6, 2, 120, h - 3), "TaskBand::Toolbar.Button", 5); t.draw(&p, QRect(sw + 128, 2, 120, h - 3), "TaskBand::Toolbar.Button", 1);
            t.draw(&p, QRect(w - 60, 0, 60, h), "TrayNotifyHoriz::TrayNotify.Background");
            p.setPen(t.color("TaskBand::Toolbar", "textcolor", Qt::white)); p.setFont(t.font("TaskBand::Toolbar"));
            p.drawText(QRect(sw + 12, 0, 110, h), Qt::AlignVCenter, TR("Mój komputer")); p.drawText(QRect(sw + 134, 0, 110, h), Qt::AlignVCenter, TR("Notatnik"));
            p.setPen(t.color("TrayNotify::Clock", "textcolor", Qt::white)); p.drawText(QRect(w - 60, 0, 60, h), Qt::AlignCenter, "12:00");
        } else {
            Skin sk; sk.load(dir); sk.taskbar(&p, pm.rect());
            int sw = sk.startWidth(h); sk.start(&p, QRect(0, 0, sw, h), 1);
            QStringList names{TR("Mój komputer"), TR("Notatnik")};
            for (int i = 0; i < 2; i++) {
                QRect r(sw + 6 + i * 124, 2, 120, h - 4); QColor fg = sk.taskButton(&p, r, i == 0, false, false);
                QFont f = sk.font(8); f.setBold(i == 0); p.setFont(f); p.setPen(fg); p.drawText(r.adjusted(8, 0, -4, 0), Qt::AlignVCenter, names[i]);
            }
            sk.tray(&p, QRect(w - 60, 0, 60, h)); p.setFont(sk.font(8)); p.setPen(sk.clock()); p.drawText(QRect(w - 60, 0, 60, h), Qt::AlignCenter, "12:00");
        }
        p.end(); prev->setPixmap(pm);
    };
    QObject::connect(skinBox, &QComboBox::currentIndexChanged, p3, preview); preview();
    auto bind = [&](QWidget *p, const char *id, const char *key, bool def) { auto c = p->findChild<QCheckBox *>(id); c->setEnabled(true); c->setChecked(cfg().value(key, def).toBool()); cb[key] = c; };
    for (auto p : {p1, p2}) for (auto w : p->findChildren<QWidget *>()) if (qobject_cast<QAbstractButton *>(w)) w->setEnabled(false);
    bind(p1, "IDC_TASKBARPROP_LOCK", "taskbar/locked", true); bind(p1, "IDC_TASKBARPROP_GROUP", "taskbar/group", true); bind(p1, "IDC_TASKBARPROP_SHOWQL", "taskbar/quickLaunch", true); bind(p1, "IDC_TASKBARPROP_ONTOP", "taskbar/onTop", true);
    bind(p2, "IDC_TASKBARPROP_CLOCK", "taskbar/clock", true); bind(p2, "IDC_TASKBARPROP_SECONDS", "taskbar/seconds", false); bind(p2, "IDC_TASKBARPROP_DESKTOP", "taskbar/showDesktop", true);
    p1->findChild<QLabel *>("IDC_TASKBARPROP_TASKBARBITMAP")->setPixmap(bmp("explorer146")); p2->findChild<QLabel *>("IDC_TASKBARPROP_NOTIFICATIONBITMAP")->setPixmap(bmp("explorer154"));
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); v->addWidget(bb);
    auto save = [&] { for (auto i = cb.begin(); i != cb.end(); ++i) cfg().setValue(i.key(), i.value()->isChecked()); cfg().setValue("taskbar/skin", skinBox->currentData().toString()); cfg().setValue("taskbar/position", kEdges[posBox->currentIndex()]); cfg().sync(); };
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] { save(); d.accept(); }); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, &d, save);
    v->setSizeConstraint(QLayout::SetFixedSize); d.exec();
}

// ------------------------------------------------------------------ pulpit
class IconDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize cell{90, 84}; std::function<QPixmap(const QString &, int)> solid;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return cell - QSize(6, 4); }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override {
        bool sel = o.state & QStyle::State_Selected;
        const int z = o.decorationSize.width(); QRect ir(o.rect.center().x() - z / 2, o.rect.top() + 6, z, z); const qreal dpr = p->device()->devicePixelRatioF();
        QPixmap pm = i.data(Qt::DecorationRole).value<QIcon>().pixmap(QSize(z, z), dpr, sel ? QIcon::Selected : QIcon::Normal); if (solid) if (QPixmap s = solid(i.data(Qt::UserRole).toString(), z); !s.isNull()) pm = s; QSizeF ps = pm.deviceIndependentSize();
        if (!pm.isNull()) {   // ikony ReactOS mają najwyżej 48 px: większe powstają przez powiększenie
            if (qMax(ps.width(), ps.height()) < z) { pm = pm.scaled(QSize(z, z) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation); pm.setDevicePixelRatio(dpr); ps = pm.deviceIndependentSize(); }
            p->drawPixmap(QPointF(ir.x() + qRound((z - ps.width()) / 2), ir.y() + qRound((z - ps.height()) / 2)), pm);
        }
        QFont f = Theme::get().font("sysmetrics", "icontitlefont"); p->setFont(f);
        QTextOption to(Qt::AlignHCenter); to.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        QRect tr = o.rect.adjusted(2, z + 10, -2, 0); QString t = i.data().toString();
        if (sel) { QRect b = p->fontMetrics().boundingRect(tr, Qt::AlignHCenter | Qt::TextWordWrap, t).adjusted(-3, -1, 3, 1); p->fillRect(b & o.rect, QColor(0, 102, 214)); }
        else { p->setPen(QColor(0, 0, 0, 200)); p->drawText(QRectF(tr.translated(1, 1)), t, to); }
        p->setPen(Qt::white); p->drawText(QRectF(tr), t, to);
    }
};
class Desktop : public QListWidget {
public:
    QPixmap wall; QColor back; QFileSystemWatcher fw; QString key;
    // ---- położenie ikon: komórki siatki zapisane w shell.conf [desktop] icons = "kolumna wiersz cel"
    QListWidgetItem *pressed = nullptr; QPoint pressAt; bool dragging = false; QHash<QListWidgetItem *, QPoint> startCell;
    static QString itemKey(QListWidgetItem *i) { return i->data(Qt::UserRole).toString(); }
    // pulpit zajmuje cały ekran (także pod paskiem i pod programem w panelu bocznym), a ikony omijają pasek (under: grubość paska przy krawędziach)
    LW *ls = nullptr; QMargins under; std::function<void()> wallChanged;
    void setUnder(QMargins m) { if (m == under) return; under = m; placeItems(); reload(); }
    int cols() const { return qMax(1, (viewport()->width() - under.left() - under.right()) / gridSize().width()); }
    int rows() const { return qMax(1, (viewport()->height() - under.top() - under.bottom()) / gridSize().height()); }
    QPoint cellPos(QPoint c) const { return QPoint(under.left() + c.x() * gridSize().width(), under.top() + c.y() * gridSize().height()); }
    QPoint cellAt(QPoint p) const { p -= QPoint(under.left(), under.top()); return QPoint(qBound(0, p.x() / gridSize().width(), cols() - 1), qBound(0, p.y() / gridSize().height(), rows() - 1)); }
    QHash<QString, QPoint> savedCells() const {
        QHash<QString, QPoint> r; for (auto &l : cfg().value("desktop/icons").toStringList()) { auto a = l.section(' ', 0, 0), b = l.section(' ', 1, 1); QString k = l.section(' ', 2); if (!k.isEmpty()) r[k] = QPoint(a.toInt(), b.toInt()); } return r;
    }
    QHash<QListWidgetItem *, QPoint> cells;
    void placeItems() {   // zapisane pozycje, reszta na pierwsze wolne miejsce (z góry na dół, od lewej)
        if (!count()) return; auto saved = savedCells(); cells.clear(); QSet<QPair<int, int>> used; QList<QListWidgetItem *> rest;
        for (int i = 0; i < count(); i++) { auto it = item(i); auto c = saved.value(itemKey(it), QPoint(-1, -1));
            if (c.x() >= 0) { c = QPoint(qMin(c.x(), cols() - 1), qMin(c.y(), rows() - 1)); if (!used.contains({c.x(), c.y()})) { used.insert({c.x(), c.y()}); cells[it] = c; continue; } }
            rest << it; }
        int k = 0; for (auto it : rest) { QPoint c; do { c = QPoint(k / rows(), k % rows()); k++; } while (used.contains({c.x(), c.y()}) && k < 10000); used.insert({c.x(), c.y()}); cells[it] = c; }
        for (auto it = cells.begin(); it != cells.end(); ++it) setPositionForIndex(cellPos(it.value()), indexFromItem(it.key()));
    }
    void saveCells() { QStringList l; QSet<QString> here; for (int i = 0; i < count(); i++) here << itemKey(item(i)); auto old = savedCells();
        for (auto it = old.begin(); it != old.end(); ++it) if (it.key().startsWith("cmd:") && !here.contains(it.key())) l << QString("%1 %2 %3").arg(it.value().x()).arg(it.value().y()).arg(it.key());   // ukryte ikony systemowe pamiętają miejsce
        for (auto it = cells.begin(); it != cells.end(); ++it) l << QString("%1 %2 %3").arg(it.value().x()).arg(it.value().y()).arg(itemKey(it.key())); cfg().setValue("desktop/icons", l); cfg().sync(); }
    void doItemsLayout() override { QListWidget::doItemsLayout(); placeItems(); }
    // krótkie wsunięcie ikony na miejsce w siatce (120 ms, łagodne zwolnienie)
    void glide(QListWidgetItem *it, QPoint to) {
        QPersistentModelIndex ix = indexFromItem(it); QPoint from = rectForIndex(ix).topLeft();
        if (from == to) return;
        if (!animationsOn()) return setPositionForIndex(to, ix);
        auto a = new QVariantAnimation(this); a->setStartValue(from); a->setEndValue(to); a->setDuration(120); a->setEasingCurve(QEasingCurve::OutCubic);
        connect(a, &QVariantAnimation::valueChanged, this, [this, ix](const QVariant &v) { if (ix.isValid() && !dragging) setPositionForIndex(v.toPoint(), ix); });
        a->start(QAbstractAnimation::DeleteWhenStopped);
    }
    void mousePressEvent(QMouseEvent *e) override { pressed = e->button() == Qt::LeftButton ? itemAt(e->position().toPoint()) : nullptr; pressAt = e->position().toPoint(); dragging = false; QListWidget::mousePressEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!pressed || !(e->buttons() & Qt::LeftButton)) return QListWidget::mouseMoveEvent(e);
        QPoint d = e->position().toPoint() - pressAt;
        if (!dragging) { if (d.manhattanLength() < QApplication::startDragDistance()) return; dragging = true; if (!pressed->isSelected()) { clearSelection(); pressed->setSelected(true); } startCell.clear(); for (auto it : selectedItems()) startCell[it] = cells.value(it); }
        // płynnie za kursorem (bez przyciągania), ale nie poza ekran
        QSize g = gridSize(); QRect area(under.left(), under.top(), cols() * g.width() - g.width(), rows() * g.height() - g.height());
        for (auto it = startCell.begin(); it != startCell.end(); ++it) { QPoint q = cellPos(it.value()) + d; q = QPoint(qBound(area.left(), q.x(), area.right()), qBound(area.top(), q.y(), area.bottom())); setPositionForIndex(q, indexFromItem(it.key())); }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (!dragging) { pressed = nullptr; return QListWidget::mouseReleaseEvent(e); }
        dragging = false; QSet<QPair<int, int>> taken; for (auto it = cells.begin(); it != cells.end(); ++it) if (!startCell.contains(it.key())) taken.insert({it.value().x(), it.value().y()});
        QPoint off = cellAt(cellPos(startCell.value(pressed)) + QPoint(gridSize().width() / 2, gridSize().height() / 2) + e->position().toPoint() - pressAt) - startCell.value(pressed);
        for (auto it = startCell.begin(); it != startCell.end(); ++it) {   // zajęte miejsce albo poza ekranem: ikona wraca na swoje
            QPoint c = it.value() + off; bool ok = c.x() >= 0 && c.y() >= 0 && c.x() < cols() && c.y() < rows() && !taken.contains({c.x(), c.y()});
            if (!ok) c = it.value(); taken.insert({c.x(), c.y()}); cells[it.key()] = c; glide(it.key(), cellPos(c));
        }
        pressed = nullptr; saveCells();
    }
    Desktop() {
        setAttribute(Qt::WA_TranslucentBackground); setWindowTitle(TR("Pulpit")); setFrameShape(NoFrame); setViewMode(IconMode); setFlow(TopToBottom); setWrapping(true); setMovement(Free); setDragEnabled(false); setResizeMode(Adjust);
        auto del = new IconDelegate(this); setItemDelegate(del); new m3::Peek(this, [](const QModelIndex &i) { return i.data(Qt::UserRole).toString(); }, [this] { return gridSize(); });
        del->solid = [stills = std::make_shared<m3::Stills>([this] { viewport()->update(); })](const QString &p, int z) { if (p.startsWith("cmd:")) return QPixmap(); return stills->get(QFileInfo(p), z); };
        setSelectionMode(ExtendedSelection); setEditTriggers(NoEditTriggers);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); viewport()->setAutoFillBackground(false);
        QDir().mkpath(desktopDir()); QDir().mkpath(trashDir());
        fw.addPaths({desktopDir(), trashDir()});
        connect(&fw, &QFileSystemWatcher::directoryChanged, this, [this] { refresh(); });
        connect(this, &QListWidget::itemActivated, this, [](QListWidgetItem *i) { openItem(i); });
        iconSettings(); reload();
    }
    // wielkość i widoczność ikon jak w Windows: shell.conf [desktop] iconSize (32, 48, 96), showIcons, computer, documents, recycle
    QString iconKey;
    static int iconPx() { int z = cfg().value("desktop/iconSize", 32).toInt(); return z >= 96 ? 96 : z >= 48 ? 48 : 32; }
    static bool shown(const char *k) { return cfg().value(QString("desktop/") + k, true).toBool(); }
    void iconSettings() {
        const int z = iconPx(); QString k = QString("%1 %2%3%4%5").arg(z).arg(shown("showIcons")).arg(shown("computer")).arg(shown("documents")).arg(shown("recycle")); if (k == iconKey) return; iconKey = k;
        QSize g(qMax(90, z + 24), z + 52); static_cast<IconDelegate *>(itemDelegate())->cell = g; setIconSize({z, z}); setGridSize(g); refresh();
    }
    void setIcon(const char *k, const QVariant &v) { cfg().setValue(QString("desktop/") + k, v); cfg().sync(); iconSettings(); }
    void wheelEvent(QWheelEvent *e) override {   // Ctrl + kółko: wielkość ikon
        if (!(e->modifiers() & Qt::ControlModifier) || !e->angleDelta().y()) return;
        const int z = iconPx(), n = e->angleDelta().y() > 0 ? (z == 32 ? 48 : 96) : (z == 96 ? 48 : 32); if (n != z) setIcon("iconSize", n);
    }
    static void openItem(QListWidgetItem *i) {
        QString t = i->data(Qt::UserRole).toString();
        if (t.startsWith("cmd:")) launch(t.mid(4)); else openPath(t);
    }
    void refresh() {
        pressed = nullptr; dragging = false; startCell.clear(); cells.clear(); clear(); if (!shown("showIcons")) return;
        auto add = [this](const QString &n, const QIcon &i, const QString &t) { auto x = new QListWidgetItem(i, n, this); x->setData(Qt::UserRole, t); x->setToolTip(t.startsWith("cmd:") ? n : t); };
        if (shown("computer")) add(str("shell32", "IDS_MYCOMPUTER"), icon("shell16"), "cmd:explorer computer:");
        if (shown("documents")) add(str("shell32", "IDS_PERSONAL"), icon("shell235"), "cmd:explorer " + QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
        bool full = !QDir(trashDir()).isEmpty();
        if (shown("recycle")) add(str("shell32", "IDS_RECYCLEBIN_FOLDER_NAME"), icon(full ? "shell33" : "shell32"), "cmd:explorer trash:");
        QFileIconProvider ip;
        for (auto &f : QDir(desktopDir()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name)) {
            QString n = f.fileName(); QIcon ic = icon(f.isDir() ? "shell4" : "shell1");
            if (f.suffix() == "desktop") {
                QFile q(f.filePath()); if (q.open(QIODevice::ReadOnly)) for (QString l : QString::fromUtf8(q.readAll()).split('\n')) { if (l.startsWith("Name=") || (!english() && l.startsWith("Name[pl]="))) n = l.mid(l.indexOf('=') + 1); if (l.startsWith("Icon=")) ic = entryIcon(l.mid(5)); }
            } else if (!f.isDir()) { QString m = QMimeDatabase().mimeTypeForFile(f).name(); ic = icon(m.startsWith("text/") ? "shell152" : m.startsWith("image/") ? "shell226" : m.startsWith("audio/") ? "shell225" : "shell1"); }
            add(n, ic, f.filePath());
        }
    }
    // ---- tapeta wideo: film gra osobny proces na warstwie tła, a pulpit przechodzi na warstwę wyżej i przestaje rysować obraz
    QProcess *film = nullptr; QStringList filmArgs; bool live = false, posing = false, covered = false; int crashes = 0;
    void setLive(bool on) { if (live == on) return; live = on; if (ls) ls->setLayer(on ? LW::LayerBottom : LW::LayerBackground); viewport()->update();
        if (auto w = windowHandle() ? dynamic_cast<QtWaylandClient::QWaylandWindow *>(windowHandle()->handle()) : nullptr) w->commit();   // zasłonięte okno nie dostaje klatek, więc Qt samo nie zatwierdziłoby zmiany warstwy
    }
    void cover(bool on) { if (covered == on) return; covered = on; tellFilm(); }   // pasek zadań bywa półprzezroczysty, więc pod zmaksymalizowanym oknem film zatrzymuje powłoka
    void tellFilm() { if (film) film->write("s" + QByteArray::number(qRound(lean * 10)) + "\n" + (covered ? "p" : "g")); }
    // program w panelu bocznym zasłania ekran z prawej: tapeta przesuwa się tak, żeby jej środek wypadał pośrodku wolnego miejsca (odsłonięty brzeg jest pod panelem)
    double lean = 0; int room = 0; QVariantAnimation leaning; QString mode;
    double leanTo() const { return mode == "tile" || mode == "stretch" ? 0 : room / 2.0; }
    void setLean(double v) { if (lean == v) return; lean = v; if (live) tellFilm(); else viewport()->update(); }
    void makeRoom(int px) {
        if (room == px) return; room = px; leaning.stop(); if (wallChanged) wallChanged(); if (!animationsOn()) return setLean(leanTo());
        if (!leaning.easingCurve().type()) { leaning.setEasingCurve(QEasingCurve::OutCubic); connect(&leaning, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { setLean(v.toDouble()); }); }
        leaning.setDuration(px ? 480 : 240); leaning.setStartValue(lean); leaning.setEndValue(leanTo()); leaning.start();   // powrót szybszy niż chowanie panelu, żeby brzeg nie wyszedł spod niego
    }
    QPixmap seen() const {   // tapeta tak, jak ją widać (szkło paska i menu Start)
        const double x = leanTo(); if (!x || wall.isNull()) return wall; QPixmap m(wall.size()); m.setDevicePixelRatio(wall.devicePixelRatio()); m.fill(back); QPainter p(&m); p.drawPixmap(QPointF(-x, 0), wall); return m;
    }
    void playFilm(const QStringList &a) {
        if (a == filmArgs) return; filmArgs = a; crashes = 0; startFilm();
    }
    void startFilm() {
        if (film) { film->disconnect(); film->kill(); film->waitForFinished(500); film->deleteLater(); film = nullptr; } setLive(false); if (filmArgs.isEmpty()) return;
        film = new QProcess(this); film->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        connect(film, &QProcess::readyReadStandardOutput, this, [this] { if (film->readAllStandardOutput().contains("gotowe")) { setLive(true); tellFilm(); } });
        connect(film, &QProcess::finished, this, [this](int c) { setLive(false); if (c != 3 && ++crashes < 4) QTimer::singleShot(1500, this, [this, f = film] { if (film == f) startFilm(); }); });   // zostaje nieruchomy kadr
        film->start(QCoreApplication::applicationFilePath(), QStringList{"wallvideo"} + filmArgs);
    }
    void reload() {
        iconSettings(); QString w = cfg().value("wallpaper", dataDir() + "/wallpaper/Mizu.png").toString(), m = cfg().value("wallpaperMode", "fill").toString(); mode = m;
        back = QColor(cfg().value("background", Theme::get().sys("background", {33, 87, 141}).name()).toString());
        if (isVideo(w) && QFile::exists(w)) {
            if (!vulkan()) playFilm({}); else if (width() >= 200) playFilm({w, m, QString::number(under.isNull() ? 0 : -1), screen()->name(), back.name()});
            QString p = videoPoster(w); if (p.isEmpty() && !posing) { posing = true; auto q = new QProcess(this); connect(q, &QProcess::finished, this, [this, q, w] { q->deleteLater(); if (!videoPoster(w).isEmpty()) { posing = false; reload(); } }); q->start(QCoreApplication::applicationFilePath(), {"wallvideo", "--poster", w}); } w = p; if (m == "tile") m = "fill";
        } else { posing = false; playFilm({}); }
        QString k = w + m + back.name() + QString::number(width()) + "x" + QString::number(height());
        if (leaning.state() != QAbstractAnimation::Running) setLean(leanTo());   // zmiana trybu tapety przy otwartym panelu
        if (k == key || width() < 200) return; key = k;
        qreal dpr = devicePixelRatioF(); QSize s = size() * dpr;
        wall = QPixmap(s); wall.fill(back);
        QImageReader rd(w); rd.setAutoTransform(true); QImage im = w.isEmpty() ? QImage() : rd.read();
        if (!im.isNull()) {
            QPainter p(&wall); p.setRenderHint(QPainter::SmoothPixmapTransform);
            if (m == "tile") p.drawTiledPixmap(wall.rect(), QPixmap::fromImage(im));
            else {
                QSize t = m == "center" ? im.size() : im.size().scaled(s, m == "stretch" ? Qt::IgnoreAspectRatio : m == "fit" ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding);
                p.drawImage(QRect(QPoint((s.width() - t.width()) / 2, (s.height() - t.height()) / 2), t), im);
            }
        }
        wall.setDevicePixelRatio(dpr); viewport()->update(); if (wallChanged) wallChanged();
    }
    void resizeEvent(QResizeEvent *e) override { QListWidget::resizeEvent(e); reload(); }
    void paintEvent(QPaintEvent *e) override { if (!live) { QPainter p(viewport()); if (lean) p.fillRect(viewport()->rect(), back); p.drawPixmap(QPointF(-lean, 0), wall); } QListWidget::paintEvent(e); }
    void contextMenuEvent(QContextMenuEvent *e) override {
        QMenu m(this); auto it = itemAt(e->pos());
        if (it) {
            QString t = it->data(Qt::UserRole).toString();
            QAction *o = m.addAction(TR("&Otwórz"), [=] { openItem(it); }); m.setDefaultAction(o);
            if (t.endsWith("trash:")) m.addAction(TR("Opróżnij &Kosz"), [] { launch("explorer --empty-trash"); })->setEnabled(!QDir(trashDir()).isEmpty());
            else if (!t.startsWith("cmd:")) {
                extractMenu(&m, {t}); openWithMenu(&m, t); m.addSeparator(); m.addAction(TR("&Usuń"), [t] { QFile::moveToTrash(t); playSound("ReactOS_Recycle.wav"); });
                m.addAction(TR("Z&mień nazwę"), [=, this] { bool ok; QFileInfo f(t); QString n = QInputDialog::getText(this, TR("Zmiana nazwy"), TR("Nowa nazwa:"), QLineEdit::Normal, f.fileName(), &ok); if (ok && !n.isEmpty() && !n.contains('/')) QFile::rename(t, f.path() + "/" + n); });
            } else if (t.endsWith("computer:")) { m.addSeparator(); m.addAction(strip(str("explorer", "IDS_PROPERTIES")), [] { launch("winver"); }); }
            m.exec(e->globalPos()); return;
        }
        auto vm = m.addMenu(TR("&Widok")); auto sg = new QActionGroup(vm);
        for (auto [t, z] : {std::pair<QString, int>(TR("&Duże ikony"), 96), std::pair<QString, int>(TR("Ś&rednie ikony"), 48), std::pair<QString, int>(TR("&Małe ikony"), 32)}) { auto a = vm->addAction(t, this, [this, z] { setIcon("iconSize", z); }); a->setCheckable(true); a->setChecked(z == iconPx()); a->setEnabled(shown("showIcons")); sg->addAction(a); }
        vm->addSeparator(); auto sa = vm->addAction(TR("&Pokaż ikony pulpitu"), this, [this] { setIcon("showIcons", !shown("showIcons")); }); sa->setCheckable(true); sa->setChecked(shown("showIcons"));
        m.addAction(TR("&Rozmieść ikony według nazwy"), this, [this] { cfg().remove("desktop/icons"); cfg().sync(); placeItems(); viewport()->update(); });
        m.addAction(TR("&Odśwież"), this, [this] { refresh(); }); m.addSeparator();
        m.addAction(TR("Wkl&ej"), [] { if (auto d = QApplication::clipboard()->mimeData()) for (auto &u : d->urls()) if (u.isLocalFile()) QProcess::startDetached("cp", {"-rn", u.toLocalFile(), desktopDir()}); })->setEnabled(QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls());
        m.addSeparator();
        auto n = m.addMenu(str("shell32", "FCIDM_SHVIEW_NEW"));
        auto uniq = [](QString base, QString ext) { QString p = desktopDir() + "/" + base + ext; for (int i = 2; QFile::exists(p); i++) p = QString("%1/%2 (%3)%4").arg(desktopDir(), base).arg(i).arg(ext); return p; };
        n->addAction(icon("shell4"), str("shell32", "FCIDM_SHVIEW_NEWFOLDER"), [=] { QDir().mkdir(uniq(str("shell32", "IDS_NEWFOLDER"), "")); });
        n->addAction(icon("shell152"), TR("&Dokument tekstowy"), [=] { QFile f(uniq(TR("Nowy dokument tekstowy"), ".txt")); f.open(QIODevice::WriteOnly); });
        m.addSeparator(); m.addAction(str("explorer", "IDS_PROPERTIES"), [] { launch("control desk"); });
        m.exec(e->globalPos());
    }
};

// ------------------------------------------------------------------ menu Start
class StartMenu : public QMenu {
public:
    QPixmap ban = Theme::get().flat() ? QPixmap() : bmp("startmenu");
    explicit StartMenu(QWidget *p) : QMenu(p) { setProperty("bigIcons", true); setContentsMargins(ban.width() + 1, 0, 0, 0); }
    void paintEvent(QPaintEvent *e) override {
        QMenu::paintEvent(e); QPainter p(this); QRect r; { int f = style()->pixelMetric(QStyle::PM_MenuPanelWidth); r = QRect(f, f, ban.width(), height() - 2 * f); }
        p.drawPixmap(QRect(r.left(), r.top(), r.width(), qMax(0, r.height() - ban.height())), ban, QRect(0, 0, ban.width(), 1));
        int h = qMin(ban.height(), r.height()); p.drawPixmap(QPoint(r.left(), r.bottom() - h + 1), ban, QRect(0, ban.height() - h, ban.width(), h));
    }
};

// ---- Alt+Tab jak w ReactOS (win32ss/user/user32/controls/appswitch.c): siatka ikon 7×3, zaznaczenie podwójną ramką,
// tytuł we wciśniętym polu pod spodem; puszczenie Alt przełącza, Esc anuluje
class AppSwitch : public QWidget {
public:
    enum { M = 8, IC = 32, IM = 4, IT = IC + 2 * IM, IS = IT + 2 * 4, TM = 4, B = 3, COLS = 7, ROWS = 3 };
    std::function<QList<Toplevel *>()> source; QList<QPointer<Toplevel>> wins; int sel = 0, nItems = 0, rows = 1; QTimer poll; QElapsedTimer shown; bool focused = false; LW *ls;
    AppSwitch() {
        setMouseTracking(true); ls = layer(this, LW::LayerOverlay, "alttab"); ls->setAnchors({}); ls->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
        poll.setInterval(25); QObject::connect(&poll, &QTimer::timeout, this, [this] { check(); });
    }
    int textH() const { return fontMetrics().height(); }
    int itemsW() const { return COLS * IS; }
    void step(bool back) {
        if (!isVisible()) {
            wins.clear(); for (auto t : source()) wins << t; if (wins.isEmpty()) return;
            sel = wins.size() > 1 ? (back ? wins.size() - 1 : 1) : 0;
            rows = qMin<int>(ROWS, (wins.size() + COLS - 1) / COLS); nItems = qMin<int>(wins.size(), rows * COLS);
            setFixedSize(itemsW() + 2 * M + 2 * B, rows * IS + 2 * M + textH() + 2 * TM + 2 * B);
            focused = false; shown.start(); show(); raise(); activateWindow(); poll.start(); update(); return;
        }
        move(back ? -1 : 1);
    }
    void move(int d) { int n = wins.size(); if (!n) return; sel = ((sel + d) % n + n) % n; update(); }
    void check() {   // Alt puszczony → przełącz (stan modyfikatorów przychodzi z wl_keyboard po wejściu fokusu)
        if (isActiveWindow()) focused = true;
        if ((focused || shown.elapsed() > 400) && !(QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier)) finish(true);
    }
    void finish(bool go) {
        poll.stop(); hide();
        if (go && sel >= 0 && sel < wins.size() && wins[sel]) wins[sel]->raise();
        wins.clear();
    }
    QRect itemRect(int i) const {
        int x = B + M + IS * (i % COLS) + 4, y = B + M + IS * (i / COLS) + 4;
        if (nItems < COLS) x += (itemsW() - nItems * IS) / 2;
        return QRect(x, y, IT, IT);
    }
    int shift() const { return sel >= nItems ? sel - nItems + 1 : 0; }
    int itemAt(QPoint p) const { for (int i = 0; i < nItems; i++) if (itemRect(i).contains(p)) return i + shift(); return -1; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); auto pal = palette();
        p.fillRect(rect(), pal.color(QPalette::Window));
        p.setPen(pal.color(QPalette::Shadow)); p.drawRect(rect().adjusted(0, 0, -1, -1));                    // WS_BORDER
        qDrawWinPanel(&p, rect().adjusted(1, 1, -1, -1), pal, false);                                        // WS_EX_DLGMODALFRAME
        for (int i = 0; i < nItems && i + shift() < wins.size(); i++) {
            QRect r = itemRect(i); auto t = wins[i + shift()];
            if (sel == i + shift()) { p.setPen(pal.color(QPalette::Highlight)); p.setBrush(Qt::NoBrush); p.drawRect(r.adjusted(0, 0, -1, -1)); p.drawRect(r.adjusted(1, 1, -2, -2)); }
            if (t) t->icon().paint(&p, QRect(r.x() + IM, r.y() + IM, IC, IC));
        }
        QRect tr(B + M, B + M + rows * IS, width() - 2 * (B + M), textH() + 2 * TM);
        qDrawWinButton(&p, tr, pal, true, nullptr);                                                          // DFCS_BUTTONPUSH | DFCS_PUSHED
        QString title = sel < wins.size() && wins[sel] ? wins[sel]->title : QString();
        p.setPen(pal.color(QPalette::ButtonText)); p.drawText(tr.adjusted(4, 0, -4, 0), Qt::AlignCenter, fontMetrics().elidedText(title, Qt::ElideRight, tr.width() - 8));
    }
    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) {
        case Qt::Key_Tab: move(1); break; case Qt::Key_Backtab: move(-1); break;
        case Qt::Key_Left: move(-1); break; case Qt::Key_Right: move(1); break;
        case Qt::Key_Up: move(-COLS); break; case Qt::Key_Down: move(COLS); break;
        case Qt::Key_Escape: finish(false); break;
        case Qt::Key_Return: case Qt::Key_Enter: finish(true); break;
        }
    }
    void keyReleaseEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Alt) finish(true); }
    void mouseMoveEvent(QMouseEvent *e) override { int i = itemAt(e->position().toPoint()); if (i >= 0 && i != sel) { sel = i; update(); } }
    void mouseReleaseEvent(QMouseEvent *e) override { int i = itemAt(e->position().toPoint()); if (i >= 0) { sel = i; finish(true); } }
};

#include "taskpeek.h"
class Taskbar;
class TaskButton : public QAbstractButton {
public:
    QList<Toplevel *> w; QString text, pin; QIcon pinIcon;   // pin: przypięty program (tylko pasek w stylu LiberNT), w puste = nieuruchomiony
    // przeciąganie wzdłuż paska: pasek dostaje położenie przycisku, a na końcu wiadomość, że go puszczono
    QString key; bool dragging = false; QPoint pressAt; std::function<void(QPoint)> dragged; std::function<void()> dropped; std::function<void(bool)> hover; QPropertyAnimation slide{this, "geometry"};
    explicit TaskButton(QWidget *p) : QAbstractButton(p) { setAttribute(Qt::WA_Hover); slide.setDuration(180); slide.setEasingCurve(QEasingCurve::OutCubic); }
    void put(const QRect &r, bool anim) {
        if (slide.state() == QAbstractAnimation::Running && slide.endValue().toRect() == r) return; slide.stop();
        if (!anim || !animationsOn() || !isVisible() || geometry() == r) { setGeometry(r); return; } slide.setStartValue(geometry()); slide.setEndValue(r); slide.start();
    }
    void enterEvent(QEnterEvent *e) override { QAbstractButton::enterEvent(e); if (hover) hover(true); } void leaveEvent(QEvent *e) override { QAbstractButton::leaveEvent(e); if (hover) hover(false); }
    void mousePressEvent(QMouseEvent *e) override { pressAt = e->position().toPoint(); QAbstractButton::mousePressEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!dragging) { if (!(e->buttons() & Qt::LeftButton) || !dragged || !isDown() || (e->position().toPoint() - pressAt).manhattanLength() < QApplication::startDragDistance()) return QAbstractButton::mouseMoveEvent(e); dragging = true; slide.stop(); setDown(false); raise(); }
        if (!(e->buttons() & Qt::LeftButton)) return drop();   // puszczenie przycisku nie dotarło
        dragged(mapToParent(e->position().toPoint()) - pressAt);
    }
    void drop() { dragging = false; update(); if (dropped) dropped(); }
    void mouseReleaseEvent(QMouseEvent *e) override { if (!dragging) return QAbstractButton::mouseReleaseEvent(e); if (e->button() == Qt::LeftButton) drop(); }   // upuszczenie nie jest kliknięciem
    bool active() const { for (auto t : w) if (t->active) return true; return false; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); auto &t = Theme::get(); bool on = active();
        if (int lb = liber::bar(); lb >= 0) {
            liber::task(&p, rect(), lb, on, underMouse(), isDown(), w.size(), taskbarPos()); const int z = 24; QRect q((width() - z) / 2, (height() - z) / 2, z, z);
            (w.isEmpty() || (pin.size() && !pinIcon.isNull()) ? pinIcon : w[0]->icon()).paint(&p, q); return;
        }
        auto &sk = Skin::get(); QColor fg;
        if (sk.on()) fg = sk.taskButton(&p, rect().adjusted(0, 0, -1, -1), on, underMouse(), isDown());
        else t.draw(&p, rect(), "TaskBand::Toolbar.Button", on ? (underMouse() ? 6 : 5) : isDown() ? 3 : underMouse() ? 2 : 1);
        if (w.isEmpty()) return;
        w[0]->icon().paint(&p, 8, (height() - 16) / 2, 16, 16);
        QFont f = sk.on() ? sk.font(8) : t.font("TaskBand::Toolbar"); f.setBold(on); p.setFont(f);
        QRect r = rect().adjusted(30, 0, -6, 0); QString s = p.fontMetrics().elidedText(text, Qt::ElideRight, r.width());
        p.setPen(sk.on() ? fg : t.color("TaskBand::Toolbar", "textcolor", Qt::white)); p.drawText(r, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, s);
    }
};
class TrayIcon : public QToolButton {
public:
    explicit TrayIcon(QWidget *p) : QToolButton(p) { setProperty("flatImage", true); setIconSize({16, 16}); setFixedSize(20, 22); setAutoRaise(true); }
};

// ---- pasek szybkiego uruchamiania: przypięte programy (pliki .desktop), kolejność w shell.conf [quicklaunch/items]
// identyfikatory: nazwa pliku .desktop bez rozszerzenia, „@desktop” (Pokaż pulpit) i „@browser” (Firefox, jaki jest w systemie)
static const char *kQlMime = "application/x-rosway-quicklaunch";
static QStringList quickItems() { return cfg().value("quicklaunch/items", QStringList{"@desktop", "explorer", "@browser", "cmd"}).toStringList(); }
static void setQuickItems(const QStringList &l) { cfg().setValue("quicklaunch/items", l); cfg().sync(); }
static QString entryId(const AppEntry &e) { return QFileInfo(e.file).completeBaseName(); }
static const AppEntry *findEntry(const QString &id) {
    QString want = id == "@browser" ? QString() : id;
    if (id == "@browser") for (auto b : {"firefox-esr", "firefox", "firefox_firefox"}) for (auto &e : appEntries()) if (entryId(e) == b) return &e;
    for (auto &e : appEntries()) if (entryId(e) == want || e.file == want) return &e;
    return nullptr;
}
// program okna (app_id) → wpis .desktop: nazwa pliku, jej koniec (flatpak, snap) albo nazwa polecenia
static const AppEntry *entryForApp(const QString &appId) {
    if (appId.isEmpty()) return nullptr; const QString web = webAppId(appId, {}); QString a = (web.isEmpty() ? appId : web).toLower();
    for (auto &e : appEntries()) { QString b = entryId(e).toLower(); if (b == a || b.endsWith("." + a) || b.endsWith("_" + a)) return &e; }
    for (auto &e : appEntries()) if (QFileInfo(e.exec.section(' ', 0, 0)).fileName().toLower() == a) return &e;
    for (auto &e : appEntries()) if (!e.ids.isEmpty() && (e.ids[0] == a || a.endsWith("." + e.ids[0]))) return &e;
    for (auto &e : appEntries()) if (e.ids.contains(a)) return &e;
    return nullptr;
}
QString entryIdForProcess(int pid) {   // np. Steam ze Snapa: okno „steamwebhelper”, grupa „snap.steam.steam-….scope”
    QFile f(QString("/proc/%1/cgroup").arg(pid)); if (pid <= 0 || !f.open(QIODevice::ReadOnly)) return {}; const QString g = f.readAll();
    static const QRegularExpression snap("/snap\\.([^./]+)\\.([^./]+?)[-.][0-9a-f]{8}-[0-9a-f]{4}-"), flat("/app-flatpak-(.+)-\\d+\\.scope");
    if (auto m = snap.match(g); m.hasMatch()) { if (auto e = findEntry(m.captured(1) + "_" + m.captured(2))) return entryId(*e); for (auto &e : appEntries()) if (entryId(e).startsWith(m.captured(1) + "_")) return entryId(e); }
    if (auto m = flat.match(g); m.hasMatch()) if (auto e = findEntry(m.captured(1).replace("\\x2d", "-"))) return entryId(*e);
    return {};
}
QString entryIdForApp(const QString &appId) { auto e = entryForApp(appId); return e ? entryId(*e) : QString(); }
// podpis grupy okien na pasku: nazwa programu z menu zamiast app_id
static QString groupName(const QString &appId) {
    if (auto n = webSuiteName(appId); !n.isEmpty()) return n;
    if (auto e = entryForApp(appId)) return e->name;
    return appId;
}
static bool pinned(const QString &id) { return quickItems().contains(id); }
static void pin(const QString &id) { auto l = quickItems(); if (!l.contains(id)) { l << id; setQuickItems(l); } }
static void unpin(const QString &id) { auto l = quickItems(); l.removeAll(id); setQuickItems(l); }

// ---- wyszukiwanie w menu Start: bez wielkości liter i polskich znaków („zrzut” = „Zrzut ekranu”, „lacz” = „Połączenia”)
static QString fold(const QString &s) {
    QString d = s.toLower().normalized(QString::NormalizationForm_D), r;
    for (QChar c : d) { if (c.category() == QChar::Mark_NonSpacing) continue; r += c == QChar(0x0142) ? QChar('l') : c; }
    return r;
}
static QList<const AppEntry *> findApps(const QString &text) {   // najlepiej pasujące na początku
    const QString q = fold(text.trimmed()); struct Hit { int rank; const AppEntry *e; }; QList<Hit> hits; if (q.isEmpty()) return {};
    for (auto &e : appEntries()) {
        QString n = fold(e.name), id = fold(entryId(e)), cmd = fold(QFileInfo(e.exec.section(' ', 0, 0)).fileName());
        int rank = n.startsWith(q) ? 0 : QRegularExpression("\\b" + QRegularExpression::escape(q)).match(n).hasMatch() ? 1 : n.contains(q) ? 2 : (id.contains(q) || cmd.startsWith(q)) ? 3 : -1;
        if (rank >= 0) hits << Hit{rank, &e};
    }
    std::stable_sort(hits.begin(), hits.end(), [](auto &a, auto &b) { return a.rank < b.rank; }); QList<const AppEntry *> l; for (auto &h : hits) l << h.e; return l;
}
static bool typeKey(QKeyEvent *e, bool searching) {
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    if (e->key() == Qt::Key_Backspace) return searching;
    QString t = e->text(); return t.size() == 1 && (t[0].isLetterOrNumber() || (searching && QString(" -.+").contains(t[0])));
}
class QuickButton : public QToolButton {
public:
    QString id; QPoint pressAt;
    QuickButton(const QString &i) : id(i) { setIconSize({16, 16}); setFixedSize(24, 24); setAutoRaise(true); setProperty("flatImage", true); }
    void mousePressEvent(QMouseEvent *e) override { pressAt = e->position().toPoint(); QToolButton::mousePressEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override {   // przeciąganie zmienia kolejność
        if (!(e->buttons() & Qt::LeftButton) || (e->position().toPoint() - pressAt).manhattanLength() < QApplication::startDragDistance()) return QToolButton::mouseMoveEvent(e);
        setDown(false); auto d = new QDrag(this); auto md = new QMimeData; md->setData(kQlMime, id.toUtf8()); d->setMimeData(md); d->setPixmap(icon().pixmap(16)); d->exec(Qt::MoveAction);
    }
};

class VolumePopup : public QFrame {
public:
    QSlider *s; QCheckBox *mute; QComboBox *out; bool busy = false;
    VolumePopup(QWidget *p) : QFrame(p, Qt::Popup) {
        setFrameShape(Box); auto v = new QVBoxLayout(this); v->setContentsMargins(8, 6, 8, 6);
        auto l = new QLabel(TR("Głośność")); l->setAlignment(Qt::AlignCenter); v->addWidget(l);
        s = new QSlider(Qt::Vertical); s->setRange(0, 100); s->setFixedHeight(110); v->addWidget(s, 0, Qt::AlignHCenter); mute = new QCheckBox(TR("&Wycisz")); v->addWidget(mute);
        out = new QComboBox; out->setToolTip(TR("Głośnik")); out->setSizeAdjustPolicy(QComboBox::AdjustToContents); v->addWidget(out);   // RosWay: wybór urządzenia odtwarzania
        auto mix = new QPushButton(TR("&Mikser...")); v->addWidget(mix, 0, Qt::AlignHCenter);
        connect(out, &QComboBox::activated, this, [this](int i) { setAudioOutput(out->itemData(i).toInt()); QTimer::singleShot(250, this, [this] { sync(); }); });
        connect(mix, &QPushButton::clicked, this, [this] { hide(); launch("sndvol32"); });
        connect(s, &QSlider::valueChanged, this, [this](int x) { if (!busy) QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(x) + "%"}); });
        connect(mute, &QCheckBox::toggled, this, [this](bool b) { if (!busy) QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", b ? "1" : "0"}); });
        connect(s, &QSlider::sliderReleased, this, [] { playSound("ReactOS_Notify.wav"); });
    }
    void sync() {
        QProcess p; p.start("wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"}); p.waitForFinished(500); QString o = p.readAll();
        busy = true; s->setValue(qRound(o.section(' ', 1, 1).toDouble() * 100)); mute->setChecked(o.contains("MUTED"));
        out->clear(); for (auto [id, name, def] : audioOutputs()) { out->addItem(name, id); if (def) out->setCurrentIndex(out->count() - 1); } out->setVisible(out->count() > 1);
        busy = false;
    }
};

// jasność ekranu laptopa: /sys/class/backlight, zmiana przez brightnessctl (grupa video lub logind)
static QString backlight() { return QDir("/sys/class/backlight").entryList(QDir::Dirs | QDir::NoDotAndDotDot).value(0); }
int brightnessPct() {
    QString b = backlight(); if (b.isEmpty()) return -1;
    auto rd = [&](const char *f) { QFile x("/sys/class/backlight/" + b + "/" + f); return x.open(QIODevice::ReadOnly) ? x.readAll().trimmed().toDouble() : 0.0; };
    double m = rd("max_brightness"); return m > 0 ? qRound(rd("brightness") * 100 / m) : -1;
}
static QIcon sunIcon() {
    QPixmap px(16, 16); px.fill(Qt::transparent); QPainter p(&px); p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(120, 90, 0), 1.4)); for (int i = 0; i < 8; i++) { QLineF l(8, 8, 8, 1); l.setAngle(90 + i * 45); l.setP1(l.pointAt(0.62)); p.drawLine(l); }
    p.setBrush(QColor(255, 210, 40)); p.setPen(QPen(QColor(150, 110, 0), 1)); p.drawEllipse(QPointF(8, 8), 3.6, 3.6); return QIcon(px);
}
class BrightnessPopup : public QFrame {
public:
    QSlider *s; QLabel *pct; bool busy = false;
    BrightnessPopup(QWidget *p) : QFrame(p, Qt::Popup) {
        setFrameShape(Box); auto v = new QVBoxLayout(this); v->setContentsMargins(8, 6, 8, 6);
        auto l = new QLabel(TR("Jasność")); l->setAlignment(Qt::AlignCenter); v->addWidget(l);
        s = new QSlider(Qt::Vertical); s->setRange(5, 100); s->setPageStep(10); s->setFixedHeight(110); v->addWidget(s, 0, Qt::AlignHCenter);
        pct = new QLabel; pct->setAlignment(Qt::AlignCenter); v->addWidget(pct);
        connect(s, &QSlider::valueChanged, this, [this](int x) { pct->setText(QString("%1%").arg(x)); if (!busy) QProcess::startDetached("brightnessctl", {"-q", "set", QString::number(x) + "%"}); });
    }
    void sync() { busy = true; s->setValue(qMax(5, brightnessPct())); pct->setText(QString("%1%").arg(s->value())); busy = false; }
};

QStringList nmFields(const QString &l) {          // nmcli -t: pola oddzielone ':', a '\:' to dwukropek w nazwie
    QStringList r{QString()}; for (int i = 0; i < l.size(); i++) { if (l[i] == '\\' && i + 1 < l.size()) r.last() += l[++i]; else if (l[i] == ':') r << QString(); else r.last() += l[i]; } return r;
}

#include "start10.h"
#include "clockpop.h"

class Taskbar : public QWidget {
public:
    int lb = liber::bar(); int H = height_(); static int height_() { return liber::bar() >= 0 ? 48 : 30; } int pos = taskbarPos(); bool vert() const { return pos > 1; }   // pos: 0 dół, 1 góra, 2 lewo, 3 prawo
    void yield(int px) { if (pos == 2) px = 0; ls->setMargins(QMargins(0, 0, px, 0)); update(); if (windowHandle()) windowHandle()->requestUpdate(); }   // program w panelu bocznym sięga do dołu ekranu, więc pasek kończy się przed nim
    int thick() const { return vert() ? qMax(72, startW()) : H; }
    int startW() const { return lb >= 0 ? 56 : Skin::get().on() ? Skin::get().startWidth(H) : qMax(43, Theme::get().partSize("Start::Button").width()) + 4; }
    int at(QWidget *w, int d = 0) { QPoint p = w->mapTo(this, QPoint(0, 0)); return vert() ? p.y() : p.x() + d; }   // miejsce wzdłuż paska
    void dock() {   // krawędź i grubość; zmiana krawędzi w działającej powłoce wymaga nowej powierzchni
        bool on = isVisible(); if (on) hide(); sentRect.clear();
        ls->setAnchors(LW::Anchors(pos == 1 ? LW::AnchorTop | LW::AnchorLeft | LW::AnchorRight : pos == 2 ? LW::AnchorLeft | LW::AnchorTop | LW::AnchorBottom : pos == 3 ? LW::AnchorRight | LW::AnchorTop | LW::AnchorBottom : LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight));
        ls->setExclusiveZone(thick()); QSize z = screen() ? screen()->geometry().size() : QSize(800, 600); resize(vert() ? QSize(thick(), z.height()) : QSize(z.width(), H));
        for (QBoxLayout *l : {static_cast<QBoxLayout *>(ql), static_cast<QBoxLayout *>(tray->layout())}) l->setDirection(vert() ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        ql->setContentsMargins(vert() ? QMargins(0, 4, 0, 4) : QMargins(4, 0, 4, 0)); tray->layout()->setContentsMargins(vert() ? QMargins(0, 8, 0, 6) : QMargins(10, 0, 8, 0)); clock->setAlignment(vert() ? Qt::AlignCenter : lb >= 0 ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter); clock->setMargin(lb >= 0 ? 4 : 0);
        if (on) show();
    }
    QPixmap glassPm; TrayIcon *bell; Toplevels tops; Desktop *desk; QWidget *start, *band, *tray; QHBoxLayout *ql; QWidget *qlw; QLabel *clock; TrayIcon *net, *vol, *bat, *bri, *bt, *prn; QAbstractButton *showDesk; StartMenu *sm = nullptr; QPointer<start10::Menu> s10; QPointer<ClockPopup> cal; bool clockDown = false; bool startOpen() const { return sm || s10; } VolumePopup *vp; BrightnessPopup *bp;
    TaskPeek *peek = nullptr; void peekAt(TaskButton *b, bool now = false) { if (!peek) peek = new TaskPeek; const QPoint c = b->mapTo(this, b->rect().center()); peek->enter(b, b->w, vert() ? c.y() : c.x(), pos, now); }   // podgląd okien przycisku
    AppSwitch *sw = nullptr; QList<Toplevel *> mru;   // okna od ostatnio aktywnego
    void trackMru() {
        for (int i = mru.size() - 1; i >= 0; i--) if (!tops.list.contains(mru[i])) mru.removeAt(i);
        for (auto t : tops.list) if (!mru.contains(t)) mru << t;
        for (auto t : tops.list) if (t->active && mru.value(0) != t) { mru.removeAll(t); mru.prepend(t); }
    }
    void altTab(bool back) { trackMru(); if (sw->isVisible() || !flip3d(back, sw->source, desk)) sw->step(back); }
    QList<TaskButton *> btn; QList<Toplevel *> hidden; QElapsedTimer closedAt; LW *ls;
    Taskbar(Desktop *d) : desk(d) {
        QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);   // inaczej winId() menu zamienia przyciski paska w osobne, nieprzezroczyste powierzchnie
        setAttribute(Qt::WA_TranslucentBackground); setWindowTitle(TR("Pasek zadań")); resize(800, H);
        Skin::get().load(cfg().value("taskbar/skin").toString());   // motyw RetroBar (pusty: motyw ReactOS)
        ls = layer(this, LW::LayerTop, "taskbar"); ls->setKeyboardInteractivity(LW::KeyboardInteractivityOnDemand);
        start = new QWidget(this); start->setAttribute(Qt::WA_Hover); start->installEventFilter(this); start->setToolTip(TR("Kliknij tutaj, aby rozpocząć"));
        qlw = new QWidget(this); ql = new QHBoxLayout(qlw); ql->setContentsMargins(4, 0, 4, 0); ql->setSpacing(1);
        qlw->setAcceptDrops(true); qlw->installEventFilter(this); QTimer::singleShot(0, this, [this] { rebuildQuick(); });   // po utworzeniu zasobnika (arrange)
        band = new QWidget(this); tray = new QWidget(this); tray->installEventFilter(this); band->installEventFilter(this);
        auto tl = new QHBoxLayout(tray); tl->setContentsMargins(10, 0, 8, 0); tl->setSpacing(2);
        net = new TrayIcon(tray); bat = new TrayIcon(tray); bat->hide(); bri = new TrayIcon(tray); bri->setIcon(sunIcon()); bri->hide(); vol = new TrayIcon(tray); vol->setIcon(icon("sndvol32")); vol->setToolTip(TR("Głośność")); clock = new QLabel(tray); clock->installEventFilter(this);
        bt = new TrayIcon(tray); bt->hide(); prn = new TrayIcon(tray); prn->hide(); bell = new TrayIcon(tray); bell->hide(); bell->setToolTip(TR("Powiadomienia")); connect(bell, &QToolButton::clicked, this, [this] { if (!side("notes")) notifyMenu(); });
        desk->wallChanged = [this] { glassPm = {}; update(); };
        tl->addWidget(prn); tl->addWidget(net); tl->addWidget(bt); tl->addWidget(bat); tl->addWidget(bri); tl->addWidget(vol); tl->addSpacing(4); tl->addWidget(clock); tl->addWidget(bell);
        dock();
        struct SD : QAbstractButton { using QAbstractButton::QAbstractButton; void paintEvent(QPaintEvent *) override { QPainter p(this); if (int lb = liber::bar(); lb >= 0) { QColor c = liber::text(lb); c.setAlphaF(underMouse() ? .9 : .45); if (width() > height()) p.fillRect(width() / 2 - 7, height() - 5, 14, 1, c); else p.fillRect(width() - 5, height() / 2 - 7, 1, 14, c); return; } if (Theme::get().classic()) { Theme::get().edge(&p, width() > height() ? rect().adjusted(3, 1, -3, -1) : rect().adjusted(1, 4, -1, -3), isDown() ? Theme::ThinSunken : Theme::ThinRaised); return; } if (underMouse()) p.fillRect(rect(), QColor(255, 255, 255, isDown() ? 30 : 60)); p.setPen(QColor(255, 255, 255, 70)); if (width() > height()) p.drawLine(2, 0, width() - 3, 0); else p.drawLine(0, 2, 0, height() - 3); } };
        showDesk = new SD(this); showDesk->setAttribute(Qt::WA_Hover); showDesk->setToolTip(str("explorer", "IDS_TRAYDESKBTN_TOOLTIP")); connect(showDesk, &QAbstractButton::clicked, this, [this] { toggleDesktop(); });
        // ikony programów (StatusNotifierItem) na lewo od ikon systemowych
        startTray(tray, tl, [this](QMenu *m, QWidget *b) { popup(m, at(b, -40)); }, [this] { QTimer::singleShot(0, this, [this] { arrange(); }); });
        startPrintMonitor(prn, [this] { QTimer::singleShot(0, this, [this] { arrange(); }); }); startPrinterDiscovery();
        startBluetooth(bt, [this](QMenu *m) { popup(m, at(bt, -40)); }, [this] { QTimer::singleShot(0, this, [this] { arrange(); }); });
        // chmurki powiadomień: ogonek do ikony programu w zasobniku (po nazwie programu), inaczej do zegara
        startNotifications([this](const QString &app) {
            QString a = app.toLower(); QWidget *hit = nullptr;
            if (!a.isEmpty()) for (auto b : tray->findChildren<QToolButton *>()) if (b->isVisible() && b->toolTip().toLower().contains(a)) { hit = b; break; }
            if (!hit) hit = clock;
            return tray->x() + hit->x() + (hit == clock ? 12 : hit->width() / 2);
        }, [this] { return vert() ? width() : height(); });
        vp = new VolumePopup(this); bp = new BrightnessPopup(this);
        connect(bri, &QToolButton::clicked, this, [this] { if (side("display")) return; bp->sync(); bp->adjustSize(); anchor(bp, at(bri, -20)); bp->show(); });
        connect(vol, &QToolButton::clicked, this, [this] { if (side("sound")) return; vp->sync(); vp->adjustSize(); anchor(vp, at(vol, -20)); vp->show(); });
        vol->setContextMenuPolicy(Qt::CustomContextMenu);   // jak w ReactOS: Otwórz regulację głośności; RosWay: wybór głośnika
        connect(vol, &QWidget::customContextMenuRequested, this, [this](QPoint) {
            if (side("sound")) return;
            auto m = new QMenu(this); m->addAction(TR("&Otwórz regulację głośności"), [] { launch("sndvol32"); });
            m->addAction(TR("Regulacja &nagrywania"), [] { launch("sndvol32 -r"); }); m->addSeparator();
            auto g = new QActionGroup(m); for (auto [id, name, def] : audioOutputs()) { auto a = m->addAction(name, [id] { setAudioOutput(id); }); a->setCheckable(true); a->setChecked(def); g->addAction(a); }
            popup(m, at(vol));
        });
        connect(net, &QToolButton::clicked, this, [this] { if (!side("net")) wifiMenu(); });
        connect(bat, &QToolButton::clicked, this, [this] { if (!side("power")) QMessageBox::information(nullptr, TR("Zasilanie"), bat->toolTip()); });
        for (auto b : {net, bt, bat, bri, bell}) { b->setContextMenuPolicy(Qt::CustomContextMenu); connect(b, &QWidget::customContextMenuRequested, this, [b] { b->click(); }); }
        startDesks([this] { return desk->wall; }, [this] { covering(); });
        connect(&tops, &Toplevels::changed, this, [this] { trackMru(); rebuild(); covering(); });
        sw = new AppSwitch; sw->source = [this] { QList<Toplevel *> r; for (auto t : mru) if (t->ready && !t->child) r << t; return r; };
        auto t = new QTimer(this); connect(t, &QTimer::timeout, this, [this] { tick(); }); t->start(1000); tick(); netState(); batState();
        auto n = new QTimer(this); connect(n, &QTimer::timeout, this, [this] { netState(); batState(); }); n->start(5000);
    }
    void rebuildQuick() {
        appEntries(); QStringList items = quickItems();
        while (auto it = ql->takeAt(0)) { if (auto w = it->widget()) { w->hide(); w->deleteLater(); } delete it; }
        for (auto &id : items) {
            auto b = new QuickButton(id); QString cmd;
            if (id == "@desktop") { b->setIcon(icon("shell35")); b->setToolTip(TR("Pokaż pulpit")); connect(b, &QToolButton::clicked, this, [this] { toggleDesktop(); }); }
            else if (auto e = findEntry(id)) { AppEntry en = *e; b->setIcon(id == "explorer" ? icon("shell46") : id == "cmd" ? icon("shell3") : id == "@browser" ? icon("shell14") : entryIcon(en.icon)); b->setToolTip(en.name); connect(b, &QToolButton::clicked, this, [en] { runEntry(en); }); }
            else if (id == "@browser" || id == "explorer" || id == "cmd") { QString c = id == "@browser" ? browser() : id; b->setIcon(icon(id == "explorer" ? "shell46" : id == "cmd" ? "shell3" : "shell14")); b->setToolTip(id == "@browser" ? "Internet" : id == "cmd" ? TR("Wiersz poleceń") : TR("Eksplorator")); connect(b, &QToolButton::clicked, this, [c] { launch(c); }); }
            else { delete b; continue; }   // program odinstalowany
            b->setContextMenuPolicy(Qt::CustomContextMenu); connect(b, &QWidget::customContextMenuRequested, this, [this, b](QPoint) { quickMenu(b); });
            ql->addWidget(b); b->show();
        }
        ql->invalidate(); ql->activate(); arrange(); if (lb >= 0) rebuild();
    }
    void quickMenu(QuickButton *b, QWidget *from = nullptr) {
        auto m = new QMenu(this); QString id = b->id; int i = quickItems().indexOf(id), n = quickItems().size();
        m->setDefaultAction(m->addAction(TR("&Otwórz"), b, &QToolButton::click)); m->addSeparator();
        m->addAction(vert() ? TR("Przesuń w &górę") : TR("Przesuń w &lewo"), this, [id] { auto l = quickItems(); int k = l.indexOf(id); if (k > 0) { l.move(k, k - 1); setQuickItems(l); } })->setEnabled(i > 0);
        m->addAction(vert() ? TR("Przesuń w &dół") : TR("Przesuń w &prawo"), this, [id] { auto l = quickItems(); int k = l.indexOf(id); if (k >= 0 && k < l.size() - 1) { l.move(k, k + 1); setQuickItems(l); } })->setEnabled(i < n - 1);
        m->addSeparator(); m->addAction(TR("&Usuń z paska szybkiego uruchamiania"), this, [this, id] { unpin(id); rebuildQuick(); });
        connect(m, &QMenu::triggered, this, [this] { QTimer::singleShot(0, this, [this] { rebuildQuick(); }); });
        popup(m, at(from ? from : b));
    }
    int dropIndex(QPoint g) { int k = 0; for (int i = 0; i < ql->count(); i++) if (auto w = ql->itemAt(i)->widget()) if (vert() ? w->geometry().center().y() < g.y() : w->geometry().center().x() < g.x()) k = i + 1; return k; }
    // identyfikator z przeciągniętych danych: przycisk paska albo plik .desktop (np. z Eksploratora lub pulpitu)
    static QString dropId(const QMimeData *md) {
        if (md->hasFormat(kQlMime)) return QString::fromUtf8(md->data(kQlMime));
        for (auto &u : md->urls()) if (u.isLocalFile() && u.toLocalFile().endsWith(".desktop")) {
            QString f = u.toLocalFile(); for (auto &e : appEntries()) if (e.file == f || entryId(e) == QFileInfo(f).completeBaseName()) return entryId(e);
        }
        return {};
    }
    void place() { if (auto s = screen()) move(pos == 3 ? s->geometry().width() - width() : 0, pos == 0 ? s->geometry().height() - H : 0); }
    void showEvent(QShowEvent *) override { place(); }
    void resizeEvent(QResizeEvent *) override { QTimer::singleShot(0, this, [this] { place(); }); arrange(); }
    void trayLook() {   // symbole i rozmiary ikon systemowych zależnie od stylu paska
        netState(); batState(); emit bt->windowIconTextChanged({});
        bri->setIcon(lb >= 0 ? liber::glyph("brightness_high", lb) : sunIcon()); vol->setIcon(lb >= 0 ? liber::glyph("speaker_2", lb) : icon("sndvol32")); bell->setIcon(liber::glyph(dnd() ? "alert_snooze" : "alert", lb != 0)); bell->setVisible(lb >= 0);
    }
    bool side(const char *page) { return openSidePanel(page, screen()); }   // ikony systemowe otwierają swoje strony w panelu bocznym; gdy jest wyłączony, zostają menu
    static bool dnd() { return cfg().value("notify/dnd", false).toBool(); }
    void notifyMenu() {   // ostatnie powiadomienia i „Nie przeszkadzać”
        notifyHide(); auto m = new QMenu(this); auto l = notifyHistory();
        for (auto &n : l) { auto a = m->addAction(n.icon, m->fontMetrics().elidedText(QString(n.body.isEmpty() ? n.title : n.title + " – " + n.body).simplified(), Qt::ElideRight, 360).replace("&", "&&")); a->setToolTip(n.body); connect(a, &QAction::triggered, this, [id = n.id] { notifyForget(id); }); }
        if (l.isEmpty()) m->addAction(TR("Brak nowych powiadomień"))->setEnabled(false);
        m->addSeparator(); if (!l.isEmpty()) m->addAction(TR("&Wyczyść wszystkie"), [] { notifyForget(0); });
        auto d = m->addAction(TR("&Nie przeszkadzać"), this, [this] { cfg().setValue("notify/dnd", !dnd()); cfg().sync(); trayLook(); if (dnd()) notifyHide(); }); d->setCheckable(true); d->setChecked(dnd()); popup(m, at(bell, -40));
    }
    void reload() { Skin::get().load(cfg().value("taskbar/skin").toString()); const int was = lb; lb = liber::bar(); const int h = height_(); glassPm = {}; trayLook(); if (int n = taskbarPos(); n != pos || h != H || (was < 0) != (lb < 0) || (vert() && width() != thick())) { pos = n; H = h; dock(); } desk->setUnder(pos == 0 ? QMargins(0, 0, 0, H) : pos == 1 ? QMargins(0, H, 0, 0) : pos == 2 ? QMargins(thick(), 0, 0, 0) : QMargins(0, 0, thick(), 0)); clock->setText({}); tick(); rebuildQuick(); qlw->setVisible(lb < 0 && cfg().value("taskbar/quickLaunch", true).toBool()); ls->setLayer(level()); arrange(); rebuild(); update(); desk->reload(); desk->viewport()->update(); }
    static LW::Layer level() { return cfg().value("taskbar/onTop", true).toBool() ? LW::LayerTop : LW::LayerBottom; }
    void arrange() {
        for (QLayout *l : {static_cast<QLayout *>(ql), tray->layout()}) for (int i = 0; i < l->count(); i++) if (auto it = l->itemAt(i); it->widget() && it->widget() != clock) it->setAlignment(vert() ? Qt::AlignHCenter : Qt::Alignment());
        for (auto b : tray->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly)) b->setFixedSize(lb >= 0 ? QSize(28, 32) : QSize(20, 22));
        int sw = startW(); bool sd = cfg().value("taskbar/showDesktop", true).toBool(); showDesk->setVisible(sd); int dw = sd ? 12 : 0;
        if (vert()) {
            int W = width(); start->setGeometry((W - sw) / 2, 0, sw, H); qlw->adjustSize(); qlw->setGeometry(0, H, W, qlw->sizeHint().height()); showDesk->setGeometry(0, height() - 12, W, 12);
            int th = tray->layout()->sizeHint().height(); tray->setGeometry(0, height() - th - dw, W, th); int y = qlw->isHidden() ? H + 4 : qlw->geometry().bottom() + 4; band->setGeometry(0, y, W, qMax(0, tray->y() - y - 4)); layoutButtons(); return;
        }
        start->setGeometry(0, 0, sw, height());
        qlw->adjustSize(); qlw->move(start->width(), 0); qlw->resize(qlw->width(), height());
        showDesk->setGeometry(width() - 12, 0, 12, height());
        tray->adjustSize(); tray->setGeometry(width() - tray->width() - dw, 0, tray->width(), height());
        int x = lb >= 0 ? start->width() : qlw->isHidden() ? start->width() + 4 : qlw->geometry().right() + 4; band->setGeometry(x, 0, tray->x() - x - 4, height()); layoutButtons();
    }
    QRect slot(int i) const {   // miejsce i-tego przycisku
        const int n = qMax(1, int(btn.size())), W = band->width(), L = band->height();
        if (lb >= 0) { const int z = qMin(48, (vert() ? L : W) / n); return vert() ? QRect(0, i * z, W, z) : QRect(i * z, 0, z, L); }
        if (vert()) { const int h = qMin(28, L / n); return QRect(2, i * h, W - 4, h - 1); } const int w = qMin(160, W / n); return QRect(i * w, 2, w - 2, height() - 3);
    }
    void layoutButtons(bool anim = false) { if (btn.isEmpty()) return; for (int i = 0; i < btn.size(); i++) if (!btn[i]->dragging) btn[i]->put(slot(i), anim); reportRects(); }
    // ---- kolejność przycisków, jak w Windows 10: przypięte i uruchomione można dowolnie mieszać. Kolejność przypiętych zostaje w [quicklaunch/items],
    // miejsca pozostałych programów pamięta działająca powłoka
    QStringList order;
    void dragButton(TaskButton *b, QPoint p) {
        if (peek) peek->shut();
        int i = btn.indexOf(b); if (i < 0) return; const QRect s = slot(i);
        if (vert()) b->move(s.x(), qBound(0, p.y(), qMax(0, band->height() - b->height()))); else b->move(qBound(0, p.x(), qMax(0, band->width() - b->width())), s.y());
        const int step = qMax(1, vert() ? slot(1).y() - slot(0).y() : slot(1).x() - slot(0).x()), to = qBound(0, ((vert() ? b->y() : b->x()) + step / 2) / step, int(btn.size()) - 1);
        if (to != i) { btn.move(i, to); order.clear(); for (auto x : btn) order << x->key; layoutButtons(true); }
    }
    void dropButton() {
        layoutButtons(true); QStringList pins; for (auto x : btn) if (!x->pin.isEmpty()) pins << x->pin;
        QStringList l = quickItems(); int k = 0; for (auto &id : l) if (pins.contains(id)) id = pins[k++]; if (l == quickItems()) return;
        setQuickItems(l); rebuildQuick();
    }
    QList<QuickButton *> quicks() const { QList<QuickButton *> r; for (int i = 0; i < ql->count(); i++) if (auto q = dynamic_cast<QuickButton *>(ql->itemAt(i)->widget())) r << q; return r; }
    // położenie przycisku okna dla kompozytora (set_rectangle): tam leci okno przy minimalizowaniu
    QHash<Toplevel *, QRect> sentRect;
    void reportRects() {
        auto ww = windowHandle() ? dynamic_cast<QtWaylandClient::QWaylandWindow *>(windowHandle()->handle()) : nullptr;
        if (!ww || !ww->wlSurface()) return;
        for (auto b : btn) for (auto t : b->w) {
            if (!tops.list.contains(t)) continue;
            const QRect r = (b->slide.state() == QAbstractAnimation::Running ? b->slide.endValue().toRect() : b->geometry()).translated(band->pos());
            if (sentRect.value(t) == r) continue;
            sentRect[t] = r; t->set_rectangle(ww->wlSurface(), r.x(), r.y(), r.width(), r.height());
        }
        for (auto it = sentRect.begin(); it != sentRect.end();) it = tops.list.contains(it.key()) ? std::next(it) : sentRect.erase(it);
    }
    void rebuild() {
        QList<QList<Toplevel *>> g; QMap<QString, int> count; QStringList pins, keys;
        if (lb >= 0 && cfg().value("taskbar/quickLaunch", true).toBool()) for (auto q : quicks()) if (q->id != "@desktop") { pins << q->id; g << QList<Toplevel *>(); }   // przypięte programy stoją pierwsze, ich okna pod tą samą ikoną
        for (auto t : tops.list) if (t->ready && !t->child) count[t->appId]++;
        bool grp = lb >= 0 || cfg().value("taskbar/group", true).toBool() && (vert() ? tops.list.size() * 28 > band->height() : tops.list.size() * 160 > band->width()); QHash<QString, int> at;
        for (auto t : tops.list) {
            if (!t->ready || t->child) continue;
            if (!pins.isEmpty()) if (auto e = entryForApp(t->appId)) { int k = -1; for (int i = 0; i < pins.size() && k < 0; i++) if (pins[i] == entryId(*e)) k = i; else if (pins[i] == "@browser") if (auto b = findEntry(pins[i]); b && entryId(*b) == entryId(*e)) k = i; if (k >= 0) { g[k] << t; continue; } }
            if (grp && count[t->appId] > 1) { if (at.contains(t->appId)) { g[at[t->appId]] << t; continue; } at[t->appId] = g.size(); }
            g << QList<Toplevel *>{t};
        }
        // klucz przycisku: program (wspólny dla przypiętego i uruchomionego), a przy oknach bez grupowania także okno
        for (int i = 0; i < g.size(); i++) {
            const QString app = i < pins.size() ? QString() : g[i][0]->appId; auto e = i < pins.size() ? findEntry(pins[i]) : entryForApp(app); QString k = e ? entryId(*e) : i < pins.size() ? pins[i] : app;
            if (i >= pins.size() && !grp) k += QString("#%1").arg(quintptr(g[i][0])); if (keys.contains(k)) k += "#" + (app.isEmpty() ? QString::number(i) : app); while (keys.contains(k)) k += "'"; keys << k;
        }
        order.removeIf([&](const QString &k) { return !keys.contains(k); }); for (auto &k : keys) if (!order.contains(k)) order << k;
        if (std::none_of(btn.begin(), btn.end(), [](auto b) { return b->dragging; })) { int n = 0; for (auto &k : order) if (keys.indexOf(k) < pins.size()) k = keys[n++]; }   // przypięte między sobą w kolejności z ustawień
        QList<TaskButton *> old = btn; btn.clear();
        for (auto &k : order) {
            TaskButton *b = nullptr; for (auto x : old) if (x->key == k) b = x; if (b) { old.removeOne(b); btn << b; continue; }
            b = new TaskButton(band); b->key = k; btn << b; b->setContextMenuPolicy(Qt::CustomContextMenu); b->show(); b->dragged = [=, this](QPoint p) { dragButton(b, p); }; b->dropped = [this] { dropButton(); }; b->hover = [=, this](bool in) { if (in && !b->dragging) peekAt(b); else if (peek) peek->leave(); };
            connect(b, &TaskButton::clicked, this, [=, this] { click(b); }); connect(b, &QWidget::customContextMenuRequested, this, [=, this](QPoint) { if (!b->dragging) menu(b); });
        }
        for (auto x : old) { if (peek) peek->drop(x); x->hide(); x->deleteLater(); }
        for (auto b : btn) {
            const int i = keys.indexOf(b->key); b->pin = pins.value(i); b->pinIcon = {}; if (i < pins.size()) for (auto q : quicks()) if (q->id == pins[i]) { b->pinIcon = q->icon(); if (g[i].isEmpty()) b->text = q->toolTip(); }
            b->w = g[i]; if (!g[i].isEmpty()) b->text = g[i].size() > 1 ? QString("%1 %2").arg(g[i].size()).arg(groupName(g[i][0]->appId)) : g[i][0]->title; b->setToolTip(b->w.isEmpty() || !TaskPeek::on() ? b->text : QString()); if (peek) peek->sync(b, b->w); b->update();
        }
        layoutButtons();
    }
    // Wayland nie zna pozycji globalnych – okienko kotwiczymy do górnej krawędzi paska
    void anchor(QWidget *w, int x) {
        place(); const bool V = vert();
        // Skrót klawiszowy zaraz po starcie: Qt bez wcześniejszego zdarzenia wejścia zrobiłoby z menu zwykłe okno
        if (auto ww = dynamic_cast<QtWaylandClient::QWaylandWindow *>(windowHandle()->handle())) if (auto d = ww->display(); !d->lastInputDevice() && d->defaultInputDevice()) d->setLastInputDevice(d->defaultInputDevice(), 0, ww);
        w->winId(); auto h = w->windowHandle(); h->setTransientParent(windowHandle()); QSize s = w->sizeHint(); x = V ? qBound(0, x, qMax(0, height() - s.height())) : qBound(0, x, qMax(0, width() - s.width()));
        h->setProperty("_q_waylandPopupAnchorRect", V ? QRect(0, x, width(), 1) : QRect(x, 0, 1, height()));
        h->setProperty("_q_waylandPopupAnchor", QVariant::fromValue(Qt::Edges(pos == 1 ? Qt::BottomEdge | Qt::LeftEdge : pos == 2 ? Qt::TopEdge | Qt::RightEdge : Qt::TopEdge | Qt::LeftEdge)));
        h->setProperty("_q_waylandPopupGravity", QVariant::fromValue(Qt::Edges(pos == 0 ? Qt::TopEdge | Qt::RightEdge : pos == 3 ? Qt::BottomEdge | Qt::LeftEdge : Qt::BottomEdge | Qt::RightEdge)));
    }
    void anchorSubs(QMenu *m) {
        for (auto a : m->actions()) if (auto s = a->menu()) {
            anchorSubs(s);
            connect(s, &QMenu::aboutToShow, s, [m, s, a] {
                s->winId(); auto h = s->windowHandle(); h->setTransientParent(m->windowHandle());
                h->setProperty("_q_waylandPopupAnchorRect", m->actionGeometry(a)); h->setProperty("_q_waylandPopupAnchor", QVariant::fromValue(Qt::Edges(Qt::TopEdge | Qt::RightEdge))); h->setProperty("_q_waylandPopupGravity", QVariant::fromValue(Qt::Edges(Qt::BottomEdge | Qt::RightEdge)));
            });
        }
    }
    // Menu otwarte skrótem: klawiatura należy jeszcze do innego okna, więc pasek przejmuje ją na czas menu
    void startByKey() {
        ls->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive); update();
        QTimer::singleShot(80, this, [this] {
            startMenu();
            auto back = [this] { ls->setKeyboardInteractivity(LW::KeyboardInteractivityOnDemand); update(); };
            if (auto m = QApplication::activePopupWidget()) connect(m, &QObject::destroyed, this, back); else back();
        });
    }
    void popup(QMenu *m, int x) { anchorSubs(m); m->setAttribute(Qt::WA_DeleteOnClose); m->ensurePolished(); anchor(m, x); m->popup(mapToGlobal(vert() ? QPoint(0, x) : QPoint(x, 0))); }
    void click(TaskButton *b) {
        if (b->w.isEmpty()) { for (auto q : quicks()) if (q->id == b->pin) { q->click(); break; } return; }
        if (b->w.size() > 1 && TaskPeek::on()) { peekAt(b, true); return; } if (peek) peek->shut();
        if (b->w.size() > 1) { auto m = new QMenu(this); for (auto t : b->w) m->addAction(t->icon(), QString(t->title).replace("&", "&&"), t, [t] { t->raise(); }); popup(m, at(b)); return; }
        auto t = b->w[0]; if (t->active && !t->minimized) t->set_minimized(); else t->raise();
    }
    void menu(TaskButton *b) {
        if (peek) peek->shut();
        if (b->w.isEmpty()) { for (auto q : quicks()) if (q->id == b->pin) { quickMenu(q, b); break; } return; }
        auto m = new QMenu(this); auto all = b->w;
        auto each = [=, this](std::function<void(Toplevel *)> f) { return [=, this] { for (auto t : all) if (tops.list.contains(t)) f(t); }; };
        m->addAction(TR("&Przywróć"), each([](auto t) { t->unset_maximized(); t->raise(); })); m->addAction(TR("Mi&nimalizuj"), each([](auto t) { t->set_minimized(); })); m->addAction(TR("Ma&ksymalizuj"), each([](auto t) { t->raise(); t->set_maximized(); }));
        if (auto e = entryForApp(b->w.value(0) ? b->w[0]->appId : QString())) {
            QString id = entryId(*e); m->addSeparator();
            if (pinned(id)) m->addAction(TR("&Odepnij z paska szybkiego uruchamiania"), this, [this, id] { unpin(id); rebuildQuick(); });
            else m->addAction(TR("&Przypnij do paska szybkiego uruchamiania"), this, [this, id] { pin(id); rebuildQuick(); });
        }
        m->addSeparator(); m->setDefaultAction(m->addAction(TR("&Zamknij"), each([](auto t) { t->close(); }))); popup(m, at(b));
    }
    void covering() { auto n = desk->screen() ? desk->screen()->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr; bool c = false; for (auto t : tops.list) if ((t->maximized || t->full) && !t->minimized && onDesk(t) && (!n || t->outs.isEmpty() || t->outs.contains(n->output()))) c = true; desk->cover(c); }   // film zatrzymuje się pod oknem na cały ekran, ale tylko na widocznym pulpicie
    void toggleDesktop() {
        QList<Toplevel *> vis; for (auto t : tops.list) if (!t->minimized && !t->child && onDesk(t)) vis << t;
        if (vis.isEmpty()) { for (auto t : hidden) if (tops.list.contains(t)) t->raise(); hidden.clear(); } else { hidden = vis; for (auto t : vis) t->set_minimized(); }
    }
    void tick() {
        bool on = cfg().value("taskbar/clock", true).toBool(), sec = cfg().value("taskbar/seconds", false).toBool(); QString s = QTime::currentTime().toString(sec ? "HH:mm:ss" : "HH:mm");
        if (lb >= 0) s += "\n" + QDate::currentDate().toString(english() ? "MM/dd/yyyy" : "dd.MM.yyyy");
        clock->setVisible(on); clock->setToolTip(QLocale().toString(QDate::currentDate(), QLocale::LongFormat));
        if (clock->text() == s) return; int old = clock->text().size(); clock->setText(s);
        QPalette p = clock->palette(); p.setColor(QPalette::WindowText, lb >= 0 ? liber::text(lb) : Skin::get().on() ? Skin::get().clock() : Theme::get().color("TrayNotify::Clock", "textcolor", Qt::white)); clock->setPalette(p); clock->setFont(Skin::get().on() ? Skin::get().font(8) : Theme::get().font("TrayNotify::Clock"));
        if (old != s.size()) arrange();
    }
    void netState() {
        QString on; for (auto &i : QNetworkInterfaceList()) on += i;
        bool wifi = false; for (auto &i : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) if (QFile f("/sys/class/net/" + i + "/operstate"); QFile::exists("/sys/class/net/" + i + "/wireless") && f.open(QIODevice::ReadOnly) && f.readAll().trimmed() == "up") wifi = true;
        if (lb >= 0) net->setIcon(liber::glyph(on.isEmpty() ? "plug_disconnected" : wifi ? "wifi_1" : "desktop", lb)); else net->setIcon(icon(on.isEmpty() ? "shell11" : "shell18")); net->setToolTip(on.isEmpty() ? TR("Brak połączenia sieciowego") : on.trimmed());
    }
    // menu sieci w zasobniku: lista Wi-Fi z NetworkManagera (nmcli), łączenie, ustawienia
    static QString nm(const QStringList &a, int ms = 4000) { QProcess p; p.start("nmcli", a); p.waitForFinished(ms); return QString::fromUtf8(p.readAllStandardOutput()); }
    void wifiConnect(const QString &ssid, bool secured) {
        auto p = new QProcess(this); QString pw;
        bool known = nm({"-t", "-f", "NAME", "connection", "show"}).split('\n').contains(ssid);
        if (secured && !known) { bool ok; pw = QInputDialog::getText(nullptr, TR("Połącz z siecią ") + ssid, TR("Klucz sieciowy (hasło):"), QLineEdit::Password, {}, &ok); if (!ok) { p->deleteLater(); return; } }
        connect(p, &QProcess::finished, this, [p, ssid](int code) { if (code) QMessageBox::warning(nullptr, TR("Sieć bezprzewodowa"), TR("Nie udało się połączyć z siecią ") + ssid + ".\n\n" + QString::fromUtf8(p->readAllStandardError() + p->readAllStandardOutput()).trimmed()); p->deleteLater(); });
        if (known) p->start("nmcli", {"connection", "up", "id", ssid});
        else { p->start("nmcli", {"--ask", "device", "wifi", "connect", ssid}); if (secured) { p->waitForStarted(); p->write((pw + "\n").toUtf8()); } }
    }
    void wifiMenu() {
        auto m = new QMenu(this); QString radio = nm({"radio", "wifi"}).trimmed(); bool hasWifi = nm({"-t", "-f", "TYPE", "device"}).contains("wifi");
        if (hasWifi && radio == "enabled") {
            QSet<QString> seen; int n = 0;
            for (auto &l : nm({"-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "device", "wifi", "list"}).split('\n', Qt::SkipEmptyParts)) {
                auto f = nmFields(l); if (f.size() < 4 || f[1].isEmpty() || seen.contains(f[1])) continue; seen << f[1];
                bool on = f[0] == "*", sec = !f[3].isEmpty() && f[3] != "--"; QString ssid = f[1];
                auto a = m->addAction(QString("%1%2   %3%").arg(QString(ssid).replace("&", "&&"), sec ? TR("  (zabezpieczona)") : "").arg(f[2]));
                a->setCheckable(true); a->setChecked(on);
                if (on) connect(a, &QAction::triggered, this, [ssid] { QProcess::startDetached("nmcli", {"connection", "down", "id", ssid}); });
                else connect(a, &QAction::triggered, this, [this, ssid, sec] { wifiConnect(ssid, sec); });
                if (++n == 15) break;
            }
            if (!n) m->addAction(TR("(nie znaleziono sieci bezprzewodowych)"))->setEnabled(false);
            m->addAction(TR("Odśwież listę"), [] { QProcess::startDetached("nmcli", {"device", "wifi", "rescan"}); });
            m->addSeparator();
        } else if (!hasWifi) { m->addAction(TR("Brak karty sieci bezprzewodowej"))->setEnabled(false); m->addSeparator(); }
        if (hasWifi) { auto r = m->addAction(TR("Sieć bezprzewodowa włączona"), [radio] { QProcess::startDetached("nmcli", {"radio", "wifi", radio == "enabled" ? "off" : "on"}); }); r->setCheckable(true); r->setChecked(radio == "enabled"); }
        m->addAction(net->toolTip().trimmed().isEmpty() ? TR("Stan połączenia") : TR("Stan połączenia…"), [this] { QMessageBox::information(nullptr, TR("Stan połączenia sieciowego"), net->toolTip()); });
        m->addAction(icon("shell18"), TR("Połączenia sieciowe…"), [] { launch("nm-connection-editor"); });
        popup(m, at(net, -40));
    }
    // bateria laptopa z /sys/class/power_supply; bez baterii ikona jest ukryta
    void batState() {
        int bl = brightnessPct();
        if (bri->isVisible() != (bl >= 0)) { bri->setVisible(bl >= 0); arrange(); }
        if (bl >= 0) bri->setToolTip(QString(TR("Jasność ekranu: %1%")).arg(bl));
        QDir d("/sys/class/power_supply"); QString b = d.entryList({"BAT*"}).value(0);
        if (bat->isVisible() != !b.isEmpty()) { bat->setVisible(!b.isEmpty()); arrange(); }
        if (b.isEmpty()) return;
        auto rd = [&](const char *f) { QFile x(d.filePath(b + "/" + f)); return x.open(QIODevice::ReadOnly) ? QString(x.readAll()).trimmed() : QString(); };
        int c = qBound(0, rd("capacity").toInt(), 100); QString st = rd("status"); bool ac = st == "Charging" || st == "Full" || st == "Not charging";
        if (lb >= 0) bat->setIcon(liber::glyph(st == "Charging" ? QString("battery_charge") : QString("battery_%1").arg(c / 10), lb));
        else {
        QPixmap pm(16, 16); pm.fill(Qt::transparent); QPainter p(&pm);
        p.fillRect(1, 4, 12, 8, Qt::white); p.setPen(Qt::black); p.drawRect(1, 4, 12, 8); p.fillRect(14, 6, 2, 4, Qt::black);
        p.fillRect(3, 6, qMax(1, 9 * c / 100), 5, c <= 15 && !ac ? QColor(220, 30, 30) : QColor(40, 170, 60));
        if (ac) { p.setPen(QColor(250, 200, 0)); p.drawLine(8, 2, 5, 8); p.drawLine(5, 8, 9, 8); p.drawLine(9, 8, 6, 14); }
        p.end(); bat->setIcon(pm); }
        bat->setToolTip(QString(TR("Bateria: %1%%2")).arg(c).arg(st == "Charging" ? TR(" (ładowanie)") : ac ? TR(" (zasilanie z sieci)") : ""));
    }
    static QStringList QNetworkInterfaceList() {
        QStringList r; for (auto &d : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) { if (d == "lo") continue; QFile f("/sys/class/net/" + d + "/operstate"); if (f.open(QIODevice::ReadOnly) && f.readAll().trimmed() == "up") r << QString(TR("Połączenie %1: połączono\n")).arg(d); } return r;
    }
    // ---- wyszukiwanie: wyniki w menu obok menu Start, przebudowywane po każdym znaku
    QString query; QPointer<QMenu> res;
    void typed(QKeyEvent *e) {
        if (e->key() == Qt::Key_Backspace) query.chop(1); else query += e->text();
        showResults();
    }
    void showResults() {
        if (res) { res->disconnect(this); res->close(); res = nullptr; }
        if (!sm || query.trimmed().isEmpty()) { query.clear(); return; }
        auto r = new QMenu(sm); res = r; r->setAttribute(Qt::WA_DeleteOnClose); r->installEventFilter(this);
        auto head = r->addAction(icon("shell23"), QString(TR("Wyszukiwanie: „%1”")).arg(query.trimmed())); head->setEnabled(false); r->addSeparator();
        QAction *first = nullptr;
        for (auto h : findApps(query).mid(0, 20)) { AppEntry en = *h; auto a = r->addAction(entryIcon(en.icon), QString(en.name).replace("&", "&&"), [en] { runEntry(en); }); a->setData(entryId(en)); if (!first) first = a; }
        if (!first) r->addAction(TR("(Nie znaleziono programów)"))->setEnabled(false);
        connect(r, &QMenu::triggered, this, [this](QAction *a) { if (!a->data().toString().isEmpty() && sm) sm->close(); });
        connect(r, &QMenu::aboutToHide, this, [this, r] { if (res == r) { query.clear(); res = nullptr; } });   // Esc: z powrotem zwykłe menu
        r->ensurePolished(); r->winId(); auto h = r->windowHandle(); h->setTransientParent(sm->windowHandle());
        h->setProperty("_q_waylandPopupAnchorRect", QRect(0, 0, sm->width(), 1)); h->setProperty("_q_waylandPopupAnchor", QVariant::fromValue(Qt::Edges(Qt::TopEdge | Qt::RightEdge))); h->setProperty("_q_waylandPopupGravity", QVariant::fromValue(Qt::Edges(Qt::BottomEdge | Qt::RightEdge)));
        r->popup(sm->mapToGlobal(QPoint(sm->width(), 0))); if (first) r->setActiveAction(first);
    }
    Toplevel *activeTop() const { for (auto t : tops.list) if (t->active && !t->minimized) return t; return nullptr; }
    void startMenu() {
        if (sm) { sm->close(); return; } if (s10) { s10->leave(); return; }
        query.clear();
        if (closedAt.isValid() && closedAt.elapsed() < 250) return;      // kliknięcie, które właśnie zamknęło menu
        if (start10On()) {   // styl Windows 10
            appEntries(true); const QSize z = screen() ? screen()->geometry().size() : QSize(1280, 800), av = vert() ? QSize(z.width() - width(), z.height()) : QSize(z.width(), z.height() - height());
            auto m = new start10::Menu(this, desk->seen(), pos, av, pos == 0 ? QPoint(0, -1 - height()) : pos == 1 ? QPoint(0, height()) : pos == 2 ? QPoint(width(), 0) : QPoint(-1 - width(), 0));
            s10 = m; m->subs = [this](QMenu *x) { anchorSubs(x); }; m->closed = [this] { closedAt.start(); QTimer::singleShot(0, this, [this] { start->update(); }); }; anchor(m, 0); m->show(); m->setFocus(); start->update(); return;
        }
        appEntries(true); auto s = new StartMenu(this); sm = s; Menus x; x.build(s, "explorer", "IDM_STARTMENU");
        auto first = s->actions().value(0);
        for (auto &e : appEntries()) if (QStringList{"explorer", "firefox-esr", "firefox", "firefox_firefox", "cmd"}.contains(QFileInfo(e.file).completeBaseName())) { auto a = new QAction(entryIcon(e.icon), e.name, s); a->setData(entryId(e)); connect(a, &QAction::triggered, this, [e] { runEntry(e); }); s->insertAction(first, a); }
        auto sub = [&](const char *id, const char *ic) { auto m = x.m[id]; m->clear(); m->setIcon(icon(ic)); return m; };
        auto prog = sub("IDM_PROGRAMS", "shell20"); QMap<QString, QMenu *> cat;
        for (auto &e : appEntries()) { auto &m = cat[e.category]; if (!m) m = new QMenu(e.category, prog); m->addAction(entryIcon(e.icon), QString(e.name).replace("&", "&&"), [e] { runEntry(e); })->setData(entryId(e)); }
        for (auto m : cat) { m->setIcon(icon("shell20")); prog->addMenu(m); m->installEventFilter(this); }
        prog->addSeparator(); auto am = prog->addMenu(icon("shell20"), TR("Autostart"));
        for (auto &i : startupItems()) if (i.on) am->addAction(entryIcon(i.icon), QString(i.name).replace("&", "&&"), [i] { runStartup(i); });
        if (am->isEmpty()) am->addAction(TR("(Puste)"))->setEnabled(false);
        am->addSeparator(); am->addAction(icon("shell25"), TR("&Zmień programy..."), [] { launch("control startup"); });
        s->installEventFilter(this);   // prawy przycisk na programie: Otwórz / Przypnij do paska szybkiego uruchamiania; pisanie: wyszukiwanie
        for (auto m : s->findChildren<QMenu *>()) m->installEventFilter(this);
        x.m["IDM_FAVORITES"]->menuAction()->setVisible(false);
        auto docs = sub("IDM_DOCUMENTS", "shell21"); QString dd = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        docs->addAction(icon("shell235"), str("shell32", "IDS_PERSONAL"), [dd] { openPath(dd); }); docs->addSeparator();
        for (auto &f : QDir(dd).entryInfoList(QDir::Files, QDir::Time).mid(0, 12)) docs->addAction(icon("shell1"), f.fileName().replace("&", "&&"), [f] { openPath(f.filePath()); });
        auto set = x.m["IDM_SETTINGS"]; set->setIcon(icon("shell22"));
        x.on("IDM_CONTROLPANEL", [] { launch("control"); })->setIcon(icon("shell137")); x.on("IDM_TASKBARANDSTARTMENU", [] { launch("control taskbar"); })->setIcon(icon("shell40"));
        for (auto id : {"IDM_SECURITY", "IDM_NETWORKCONNECTIONS", "IDM_PRINTERSANDFAXES", "IDM_SYNCHRONIZE", "IDM_DISCONNECT", "IDM_UNDOCKCOMPUTER", "IDM_SEARCH"}) if (auto a = x.a.value(id)) a->setVisible(false);
        x.on("IDM_HELPANDSUPPORT", [] { launch("winver"); })->setIcon(icon("shell24")); x.on("IDM_RUN", [] { launch("rosway run"); })->setIcon(icon("shell25"));
        auto lo = x.on("IDM_LOGOFF", [] { QProcess::startDetached("labwc", {"--exit"}); }); lo->setIcon(icon("shell45")); lo->setText(lo->text().replace("%s", qEnvironmentVariable("USER")));
        x.on("IDM_SHUTDOWN", [] { launch("rosway shutdown"); })->setIcon(icon("shell28"));
        connect(s, &QMenu::aboutToHide, this, [this] { sm = nullptr; closedAt.start(); start->update(); }); popup(s, 0); start->update();
    }
    void barMenu(QPoint g) {
        auto m = new QMenu(this); Menus x; x.build(m, "explorer", "IDM_TRAYWND");
        x.on("ID_SHELL_CMD_SHOW_DESKTOP", [this] { toggleDesktop(); }); x.on("ID_SHELL_CMD_OPEN_TASKMGR", [] { launch("taskmgr"); }); x.on("ID_SHELL_CMD_PROPERTIES", [] { launch("control taskbar"); });
        auto lk = x.on("ID_LOCKTASKBAR", [] { cfg().setValue("taskbar/locked", !cfg().value("taskbar/locked", true).toBool()); cfg().sync(); }); lk->setCheckable(true); lk->setChecked(cfg().value("taskbar/locked", true).toBool());
        auto pm = new QMenu(TR("&Położenie paska"), m); auto gr = new QActionGroup(pm); const QStringList names{TR("&Dół ekranu"), TR("&Góra ekranu"), TR("&Lewa krawędź"), TR("&Prawa krawędź")};
        for (int i = 0; i < 4; i++) { auto a = pm->addAction(names[i], this, [this, i] { moveTo(i); }); a->setCheckable(true); a->setChecked(i == pos); gr->addAction(a); } m->insertMenu(lk, pm);
        popup(m, vert() ? mapFromGlobal(g).y() : mapFromGlobal(g).x());
    }
    void moveTo(int i) { cfg().setValue("taskbar/position", kEdges[i]); cfg().sync(); QTimer::singleShot(0, this, [this] { reload(); }); }
    // odblokowany pasek można przeciągnąć do innej krawędzi (chwytając puste miejsce)
    bool drag = false;
    void mousePressEvent(QMouseEvent *e) override { drag = e->button() == Qt::LeftButton && !cfg().value("taskbar/locked", true).toBool(); if (drag) setCursor(Qt::SizeAllCursor); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (!drag) return; drag = false; unsetCursor(); if (!screen()) return; place(); QSizeF z = screen()->geometry().size(); QPointF g = e->position() + QPointF(geometry().topLeft()); if (rect().contains(e->position().toPoint())) return;
        qreal d[4]{1 - g.y() / z.height(), g.y() / z.height(), g.x() / z.width(), 1 - g.x() / z.width()}; int n = std::min_element(d, d + 4) - d; if (n != pos) moveTo(n);
    }
    void contextMenuEvent(QContextMenuEvent *e) override { barMenu(e->globalPos()); }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::KeyPress && sm && qobject_cast<QMenu *>(o)) {
            auto ke = static_cast<QKeyEvent *>(e); if (typeKey(ke, !query.isEmpty())) { typed(ke); return true; }
            if (ke->key() == Qt::Key_Escape && !query.isEmpty()) { query.clear(); showResults(); if (sm) sm->activateWindow(); return true; }   // Esc: tylko wyniki, menu Start zostaje
            return false;
        }
        if (e->type() == QEvent::ContextMenu && qobject_cast<QMenu *>(o) && sm) {
            auto m = static_cast<QMenu *>(o); auto ce = static_cast<QContextMenuEvent *>(e); QAction *a = m->actionAt(ce->pos());
            if (!a || a->data().toString().isEmpty()) return false;
            QString id = a->data().toString(); auto cm = new QMenu(m); cm->setAttribute(Qt::WA_DeleteOnClose);
            cm->setDefaultAction(cm->addAction(TR("&Otwórz"), a, &QAction::trigger)); cm->addSeparator();
            if (pinned(id)) cm->addAction(TR("&Odepnij z paska szybkiego uruchamiania"), this, [this, id] { unpin(id); rebuildQuick(); if (sm) sm->close(); });
            else cm->addAction(TR("&Przypnij do paska szybkiego uruchamiania"), this, [this, id] { pin(id); rebuildQuick(); if (sm) sm->close(); });
            for (auto &e : appEntries()) if (entryId(e) == id) { bool on = startsUp(e); auto au = cm->addAction(TR("&Uruchamiaj po zalogowaniu"), this, [this, e, on] { setStartsUp(e, !on); if (sm) sm->close(); }); au->setCheckable(true); au->setChecked(on); break; }
            cm->ensurePolished(); cm->winId(); auto ch = cm->windowHandle(); ch->setTransientParent(m->windowHandle());   // przy kursorze: położenie względem menu, nie ekranu
            ch->setProperty("_q_waylandPopupAnchorRect", QRect(ce->pos(), QSize(1, 1))); ch->setProperty("_q_waylandPopupAnchor", QVariant::fromValue(Qt::Edges(Qt::BottomEdge | Qt::RightEdge))); ch->setProperty("_q_waylandPopupGravity", QVariant::fromValue(Qt::Edges(Qt::BottomEdge | Qt::RightEdge)));
            cm->popup(ce->globalPos()); return true;
        }
        if (o == qlw && (e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove)) { auto d = static_cast<QDropEvent *>(e); if (!dropId(d->mimeData()).isEmpty()) d->acceptProposedAction(); return true; }
        if (o == qlw && e->type() == QEvent::Drop) {
            auto d = static_cast<QDropEvent *>(e); QString id = dropId(d->mimeData()); if (id.isEmpty()) return true;
            auto l = quickItems(); int at = dropIndex(d->position().toPoint()), old = l.indexOf(id);
            if (old >= 0) { l.removeAt(old); if (old < at) at--; } l.insert(qBound(0, at, int(l.size())), id); setQuickItems(l); d->acceptProposedAction();
            QTimer::singleShot(0, this, [this] { rebuildQuick(); }); return true;
        }
        if (o == start) {
            if (e->type() == QEvent::Paint) { QPainter p(start); bool up = start->underMouse(); if (lb >= 0) liber::start(&p, start->rect(), lb, startOpen() ? 3 : up ? 2 : 1); else if (Skin::get().on()) Skin::get().start(&p, start->rect(), startOpen() ? 3 : up ? 2 : 1); else Theme::get().draw(&p, start->rect(), "Start::Button", startOpen() ? 3 : up ? 2 : 1); return true; }
            if (e->type() == QEvent::MouseButtonPress) { if (static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) startMenu(); return true; }
            if (e->type() == QEvent::ContextMenu) { auto m = new QMenu(this);
                if (start10On()) {   // skróty spod Win+X
                    m->addAction(TR("Połączenia sieciowe"), [] { launch("nm-connection-editor"); }); m->addAction(TR("Zasilanie"), [] { launch("control powercfg"); }); m->addSeparator(); m->addAction(TR("Wiersz poleceń"), [] { launch("cmd"); }); m->addAction(TR("Menedżer zadań"), [] { launch("taskmgr"); }); m->addAction(TR("Ustawienia"), [] { launch("control"); });
                    m->addAction(TR("Eksplorator plików"), [] { launch("explorer"); }); m->addAction(TR("U&ruchom…"), [] { launch("rosway run"); }); m->addSeparator(); m->addAction(TR("Zamknij lub wyloguj…"), [] { launch("rosway shutdown"); }); m->addAction(TR("Pokaż pulpit"), this, [this] { toggleDesktop(); }); m->addSeparator();
                } else m->addAction(TR("&Eksploruj"), [] { launch("explorer"); });
                m->addAction(str("explorer", "IDS_PROPERTIES"), [] { launch("control taskbar"); }); popup(m, 0); return true; }
        }
        if (o == tray && e->type() == QEvent::Paint) { if (lb >= 0) return true; QPainter p(tray); if (Skin::get().on()) { if (vert()) { p.translate(tray->width(), 0); p.rotate(90); Skin::get().tray(&p, QRect(0, 0, tray->height(), tray->width())); } else Skin::get().tray(&p, tray->rect()); } else Theme::get().draw(&p, tray->rect(), vert() ? "TrayNotifyVert::TrayNotify.Background" : "TrayNotifyHoriz::TrayNotify.Background"); return true; }
        if (o == clock && e->type() == QEvent::MouseButtonRelease) if (auto me = static_cast<QMouseEvent *>(e); me->button() == Qt::LeftButton && clock->rect().contains(me->position().toPoint())) {   // drugie kliknięcie zamyka kalendarz: wtedy to on dostaje naciśnięcie, a zegar samo puszczenie
            if (cal) cal->close(); else if (clockDown) { if (peek) peek->shut(); cal = new ClockPopup(this, pos); anchor(cal, vert() ? height() : width()); cal->show(); cal->setFocus(); } clockDown = false; }
        if (o == clock && e->type() == QEvent::MouseButtonPress) clockDown = static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton;
        return QWidget::eventFilter(o, e);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); static const char *bg[]{"TaskBar.BackgroundBottom", "TaskBar.BackgroundTop", "TaskBar.BackgroundLeft", "TaskBar.BackgroundRight"};
        p.fillRect(rect(), palette().color(QPalette::Window));   // okno jest przezroczyste, więc tło trzeba położyć samemu
        if (lb >= 0 && !desk->wall.isNull()) {
            if (glassPm.isNull() || glassPm.deviceIndependentSize().toSize() != size()) {
                const QSize z = desk->wall.deviceIndependentSize().toSize(); const QRect s(pos == 3 ? z.width() - width() : 0, pos == 0 ? z.height() - height() : 0, width(), height());
                glassPm = liber::glass(desk->seen(), s, lb, pos == 0 ? Qt::TopEdge : pos == 1 ? Qt::BottomEdge : pos == 2 ? Qt::RightEdge : Qt::LeftEdge);
            }
            p.drawPixmap(0, 0, glassPm); return;
        }
        if (Skin::get().on()) {   // motywy RetroBar znają tylko pasek poziomy: obrót tak, by górna krawędź była od strony pulpitu
            if (pos == 2) { p.translate(width(), 0); p.rotate(90); } else if (pos == 3) { p.translate(0, height()); p.rotate(-90); }
            Skin::get().taskbar(&p, vert() ? QRect(0, 0, height(), width()) : rect());
        } else if (!Theme::get().draw(&p, rect(), bg[pos]) && !Theme::get().draw(&p, rect(), bg[0])) p.fillRect(rect(), QColor(0, 80, 135));
    }
};
static QPointer<Taskbar> g_bar;
QRegion barRegion(QScreen *s) { if (!g_bar || g_bar->screen() != s) return {}; const QSize z = s->size(); const int t = g_bar->thick(); return g_bar->pos == 0 ? QRect(0, z.height() - t, z.width(), t) : g_bar->pos == 1 ? QRect(0, 0, z.width(), t) : g_bar->pos == 2 ? QRect(0, 0, t, z.height()) : QRect(z.width() - t, 0, t, z.height()); }
bool taskbarYield(QScreen *s, int px) { if (!g_bar || (px && g_bar->screen() != s)) return false; g_bar->yield(px); if (!px || g_bar->desk->screen() == s) g_bar->desk->makeRoom(px); return px && g_bar->pos == 3; }

// po ekranie logowania: tło logowania z oknem stanu przykrywa pulpit, dopóki się nie wczyta, a potem płynnie znika
class LogonFade : public QWidget {
public:
    // okno stanu jest rysowane z obrazka (bez widżetów potomnych), żeby nic nie mignęło przed nakładką ani po niej
    QColor c = logonBackground(); int alpha = 255; QWidget *st; QPixmap pix; QTimer anim; bool panel = true;
    LogonFade() {
        setAttribute(Qt::WA_TranslucentBackground); setWindowTitle(TR("Logowanie"));
        auto l = layer(this, LW::LayerOverlay, "logon-fade"); l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        st = logonStatus(nullptr, str("winlogon", "IDS_APPLYINGYOURPERSONALSETTINGS")); st->setAttribute(Qt::WA_DontShowOnScreen); st->show(); pix = st->grab();
        connect(&anim, &QTimer::timeout, this, [this] { pix = st->grab(); update(panelRect()); }); anim.start(40);
    }
    ~LogonFade() { delete st; }
    QRect panelRect() const { QRect r(QPoint(), pix.size() / pix.devicePixelRatio()); r.moveCenter(rect().center()); return r; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setCompositionMode(QPainter::CompositionMode_Source); QColor x = c; x.setAlpha(alpha); p.fillRect(rect(), x);
        if (panel) { p.setCompositionMode(QPainter::CompositionMode_SourceOver); p.drawPixmap(panelRect(), pix); }
    }
    void fade() {
        anim.stop(); panel = false; update(); playSound("ReactOS_Startup.wav");
        auto a = new QVariantAnimation(this); a->setStartValue(255); a->setEndValue(0); a->setDuration(550); a->setEasingCurve(QEasingCurve::InOutQuad);
        connect(a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { alpha = v.toInt(); update(); });
        connect(a, &QVariantAnimation::finished, this, [this] { hide(); deleteLater(); }); a->start(QAbstractAnimation::DeleteWhenStopped);
    }
};

int desktopMain() {
    qApp->setQuitOnLastWindowClosed(false); QGuiApplication::setDesktopFileName("rosway-shell");
    retireOldStyles(); vulkanRefresh();   // sterownik mógł dojść od poprzedniego logowania
    // tylko przy pierwszym starcie powłoki w sesji z ekranu logowania (nie po jej wznowieniu)
    QString faded = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/rosway-logon-faded-" + qEnvironmentVariable("LABWC_PID"); LogonFade *lf = nullptr;   // znacznik: raz na sesję labwc
    if (animationsOn() && qEnvironmentVariableIsSet("ROSWAY_FROM_LOGON") && !QFile::exists(faded)) { QFile(faded).open(QIODevice::WriteOnly); lf = new LogonFade; lf->show(); QCoreApplication::processEvents(); }
    applyLocale(); startSetup(); applyAnimations(); applyAppScheme(); QTimer::singleShot(0, [] { applyDisplayModes(); applyPower(); applyIconClicks(); }); QTimer::singleShot(1500, [] { startAutoMount(); startUpdates(); }); QTimer::singleShot(2500, [] { startAutostart(); });   // + wyłączanie ekranu, uśpienie i blokada (Opcje zasilania)   // jasne/ciemne programy, zapisana rozdzielczość i odświeżanie
    auto d = new Desktop; auto l = layer(d, LW::LayerBackground, "desktop"); d->ls = l;
    l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityOnDemand); d->show();
    startVolumeKeys(); refreshWebApps(); applyNightLight(); auto t = new Taskbar(d); g_bar = t; t->show(); t->reload(); applySidePanel(); deskCorner();
    auto srv = new QLocalServer(qApp); QString path = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/rosway-shell"; QLocalServer::removeServer(path); srv->listen(path);
    QObject::connect(srv, &QLocalServer::newConnection, t, [=] { auto s = srv->nextPendingConnection(); QObject::connect(s, &QLocalSocket::readyRead, t, [=] { QByteArray c = s->readAll().trimmed(); if (c == "start") t->startByKey(); else if (c == "nightlight") nightLightToggle(); else if (c == "desktop") t->toggleDesktop(); else if (c == "alttab") t->altTab(false); else if (c == "alttab-back") t->altTab(true); else if (c == "drag") { if (!windowMove().known) { deskDrag(true); windowDragged(); } }   /* nowszy labwc sam zgłasza przesuwanie */ else if (c.startsWith("volume-")) volumeKey(c); else if (c.startsWith("desk")) desksCommand(c); }); QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater); });
    auto fw = new QFileSystemWatcher({QFileInfo(cfg().fileName()).path()}, qApp); auto tm = new QTimer(qApp); tm->setSingleShot(true); tm->setInterval(250);
    QObject::connect(fw, &QFileSystemWatcher::directoryChanged, tm, qOverload<>(&QTimer::start)); QObject::connect(tm, &QTimer::timeout, t, [t] { cfg().sync(); applyTheme(); applyAppScheme(); applyPower(); applyAnimations(); applySidePanel(); applyNightLight(); t->reload(); deskCorner(); });
    if (lf) QTimer::singleShot(1200, lf, [lf] { lf->fade(); });   // tapeta i pasek zadań zdążą się narysować
    else QTimer::singleShot(800, [] { playSound("ReactOS_Startup.wav"); });
    return qApp->exec();
}
