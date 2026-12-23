// „Otwórz za pomocą” jak w Windows 10: podmenu z pasującymi programami, okno „Jak chcesz otworzyć ten plik?” i wybór programu domyślnego.
// Wybór „zawsze” trafia do ~/.config/mimeapps.list, więc widzą go też inne programy; rozszerzenia nieznane systemowi są w shell.conf [openwith].
#include "ros.h"
using namespace ros;
namespace {
struct App { QString id, name, icon, file, exec; bool terminal = false, hidden = false; QStringList mimes; };
QString configDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation); }
QString appsDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications"; }

QList<App> allApps() {
    QList<App> l; QSet<QString> seen; const QStringList desk = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':', Qt::SkipEmptyParts);
    auto here = [&](const QString &v) { for (auto &d : v.split(';', Qt::SkipEmptyParts)) if (desk.contains(d, Qt::CaseInsensitive)) return true; return false; };
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (auto d : {QDir::homePath() + "/.local/share/applications", QString("/usr/local/share/applications"), QString("/usr/share/applications")}) if (!dirs.contains(d)) dirs << d;
    for (auto &dir : dirs) for (auto &fi : QDir(dir).entryInfoList({"*.desktop"}, QDir::Files)) {
        if (seen.contains(fi.fileName())) continue; seen << fi.fileName(); QFile f(fi.filePath()); if (!f.open(QIODevice::ReadOnly)) continue;
        QHash<QString, QString> k; bool in = false;
        for (auto &s : QString::fromUtf8(f.readAll()).split('\n')) { if (s.startsWith('[')) { in = s.startsWith("[Desktop Entry]"); continue; } int e = s.indexOf('='); if (in && e > 0) k[s.left(e).trimmed()] = s.mid(e + 1).trimmed(); }
        if (k["Type"] != "Application" || k["Hidden"] == "true" || k["Exec"].isEmpty()) continue;
        if (const QString t = k["TryExec"]; !t.isEmpty() && QStandardPaths::findExecutable(t).isEmpty() && !QFileInfo(t).isExecutable()) continue;
        App a; a.id = fi.fileName(); a.file = fi.filePath(); a.name = english() ? k["Name"] : k.value("Name[pl]", k["Name"]); a.icon = k["Icon"]; a.exec = k["Exec"]; a.terminal = k["Terminal"] == "true"; a.mimes = k["MimeType"].split(';', Qt::SkipEmptyParts);
        a.hidden = k["NoDisplay"] == "true" || (k.contains("OnlyShowIn") && !here(k["OnlyShowIn"])) || (k.contains("NotShowIn") && here(k["NotShowIn"])); l << a;
    }
    std::sort(l.begin(), l.end(), [](auto &a, auto &b) { return QString::localeAwareCompare(a.name, b.name) < 0; }); return l;
}
const App *byId(const QList<App> &l, const QString &id) { if (!id.isEmpty()) for (auto &a : l) if (a.id == id) return &a; return nullptr; }

// ---- typ pliku: MIME albo samo rozszerzenie, gdy system go nie zna (inaczej wybór dla „.xyz” objąłby wszystkie nieznane pliki)
struct Kind { QMimeType mime; QString ext; bool any = false; };   // any: nie ma czego zapamiętać
Kind kindOf(const QString &path) {
    QMimeDatabase db; QFileInfo f(path); Kind k; k.mime = db.mimeTypeForFile(f);
    if (!f.suffix().isEmpty() && !f.completeBaseName().isEmpty() && db.mimeTypeForFile(f, QMimeDatabase::MatchExtension).isDefault()) k.ext = f.suffix().toLower();
    k.any = k.ext.isEmpty() && (k.mime.isDefault() || k.mime.name() == "application/x-zerosize"); return k;
}
QString extKey(const QString &ext) { return "openwith/" + ext; }

