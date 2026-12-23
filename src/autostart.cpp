// Autostart: programy uruchamiane raz po zalogowaniu (folder „Autostart” z menu Start).
// Wpisy dodane w RosWay: ~/.config/rosway/autostart/*.desktop (nie wpływają na inne pulpity).
// Wpisy samych programów (np. „uruchamiaj z systemem” w Discordzie): ~/.config/autostart, wyłączane w shell.conf [autostart] off.
#include "toplevels.h"
#include <QSaveFile>
using namespace ros;
static QString ownDir() { return QFileInfo(cfg().fileName()).path() + "/autostart"; }
static QString xdgDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart"; }
static QHash<QString, QString> readDesktop(const QString &path) {
    QHash<QString, QString> k; QFile f(path); if (!f.open(QIODevice::ReadOnly)) return k; bool in = false;
    for (QString s : QString::fromUtf8(f.readAll()).split('\n')) { if (s.startsWith('[')) { in = s.startsWith("[Desktop Entry]"); continue; } int e = s.indexOf('='); if (in && e > 0) k[s.left(e).trimmed()] = s.mid(e + 1).trimmed(); }
    return k;
}
static bool forUs(const QHash<QString, QString> &k) {
    auto desk = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':', Qt::SkipEmptyParts);
    auto any = [&](const QString &v) { for (auto &d : v.split(';', Qt::SkipEmptyParts)) if (desk.contains(d, Qt::CaseInsensitive)) return true; return false; };
    if (k["Hidden"] == "true" || k["X-GNOME-Autostart-enabled"] == "false" || k["Exec"].isEmpty()) return false;
    if ((k.contains("OnlyShowIn") && !any(k["OnlyShowIn"])) || (k.contains("NotShowIn") && any(k["NotShowIn"]))) return false;
    return !k.contains("TryExec") || !QStandardPaths::findExecutable(k["TryExec"]).isEmpty() || QFileInfo(k["TryExec"]).isExecutable();
}
QList<StartupItem> startupItems() {
    QStringList off = cfg().value("autostart/off").toStringList(); QList<StartupItem> l;
    auto files = [](const QString &d) { return QDir(d).entryInfoList({"*.desktop"}, QDir::Files, QDir::Name); };
    // pierwszy raz: wpisy założone wcześniej (np. dla GNOME) są widoczne, ale wyłączone; włączają się tylko te, które dojdą później
    if (!cfg().contains("autostart/off")) { for (auto &f : files(xdgDir())) off << f.fileName(); cfg().setValue("autostart/off", off); cfg().sync(); }
    for (bool own : {true, false}) for (auto &f : files(own ? ownDir() : xdgDir())) {
        auto k = readDesktop(f.filePath()); if (!forUs(k)) continue;
        StartupItem i; i.id = f.fileName(); i.name = english() ? k["Name"] : k.value("Name[pl]", k["Name"]); if (i.name.isEmpty()) i.name = f.completeBaseName();
        i.exec = k["Exec"]; i.icon = k["Icon"]; i.terminal = k["Terminal"] == "true"; i.delay = qBound(0, k["X-GNOME-Autostart-Delay"].toInt(), 120); i.own = own; i.on = !off.contains((own ? "rosway:" : "") + i.id); l << i;
    }
    return l;
}
static void saveItems(const QList<StartupItem> &l) {
    QSet<QString> keep; QStringList off; QDir().mkpath(ownDir());
    for (auto &i : l) {
        if (!i.on) off << (i.own ? "rosway:" : "") + i.id;
        if (!i.own) continue; keep << i.id; QString p = ownDir() + "/" + i.id; if (QFile::exists(p)) continue;
        auto line = [](QString s) { return s.replace('\n', ' '); };
        QSaveFile f(p); if (f.open(QIODevice::WriteOnly)) { f.write(QString("[Desktop Entry]\nType=Application\nName=%1\nExec=%2\nIcon=%3\nTerminal=%4\n").arg(line(i.name), line(i.exec), line(i.icon), i.terminal ? "true" : "false").toUtf8()); f.commit(); }
    }
    for (auto &f : QDir(ownDir()).entryInfoList({"*.desktop"}, QDir::Files)) if (!keep.contains(f.fileName())) QFile::remove(f.filePath());
    for (auto &f : QDir(xdgDir()).entryInfoList({"*.desktop"}, QDir::Files)) { bool shown = false; for (auto &i : l) shown |= !i.own && i.id == f.fileName(); if (!shown && cfg().value("autostart/off").toStringList().contains(f.fileName())) off << f.fileName(); }   // niewidoczne w RosWay zachowują stan
    cfg().setValue("autostart/off", off); cfg().sync();
}
static StartupItem fromEntry(const AppEntry &e) { StartupItem i; i.id = QFileInfo(e.file).completeBaseName() + ".desktop"; i.name = e.name; i.exec = e.exec; i.icon = e.icon; i.terminal = e.terminal; i.own = true; return i; }
bool startsUp(const AppEntry &e) { QString id = QFileInfo(e.file).completeBaseName() + ".desktop"; for (auto &i : startupItems()) if (i.own && i.on && i.id == id) return true; return false; }
void setStartsUp(const AppEntry &e, bool on) {
    auto n = fromEntry(e); auto l = startupItems(); l.removeIf([&](const StartupItem &i) { return i.own && i.id == n.id; }); if (on) l << n; saveItems(l);
}
bool runStartup(const StartupItem &i) {   // Exec według specyfikacji XDG: cudzysłowy jak w powłoce, bez kodów %f %U…
    QString c = i.exec; c.replace("%%", QChar(1)); c.remove(QRegularExpression("%[a-zA-Z]")); c.replace(QChar(1), "%");
    return QProcess::startDetached("/bin/sh", {"-c", (i.terminal ? newTerminal() ? "exec cmd " : "exec foot " : "exec ") + c.trimmed()}, QDir::homePath());
}
// raz na sesję: powłoka bywa uruchamiana ponownie (zmiana ikon, aktualizacja), programy nie mogą wtedy ruszyć drugi raz
void startAutostart() {
    auto l = startupItems(); QString s = qEnvironmentVariable("LABWC_PID"); if (s.isEmpty()) s = qEnvironmentVariable("WAYLAND_DISPLAY");
    QFile m(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/rosway-autostart-" + s); if (m.exists() || !m.open(QIODevice::WriteOnly)) return;
    for (auto &i : l) if (i.on) QTimer::singleShot(i.delay * 1000, qApp, [i] { if (!runStartup(i)) qWarning() << "autostart:" << i.name; });
}

// wybór z zainstalowanych programów
static bool pickApp(QWidget *p, AppEntry &out) {
    QDialog d(p); d.setWindowTitle(TR("Dodaj program")); auto v = new QVBoxLayout(&d); v->addWidget(new QLabel(TR("Wybierz program, który ma się uruchamiać po zalogowaniu:")));
    auto f = new QLineEdit; f->setPlaceholderText(TR("Szukaj")); f->setClearButtonEnabled(true); v->addWidget(f); auto w = new QListWidget; w->setIconSize({16, 16}); v->addWidget(w); auto &apps = appEntries(true);
    for (int i = 0; i < apps.size(); i++) { auto it = new QListWidgetItem(entryIcon(apps[i].icon), apps[i].name, w); it->setData(Qt::UserRole, i); }
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); v->addWidget(bb); auto ok = bb->button(QDialogButtonBox::Ok); ok->setEnabled(false);
    QObject::connect(w, &QListWidget::itemSelectionChanged, &d, [=] { ok->setEnabled(!w->selectedItems().isEmpty()); }); QObject::connect(w, &QListWidget::itemDoubleClicked, &d, &QDialog::accept);
    QObject::connect(f, &QLineEdit::textChanged, &d, [=](const QString &t) { QListWidgetItem *first = nullptr; for (int i = 0; i < w->count(); i++) { auto it = w->item(i); bool h = !it->text().contains(t.trimmed(), Qt::CaseInsensitive); it->setHidden(h); if (!h && !first) first = it; } w->clearSelection(); if (first && !t.trimmed().isEmpty()) w->setCurrentItem(first); });
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); d.resize(340, 380); f->setFocus();
    if (d.exec() != QDialog::Accepted || w->selectedItems().isEmpty()) return false; out = apps[w->selectedItems()[0]->data(Qt::UserRole).toInt()]; return true;
}
static bool askCommand(QWidget *p, StartupItem &i) {
    QDialog d(p); d.setWindowTitle(TR("Dodaj polecenie")); auto g = new QGridLayout(&d); auto n = new QLineEdit, c = new QLineEdit; c->setMinimumWidth(280); auto b = new QPushButton(TR("&Przeglądaj...")); auto t = new QCheckBox(TR("Uruchom w &wierszu poleceń"));
    auto ln = new QLabel(TR("&Nazwa:")), lc = new QLabel(TR("P&olecenie:")); ln->setBuddy(n); lc->setBuddy(c); g->addWidget(ln, 0, 0); g->addWidget(n, 0, 1, 1, 2); g->addWidget(lc, 1, 0); g->addWidget(c, 1, 1); g->addWidget(b, 1, 2); g->addWidget(t, 2, 1, 1, 2);
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); g->addWidget(bb, 3, 0, 1, 3); auto ok = bb->button(QDialogButtonBox::Ok); ok->setEnabled(false); QObject::connect(c, &QLineEdit::textChanged, &d, [=](const QString &s) { ok->setEnabled(!s.trimmed().isEmpty()); });
    QObject::connect(b, &QPushButton::clicked, &d, [&] { QString f = QFileDialog::getOpenFileName(&d, TR("Przeglądaj"), QDir::homePath()); if (f.isEmpty()) return; if (n->text().isEmpty()) n->setText(QFileInfo(f).completeBaseName()); c->setText(QString("'%1'").arg(f.replace("'", "'\\''"))); });
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); if (d.exec() != QDialog::Accepted) return false;
    i.exec = c->text().trimmed().replace("%", "%%"); i.name = n->text().trimmed(); if (i.name.isEmpty()) i.name = QFileInfo(c->text().trimmed().section(' ', 0, 0)).fileName(); i.terminal = t->isChecked(); i.own = true; i.icon = "/usr/share/rosway/icons/48/shell3.png"; return true;
}
void startupDialog() {
    QDialog d; d.setWindowTitle(TR("Autostart")); d.setWindowIcon(icon("shell25")); auto l = std::make_shared<QList<StartupItem>>(startupItems()); auto v = new QVBoxLayout(&d);
    auto info = new QLabel(TR("Zaznaczone programy uruchamiają się po zalogowaniu do AtomDE.")); info->setWordWrap(true); v->addWidget(info); auto h = new QHBoxLayout; v->addLayout(h);
    auto w = new QTreeWidget; w->setRootIsDecorated(false); w->setHeaderLabels({TR("Program"), TR("Polecenie"), TR("Dodane przez")}); w->setIconSize({16, 16}); h->addWidget(w, 1); auto bx = new QVBoxLayout; h->addLayout(bx);
    auto add = new QPushButton(TR("&Dodaj program...")), cmd = new QPushButton(TR("Dodaj &polecenie...")), del = new QPushButton(TR("&Usuń")), run = new QPushButton(TR("U&ruchom teraz")); for (auto b : {add, cmd, del, run}) { b->setAutoDefault(false); bx->addWidget(b); } bx->addStretch();
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); v->addWidget(bb); auto ap = bb->button(QDialogButtonBox::Apply); ap->setEnabled(false);
    auto sel = [=] { auto i = w->currentItem(); return i ? i->data(0, Qt::UserRole).toInt() : -1; };
    auto state = [=] { int i = sel(); del->setEnabled(i >= 0 && (*l)[i].own); del->setToolTip(i >= 0 && !(*l)[i].own ? TR("Ten wpis należy do programu. Odznacz go, aby się nie uruchamiał.") : QString()); run->setEnabled(i >= 0); };
    auto fill = [=](int cur) { QSignalBlocker q(w); w->clear(); for (int i = 0; i < l->size(); i++) { auto &x = (*l)[i]; auto it = new QTreeWidgetItem(w, {x.name, QString(x.exec).replace("%%", "%"), x.own ? "AtomDE" : TR("program")}); it->setCheckState(0, x.on ? Qt::Checked : Qt::Unchecked); it->setIcon(0, entryIcon(x.icon)); it->setToolTip(1, it->text(1)); it->setData(0, Qt::UserRole, i); if (i == cur) w->setCurrentItem(it); } state(); };
    auto put = [=](StartupItem n, bool uniq) {   // ten sam program tylko raz; polecenia dostają własną nazwę pliku
        if (uniq) { QString b = n.name.toLower().replace(QRegularExpression("[^a-z0-9]+"), "-"); int k = 1; auto used = [&](const QString &id) { for (auto &x : *l) if (x.own && x.id == id) return true; return QFile::exists(ownDir() + "/" + id); }; do n.id = QString("polecenie-%1-%2.desktop").arg(b).arg(k++); while (used(n.id)); }
        for (int i = 0; i < l->size(); i++) if ((*l)[i].own && (*l)[i].id == n.id) { (*l)[i].on = true; fill(i); ap->setEnabled(true); return; }
        *l << n; fill(l->size() - 1); ap->setEnabled(true);
    };
    QObject::connect(w, &QTreeWidget::currentItemChanged, &d, state); QObject::connect(w, &QTreeWidget::itemChanged, &d, [=](QTreeWidgetItem *it, int c) { if (c) return; (*l)[it->data(0, Qt::UserRole).toInt()].on = it->checkState(0) == Qt::Checked; ap->setEnabled(true); });
    QObject::connect(add, &QPushButton::clicked, &d, [&, put] { AppEntry e; if (pickApp(&d, e)) put(fromEntry(e), false); }); QObject::connect(cmd, &QPushButton::clicked, &d, [&, put] { StartupItem i; if (askCommand(&d, i)) put(i, true); });
    QObject::connect(del, &QPushButton::clicked, &d, [=] { int i = sel(); if (i < 0 || !(*l)[i].own) return; l->removeAt(i); fill(qMin(i, int(l->size()) - 1)); ap->setEnabled(true); }); QObject::connect(run, &QPushButton::clicked, &d, [=] { if (int i = sel(); i >= 0) runStartup((*l)[i]); });
    auto save = [=] { saveItems(*l); ap->setEnabled(false); }; QObject::connect(ap, &QPushButton::clicked, &d, save); QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&, save] { save(); d.accept(); }); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    fill(0); w->setColumnWidth(0, 170); w->setColumnWidth(1, 190); d.resize(620, 340); d.exec();
}