// ---- mimeapps.list użytkownika
QStringList listed(const QString &group, const QString &mime) {
    QFile f(configDir() + "/mimeapps.list"); if (!f.open(QIODevice::ReadOnly)) return {}; bool in = false;
    for (auto &s : QString::fromUtf8(f.readAll()).split('\n')) { if (s.startsWith('[')) { in = s.trimmed() == "[" + group + "]"; continue; } int e = s.indexOf('='); if (in && e > 0 && s.left(e).trimmed() == mime) return s.mid(e + 1).trimmed().split(';', Qt::SkipEmptyParts); }
    return {};
}
void setLine(QStringList &l, const QString &group, const QString &mime, const QString &value) {   // reszta pliku zostaje bez zmian; pusta wartość usuwa wpis
    int at = -1; for (int i = 0; i < l.size(); i++) if (l[i].trimmed() == "[" + group + "]") { at = i; break; }
    if (at < 0) { if (value.isEmpty()) return; while (!l.isEmpty() && l.last().trimmed().isEmpty()) l.removeLast(); if (!l.isEmpty()) l << ""; l << "[" + group + "]" << mime + "=" + value << ""; return; }
    for (int i = at + 1; i < l.size() && !l[i].startsWith('['); i++) if (int e = l[i].indexOf('='); e > 0 && l[i].left(e).trimmed() == mime) { if (value.isEmpty()) l.removeAt(i); else l[i] = mime + "=" + value; return; }
    if (!value.isEmpty()) l.insert(at + 1, mime + "=" + value);
}
bool setDefault(const Kind &k, const QString &id) {
    if (!k.ext.isEmpty()) { cfg().setValue(extKey(k.ext), id); cfg().sync(); return cfg().status() == QSettings::NoError; }
    const QString p = configDir() + "/mimeapps.list", m = k.mime.name(); QStringList l; QFile f(p);
    if (f.exists()) { if (!f.open(QIODevice::ReadOnly)) return false; l = QString::fromUtf8(f.readAll()).split('\n'); f.close(); }
    QStringList add = listed("Added Associations", m), rem = listed("Removed Associations", m); add.removeAll(id); add.prepend(id); rem.removeAll(id);
    setLine(l, "Default Applications", m, id); setLine(l, "Added Associations", m, add.join(';') + ";"); setLine(l, "Removed Associations", m, rem.isEmpty() ? QString() : rem.join(';') + ";");
    QDir().mkpath(configDir()); QSaveFile o(p); return o.open(QIODevice::WriteOnly) && o.write(l.join('\n').toUtf8()) >= 0 && o.commit();
}

QList<App> suited(const QList<App> &all, const Kind &k) {   // najpierw dodane przez użytkownika, potem od typu najbardziej do najmniej dokładnego
    QList<App> r; const QStringList rem = listed("Removed Associations", k.mime.name()); QSet<QString> in; auto put = [&](const App &a) { if (!in.contains(a.id)) { in << a.id; r << a; } };
    for (auto &id : listed("Added Associations", k.mime.name())) if (auto a = byId(all, id)) put(*a);
    QMimeDatabase db; QStringList types{k.mime.name()}; for (auto &n : k.mime.allAncestors()) if (n != "application/octet-stream") types << n;
    for (auto &n : types) { QStringList same = db.mimeTypeForName(n).aliases(); same << n; for (auto &a : all) if (!a.hidden && !rem.contains(a.id)) for (auto &m : a.mimes) if (same.contains(m)) { put(a); break; } }
    return r;
}
QString builtin(const QString &path, const QMimeType &t) {   // własne programy pulpitu, dopóki użytkownik nie wybierze innych
    const QString m = t.name();
    if (m.startsWith("image/") && QImageReader::supportedMimeTypes().contains(m.toLatin1())) return "shimgvw";
    return m.startsWith("text/") || QFileInfo(path).size() == 0 || m.contains("json") || m.contains("xml") ? "notepad" : "";
}
const App *chosen(const QList<App> &all, const Kind &k) {   // wybrany przez użytkownika
    if (!k.ext.isEmpty()) { cfg().sync(); return byId(all, cfg().value(extKey(k.ext)).toString()); }
    for (auto &id : listed("Default Applications", k.mime.name())) if (auto a = byId(all, id)) return a;
    return nullptr;
}
const App *system(const QList<App> &all, const Kind &k) {   // domyślny według systemu
    if (k.any && k.mime.isDefault()) return nullptr; QProcess p; p.start("xdg-mime", {"query", "default", k.mime.name()}); if (!p.waitForFinished(3000)) p.kill();
    if (auto a = byId(all, QString::fromUtf8(p.readAllStandardOutput()).trimmed())) return a;
    auto s = suited(all, k); return s.isEmpty() ? nullptr : byId(all, s[0].id);
}
const App *current(const QList<App> &all, const QString &path, const Kind &k) {
    if (auto a = chosen(all, k)) return a; if (const QString b = builtin(path, k.mime); !b.isEmpty()) return byId(all, b + ".desktop"); return system(all, k);
}

bool runWith(const App &a, const QString &path) {
    QStringList l = execArgs(a.exec, QFileInfo(path).absoluteFilePath(), a.name, a.file); if (a.terminal) l.prepend(newTerminal() ? "cmd" : "foot");
    const QString prog = l.isEmpty() ? QString() : l.takeFirst(); if (!prog.isEmpty() && !QStandardPaths::findExecutable(prog).isEmpty() && QProcess::startDetached(prog, l, QDir::homePath())) return true;
    QMessageBox::warning(QApplication::activeWindow(), a.name, str("shell32", "IDS_INVALID_PROGRAM")); return false;
}
bool ownProgram(const QString &file, App &a) {   // plik wykonywalny wskazany ręcznie; wpis powstaje dopiero przy „zawsze”
    QFileInfo f(file); if (!f.isFile() || !f.isExecutable()) return false; QString q; for (auto c : f.absoluteFilePath()) { if (QString("\"`$\\").contains(c)) q += '\\'; if (c == '%') q += '%'; q += c; }
    a = {}; a.name = f.completeBaseName(); a.exec = "\"" + q.replace("\\", "\\\\") + "\" %f"; a.icon = "application-x-executable"; a.hidden = true;
    a.id = "userapp-" + QString(a.name).replace(QRegularExpression("[^A-Za-z0-9]+"), "-") + "-" + QCryptographicHash::hash(f.absoluteFilePath().toUtf8(), QCryptographicHash::Sha1).toHex().left(6) + ".desktop"; a.file = appsDir() + "/" + a.id; return true;
}
bool writeEntry(const App &a) {
    QDir().mkpath(appsDir()); QString n = a.name; n.replace(QRegularExpression("[\\r\\n\\\\]"), " "); QSaveFile o(a.file);
    return o.open(QIODevice::WriteOnly) && o.write(QString("[Desktop Entry]\nType=Application\nName=%1\nExec=%2\nIcon=%3\nNoDisplay=true\n").arg(n, a.exec, a.icon).toUtf8()) >= 0 && o.commit();
}

// ---- okno wyboru
class Chooser : public QDialog {
    enum { Id = Qt::UserRole, What }; enum { AppItem, More, Browse, Head };
    QString path; bool set, wide = false; Kind k; QList<App> all; QString now; QListWidget *w = new QListWidget; QLineEdit *find = new QLineEdit; QCheckBox *always = new QCheckBox; QPushButton *ok;
    QListWidgetItem *add(int what, const QString &t, const QIcon &i = {}, const QString &id = {}) {
        auto it = new QListWidgetItem(i, t, w); it->setData(What, what); it->setData(Id, id); it->setSizeHint({0, what == Head ? 30 : 42});
        if (what == Head) { it->setFlags(Qt::NoItemFlags); it->setForeground(palette().color(QPalette::Text)); QFont f = w->font(); f.setBold(true); it->setFont(f); it->setTextAlignment(Qt::AlignLeft | Qt::AlignBottom); }
        return it;
    }
    QListWidgetItem *app(const App &a) { auto i = add(AppItem, a.name, entryIcon(a.icon), a.id); i->setToolTip(a.name); return i; }
    void fillList() {
        w->clear(); QSet<QString> in; const QString t = find->text().trimmed(); auto fits = [&](const App &a) { return t.isEmpty() || a.name.contains(t, Qt::CaseInsensitive); }; QListWidgetItem *first = nullptr;
        if (auto a = byId(all, now); a && fits(*a)) { add(Head, set ? TR("Obecnie używana aplikacja") : TR("Kontynuuj korzystanie z tej aplikacji")); first = app(*a); in << a->id; }
        QList<App> o; for (auto &a : suited(all, k)) if (!in.contains(a.id) && fits(a)) { o << a; in << a.id; }
        if (wide) for (auto &a : all) if (!a.hidden && !in.contains(a.id) && fits(a)) { o << a; in << a.id; }
        if (!o.isEmpty()) add(Head, first ? TR("Inne opcje") : TR("Programy")); for (auto &a : o) { auto i = app(a); if (!first) first = i; }
        if (!wide) add(More, TR("Więcej aplikacji"), icon("shell20")); else add(Browse, TR("Wyszukaj inną aplikację na tym komputerze…"), icon("shell4"));
        if (first) w->setCurrentItem(first); ok->setEnabled(w->currentItem());
    }
    void more() { wide = true; find->show(); const int y = w->verticalScrollBar()->value(); fillList(); w->verticalScrollBar()->setValue(y); find->setFocus(); }
    void browse() {
        const QString f = QFileDialog::getOpenFileName(this, TR("Otwórz za pomocą"), "/usr/bin"); if (f.isEmpty()) return;
        App a; if (!ownProgram(f, a)) { QMessageBox::warning(this, windowTitle(), TR("Ten plik nie jest programem. Wybierz plik, który można uruchomić.")); return; } finish(a, true);
    }
    void finish(const App &a, bool own = false) {
        if ((set || always->isChecked()) && ((own && !writeEntry(a)) || !setDefault(k, a.id))) { QMessageBox::warning(this, windowTitle(), TR("Nie udało się zapisać wyboru programu.")); return; }
        if (set || runWith(a, path)) QDialog::accept();
    }
    void act(QListWidgetItem *i) { if (!i) return; const int t = i->data(What).toInt(); if (t == More) more(); else if (t == Browse) browse(); else if (auto a = byId(all, i->data(Id).toString())) finish(App(*a)); }
public:
    Chooser(const QString &p, bool s, QWidget *parent) : QDialog(parent), path(QFileInfo(p).absoluteFilePath()), set(s), k(kindOf(path)), all(allApps()) {
        if (auto a = current(all, path, k)) now = a->id;
        const QFileInfo f(path); setWindowTitle(TR("Otwórz za pomocą")); setWindowIcon(icon("shell1")); auto v = new QVBoxLayout(this); v->setContentsMargins(16, 14, 16, 14); v->setSpacing(10);
        const QString type = k.any ? QString() : !f.suffix().isEmpty() && !f.completeBaseName().isEmpty() ? "." + f.suffix().toLower() : k.mime.comment();
        auto h = new QLabel(set && !type.isEmpty() ? TR("Jak od teraz otwierać pliki %1?").arg(type) : TR("Jak chcesz otworzyć ten plik?")); QFont hf = h->font(); hf.setPointSizeF(hf.pointSizeF() * 1.45); h->setFont(hf); h->setWordWrap(true); v->addWidget(h);
        auto n = new QLabel(fontMetrics().elidedText(f.fileName(), Qt::ElideMiddle, 340)); n->setToolTip(f.fileName().toHtmlEscaped()); v->addWidget(n);
        find->setPlaceholderText(TR("Szukaj")); find->setClearButtonEnabled(true); find->hide(); v->addWidget(find); w->setIconSize({32, 32}); w->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); w->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); w->setTextElideMode(Qt::ElideRight); v->addWidget(w, 1);
        always->setText(TR("&Zawsze używaj tej aplikacji do otwierania plików %1").arg(type)); always->setVisible(!set && !type.isEmpty()); v->addWidget(always);
        auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); ok = bb->button(QDialogButtonBox::Ok); ok->setDefault(true); bb->button(QDialogButtonBox::Cancel)->setText(TR("Anuluj")); v->addWidget(bb);
        connect(bb, &QDialogButtonBox::accepted, this, [this] { act(w->currentItem()); }); connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(w, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) { if (i->data(What).toInt() == More) QTimer::singleShot(0, this, [this] { more(); }); else if (i->data(What).toInt() == Browse) QTimer::singleShot(0, this, [this] { browse(); }); });
        connect(w, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *i) { if (i->data(What).toInt() == AppItem) act(i); });
        connect(w, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *i) { ok->setEnabled(i); }); connect(find, &QLineEdit::textChanged, this, [this] { fillList(); });
        if (now.isEmpty() && suited(all, k).isEmpty()) { wide = true; find->show(); }   // nic nie pasuje: od razu wszystkie programy
        fillList(); resize(400, 500); if (wide) find->setFocus(); else w->setFocus();
    }
};
void choose(const QString &path) { QProcess::startDetached(QCoreApplication::applicationFilePath(), {"openwith", QFileInfo(path).absoluteFilePath()}); }
bool openable(const QString &path) {   // skróty i programy uruchamia się, a nie otwiera
    QFileInfo f(path); if (!f.isFile() || f.suffix().compare("desktop", Qt::CaseInsensitive) == 0) return false; const QString m = QMimeDatabase().mimeTypeForFile(f).name(); return !(f.isExecutable() && (m.contains("executable") || m.contains("sharedlib")));
}
}

void openFile(const QString &path) {   // podwójne kliknięcie: wybór użytkownika, program pulpitu, program systemu, a bez nich pytanie
    const auto all = allApps(); const Kind k = kindOf(path); if (auto a = chosen(all, k)) { runWith(*a, path); return; }
    if (const QString b = builtin(path, k.mime); !b.isEmpty()) { QProcess::startDetached(b, {path}); return; }
    if (auto a = system(all, k)) runWith(*a, path); else choose(path);
}
void openWithMenu(QMenu *m, const QString &path) {
    if (!openable(path)) return; const auto s = suited(allApps(), kindOf(path)).mid(0, 8);
    if (s.isEmpty()) { m->addAction(TR("Otwórz &za pomocą…"), m, [path] { choose(path); }); return; }
    auto o = m->addMenu(TR("Otwórz &za pomocą")); for (auto &a : s) o->addAction(entryIcon(a.icon), QString(a.name).replace("&", "&&"), o, [a, path] { runWith(a, path); });
    o->addSeparator(); o->addAction(TR("&Wybierz inną aplikację…"), o, [path] { choose(path); });
}
bool openWithInfo(const QString &path, QString &name, QIcon &ic) {   // właściwości pliku; false: nie dotyczy
    if (!openable(path)) return false; const auto all = allApps(); auto a = current(all, path, kindOf(path)); name = a ? a->name : TR("Nieznana aplikacja"); ic = a ? entryIcon(a->icon) : QIcon(); return true;
}
bool openWithChange(const QString &path, QWidget *parent) { return Chooser(path, true, parent).exec() == QDialog::Accepted; }
bool openWithCanChange(const QString &path) { return !kindOf(path).any; }
int openWithMain(const QStringList &a) {
    const bool set = a.value(0) == "--set"; QString p = a.value(set ? 1 : 0); if (p.startsWith("file://")) p = QUrl(p).toLocalFile(); if (!QFileInfo(p).isFile()) { qWarning("rosway openwith [--set] PLIK"); return 2; }
    return Chooser(p, set && !kindOf(p).any, nullptr).exec() == QDialog::Accepted ? 0 : 1;
}
