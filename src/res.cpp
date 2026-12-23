#include <QTimer>
#include "ros.h"
#include <QLibraryInfo>
#include <QTranslator>
namespace ros {
QString dataDir() {
    // ROSWAY_DATA, potem zasoby wersji rozwojowej (serwer MCP, narzędzie zbuduj), na końcu instalacja
    static QString d = qEnvironmentVariableIsSet("ROSWAY_DATA") ? qEnvironmentVariable("ROSWAY_DATA")
                     : QFile::exists(QDir::homePath() + "/.local/share/rosway/dev/assets/rc") ? QDir::homePath() + "/.local/share/rosway/dev/assets" : QString("/usr/share/rosway");
    return d;
}
bool papirus() { return cfg().value("icons").toString() == "papirus"; }
QIcon icon(const QString &name) {
    static const bool pap = papirus();   // zmiana ikon uruchamia powłokę ponownie
    const bool dark = Theme::get().dark() && (name == "explorer250" || name == "explorer251");   // czarne strzałki Wstecz i Dalej
    static QHash<QString, QIcon> c;
    auto it = c.find(dark ? name + "*" : name);
    if (it != c.end()) return *it;
    QIcon i;
    QString set = pap && QFile::exists(QString("%1/papirus/48/%2.png").arg(dataDir(), name)) ? "papirus" : "icons";
    for (int s : {16, 24, 32, 48, 96}) {   // 96: tylko ikony pulpitu z Papirusa
        QString f = QString("%1/%2/%3/%4.png").arg(dataDir(), set).arg(s).arg(name); if (s == 96 && !QFile::exists(f)) continue;
        if (dark) { QImage m(f); if (!m.isNull()) { m.invertPixels(); i.addPixmap(QPixmap::fromImage(m)); } }
        else i.addFile(f, {s, s});
    }
    return c[dark ? name + "*" : name] = i;
}
QPixmap bmp(const QString &n) { return QPixmap(dataDir() + "/bmp/" + n + ".png"); }
static int g_en = -1;
static QHash<QByteArray, QJsonObject> &modCache() { static QHash<QByteArray, QJsonObject> c; return c; }
static const QJsonObject &mod(const char *m) {
    auto &c = modCache();
    auto it = c.find(m);
    if (it != c.end()) return *it;
    QFile f(dataDir() + (english() ? "/rc/en/" : "/rc/") + m + ".json");
    if (!f.open(QIODevice::ReadOnly)) qWarning() << "brak zasobów" << f.fileName();
    // okna przeniesione z ReactOS pokazują nazwę tego pulpitu; podpis autorów zostaje
    QByteArray j = f.readAll(); j.replace("ReactOS Team", "\x01").replace("ReactOS", "AtomDE").replace("\x01", "ReactOS Team"); return c[m] = QJsonDocument::fromJson(j).object();
}
QString str(const char *m, const QString &id) { return mod(m)["strings"][id].toString(id); }
QString strip(QString s) { return s.remove('&'); }
QSettings &cfg() { static QSettings s(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/rosway/shell.conf", QSettings::IniFormat); return s; }
bool launch(const QString &cmd, const QString &dir) {
    QStringList a = QProcess::splitCommand(cmd);
    if (a.isEmpty()) return false;
    QString prog = a.takeFirst();
    if (QStandardPaths::findExecutable(prog).isEmpty()) return false;
    return QProcess::startDetached(prog, a, dir.isEmpty() ? QDir::homePath() : dir);
}
// ---- pliki .desktop: uruchamiają dowolne polecenie, więc bez pytania działają tylko skróty zainstalowanych programów
static bool installedEntry(const QFileInfo &f) {   // leży w katalogu programów albo jest dowiązaniem do takiego pliku
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation); for (auto d : {QDir::homePath() + "/.local/share/applications", QString("/usr/local/share/applications"), QString("/usr/share/applications")}) dirs << d;
    QSet<QString> real; for (auto &d : dirs) if (QString c = QFileInfo(d).canonicalFilePath(); !c.isEmpty()) real << c;
    for (auto &p : {f.absoluteFilePath(), f.symLinkTarget(), f.canonicalFilePath()}) if (!p.isEmpty() && real.contains(QFileInfo(QFileInfo(p).absolutePath()).canonicalFilePath())) return true;
    return false;
}
QStringList execArgs(const QString &value, const QString &file, const QString &name, const QString &entry) {   // Exec według specyfikacji: \\ i \s w wartości, potem argumenty w cudzysłowach; kody %f %U tylko z plikiem do otwarcia
    QString s; for (int i = 0; i < value.size(); i++) { if (value[i] != '\\' || i + 1 == value.size()) { s += value[i]; continue; } QChar c = value[++i]; if (c == 's') s += ' '; else if (c == 'n') s += '\n'; else if (c == 't') s += '\t'; else if (c == 'r') s += '\r'; else if (c == '\\') s += c; else { s += '\\'; s += c; } }
    QStringList r; QString cur; bool q = false, any = false, used = file.isEmpty();
    for (int i = 0; i < s.size(); i++) {
        const QChar c = s[i];
        if (c == '\\' && i + 1 < s.size()) { cur += s[++i]; any = true; }
        else if (c == '"') { q = !q; any = true; }
        else if (c.isSpace() && !q) { if (any) r << cur; cur.clear(); any = false; }
        else if (c == '%' && i + 1 < s.size()) { const QChar k = s[++i]; QString v; if (k == '%') v = "%"; else if (!file.isEmpty()) { if (k == 'f' || k == 'F') v = file; else if (k == 'u' || k == 'U') v = QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded); else if (k == 'c') v = name; else if (k == 'k') v = entry; used |= QString("fFuU").contains(k); } if (!v.isEmpty()) { cur += v; any = true; } }
        else { cur += c; any = true; }
    }
    if (any) r << cur; if (!used) r << file; return r;
}
static bool allowDesktop(const QFileInfo &f, const QByteArray &data, const QString &name, const QStringList &args) {
    const QString mark = QCryptographicHash::hash(f.canonicalFilePath().toUtf8() + '\0' + data, QCryptographicHash::Sha256).toHex(); cfg().sync(); QStringList ok = cfg().value("explorer/allowed").toStringList(); if (ok.contains(mark)) return true;
    auto clean = [](QString s) { for (auto &c : s) if (c.category() == QChar::Other_Control || c.category() == QChar::Other_Format || c.category() == QChar::Separator_Line || c.category() == QChar::Separator_Paragraph) c = QChar(0xfffd); return s; };   // znaki sterujące mogłyby ukryć część polecenia
    QStringList shown; for (auto &a : args) shown << (a.isEmpty() || a.contains(QRegularExpression("[\\s\"'\\\\$`]")) ? "'" + QString(a).replace("'", "'\\''") + "'" : a);
    QDialog d(QApplication::activeWindow()); d.setWindowTitle(TR("Uruchamianie nieznanego skrótu")); d.setWindowIcon(icon("shell3")); auto g = new QGridLayout(&d); g->setColumnStretch(1, 1);
    auto ic = new QLabel; ic->setPixmap(QApplication::style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(32, 32)); g->addWidget(ic, 0, 0, Qt::AlignTop);
    auto t = new QLabel(QString(TR("Plik „%1” to skrót, który uruchamia polecenie na Twoim koncie. Nie należy do żadnego zainstalowanego programu.\n\nNazwa podana w pliku: %2\nPolecenie:")).arg(clean(f.fileName()), clean(name.left(120)))); t->setTextFormat(Qt::PlainText); t->setWordWrap(true); t->setMinimumWidth(400); g->addWidget(t, 0, 1);
    auto e = new QPlainTextEdit(clean(shown.join(' '))); e->setReadOnly(true); e->setWordWrapMode(QTextOption::WrapAnywhere); e->setFixedHeight(84); e->setTabChangesFocus(true); g->addWidget(e, 1, 1);
    auto w = new QLabel(TR("Uruchom go tylko wtedy, gdy wiesz, skąd pochodzi.")); w->setWordWrap(true); g->addWidget(w, 2, 1);
    auto c = new QCheckBox(TR("&Nie pytaj więcej o ten plik, dopóki się nie zmieni")); g->addWidget(c, 3, 1);
    auto b = new QDialogButtonBox; auto run = b->addButton(TR("&Uruchom"), QDialogButtonBox::AcceptRole), no = b->addButton(TR("Anuluj"), QDialogButtonBox::RejectRole); run->setAutoDefault(false); no->setDefault(true); no->setFocus(); g->addWidget(b, 4, 0, 1, 2);
    QObject::connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return false;
    if (c->isChecked()) { ok << mark; while (ok.size() > 100) ok.removeFirst(); cfg().setValue("explorer/allowed", ok); cfg().sync(); }
    return true;
}
static void openDesktop(const QFileInfo &fi) {
    QFile f(fi.filePath()); if (!fi.isFile() || fi.size() > 1 << 20 || !f.open(QIODevice::ReadOnly)) return; const QByteArray data = f.read(1 << 20);   // pytamy o to samo, co potem uruchamiamy
    QHash<QString, QString> k; bool in = false; for (QString s : QString::fromUtf8(data).split('\n')) { if (s.startsWith('[')) { in = s.startsWith("[Desktop Entry]"); continue; } int e = s.indexOf('='); if (in && e > 0) k[s.left(e).trimmed()] = s.mid(e + 1).trimmed(); }
    if (k["Type"] == "Link") { const QUrl u(k["URL"], QUrl::StrictMode); if (u.isValid() && (u.scheme() == "https" || u.scheme() == "http")) { QProcess::startDetached("xdg-open", {u.toString(QUrl::FullyEncoded)}); return; } }
    QStringList a = execArgs(k["Exec"]); if (k["Type"] != "Application" || a.isEmpty()) { QProcess::startDetached("notepad", {fi.absoluteFilePath()}); return; }
    if (k["Terminal"] == "true") a.prepend(newTerminal() ? "cmd" : "foot");
    if (!installedEntry(fi) && !allowDesktop(fi, data, k["Name"], a)) return;
    const QString prog = a.takeFirst(); if (QStandardPaths::findExecutable(prog).isEmpty() || !QProcess::startDetached(prog, a, QDir::homePath())) QMessageBox::warning(QApplication::activeWindow(), fi.fileName(), str("shell32", "IDS_INVALID_PROGRAM"));
}
// Nazwy plików, tytuły okien i stron, sieci Wi-Fi czy powiadomienia to cudze teksty. Etykiety, dymki i komunikaty Qt same uznają je
// za HTML, gdy na niego wyglądają, i wczytują wskazane obrazki, więc domyślnie każda etykieta pokazuje zwykły tekst.
void plainLabels() {
    struct F : QObject { using QObject::QObject; bool eventFilter(QObject *o, QEvent *e) override { if (e->type() == QEvent::Polish) if (auto l = qobject_cast<QLabel *>(o); l && l->textFormat() == Qt::AutoText) l->setTextFormat(Qt::PlainText); return false; } };
    qApp->installEventFilter(new F(qApp));
}
void openPath(const QString &path) {
    QFileInfo fi(path);
    if (path.contains("://")) { QProcess::startDetached("xdg-open", {path}); return; }
    if (fi.isDir()) { QProcess::startDetached("explorer", {fi.absoluteFilePath()}); return; }
    QString mime = QMimeDatabase().mimeTypeForFile(fi).name();
    if (fi.suffix().compare("desktop", Qt::CaseInsensitive) == 0 || mime == "application/x-desktop") { openDesktop(fi); return; }
    if (fi.isExecutable() && (mime.contains("executable") || mime.contains("sharedlib") || mime.contains("shellscript"))) {
        QProcess::startDetached(path, {}, fi.absolutePath()); return;
    }
    if (fi.isFile()) openFile(fi.absoluteFilePath()); else QProcess::startDetached("xdg-open", {path});
}
void playSound(const QString &f) { QProcess::startDetached("pw-play", {dataDir() + "/sounds/" + f}); }
QString humanSize(qint64 b) { return QLocale().formattedDataSize(b, 2, QLocale::DataSizeTraditionalFormat); }

// ------------------------------------------------------------ okna .rc
static int X(double v) { return qRound(v * 1.5); }        // jednostki okien Windows -> piksele
static int Y(double v) { return qRound(v * 13 / 8.0); }
static QJsonObject dlg(const char *m, const QString &id) { return mod(m)["dialogs"][id].toObject(); }
QSize dialogSize(const char *m, const QString &id) { auto s = dlg(m, id)["size"].toArray(); return {X(s[0].toDouble()), Y(s[1].toDouble())}; }

// Wymiary okien są policzone pod Tahomę 8: szersza czcionka motywu jest zmniejszana tam, gdzie tekst by się nie zmieścił
static void fitText(QWidget *host) {
    for (auto w : host->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
        auto l = qobject_cast<QLabel *>(w); auto b = qobject_cast<QAbstractButton *>(w); if ((!l && !b) || (l && (l->text().isEmpty() || l->textFormat() == Qt::RichText))) continue;
        auto fits = [&] {
            if (l) return l->wordWrap() ? l->heightForWidth(l->width()) <= l->height() + 2 : l->sizeHint().width() <= l->width() + 1;
            return QFontMetrics(b->font()).size(Qt::TextShowMnemonic, b->text()).width() + (qobject_cast<QPushButton *>(b) ? 8 : 22) <= b->width();
        };
        QFont f = w->font(); while (!fits() && f.pointSizeF() > 7.5) { f.setPointSizeF(f.pointSizeF() - 0.5); w->setFont(f); }
    }
}
void fill(QWidget *host, const char *module, const QString &id) {
    QLabel *pending = nullptr;
    QFont f("Tahoma"); f.setPointSize(8); if (Theme::get().flat()) f = Theme::get().font("sysmetrics", "msgboxfont"); host->setFont(f);
    QWidget *first = nullptr;
    for (const auto &v : dlg(module, id)["ctl"].toArray()) {
        QJsonObject c = v.toObject();
        QString cls = c["cls"].toString(), text = c["text"].toString(), cid = c["id"].toString();
        QJsonArray ra = c["rect"].toArray();
        QRect r(X(ra[0].toDouble()), Y(ra[1].toDouble()), X(ra[2].toDouble()), Y(ra[3].toDouble()));
        QWidget *w = nullptr; bool focusable = true;
        if (cls == "button") {
            auto b = new QPushButton(text, host); b->setAutoDefault(false);
            if (c["def"].toBool()) b->setDefault(true);
            w = b;
        } else if (cls == "check") w = new QCheckBox(text, host);
        else if (cls == "radio") w = new QRadioButton(text, host);
        else if (cls == "group") { w = new QGroupBox(text, host); w->lower(); focusable = false; }
        else if (cls == "edit") { if (c["multi"].toBool()) w = new QPlainTextEdit(host); else w = new QLineEdit(host); r.setHeight(qMax(r.height(), 16)); }
        else if (cls == "combo") { auto b = new QComboBox(host); b->setEditable(!c["fixed"].toBool()); r.setHeight(21); w = b; }
        else if (cls == "list" || cls == "listview") { auto t = new QTreeWidget(host); t->setRootIsDecorated(false); w = t; }
        else if (cls == "tree") { auto t = new QTreeWidget(host); t->setHeaderHidden(true); w = t; }
        else if (cls == "slider") w = new QSlider(r.width() > r.height() ? Qt::Horizontal : Qt::Vertical, host);
        else if (cls == "progress") w = new QProgressBar(host);
        else if (cls == "tab") w = new QTabWidget(host);
        else if (cls == "line") { auto l = new QFrame(host); l->setFrameStyle(QFrame::HLine | QFrame::Sunken); r.setHeight(2); w = l; focusable = false; }
        else if (cls == "icon") {
            auto l = new QLabel(host); l->setPixmap(icon("shell" + text).pixmap(32)); r.setSize({32, 32}); w = l; focusable = false;
        } else if (cls == "static") {
            auto l = new QLabel(text, host); l->setWordWrap(r.height() > 20); focusable = false;
            QString al = c["align"].toString();
            l->setAlignment((al == "r" ? Qt::AlignRight : al == "c" ? Qt::AlignHCenter : Qt::AlignLeft) | (c["sunken"].toBool() ? Qt::AlignVCenter : Qt::AlignTop));
            if (c["sunken"].toBool()) l->setFrameStyle(QFrame::StyledPanel | QFrame::Sunken);
            if (!l->wordWrap()) r.setHeight(qMax(r.height(), 15));
            if (pending) pending->setText(strip(pending->text()));
            pending = text.contains('&') ? l : nullptr;
            w = l;
        } else { w = new QFrame(host); focusable = false; }
        w->setObjectName(cid); w->setGeometry(r);
        if (focusable && pending) { pending->setBuddy(w); pending = nullptr; }
        if (focusable && !first) first = w;
        w->setEnabled(!c["disabled"].toBool());
        if (c["hidden"].toBool()) w->hide();
    }
    if (pending) pending->setText(strip(pending->text()));
    if (first) first->setFocus();
    if (Theme::get().flat()) QTimer::singleShot(0, host, [host] { fitText(host); });   // po uzupełnieniu tekstów przez program
}
Dialog::Dialog(const char *module, const QString &id, QWidget *parent) : QDialog(parent) {
    fill(this, module, id);
    setWindowTitle(dlg(module, id)["caption"].toString());
    setFixedSize(dialogSize(module, id));   // w ReactOS żadne z tych okien nie ma WS_THICKFRAME
    for (auto n : {"IDOK", "1"}) if (auto b = get<QPushButton>(n)) connect(b, &QPushButton::clicked, this, &QDialog::accept);
    for (auto n : {"IDCANCEL", "2"}) if (auto b = get<QPushButton>(n)) connect(b, &QPushButton::clicked, this, &QDialog::reject);
}
void Dialog::press(const QString &id, std::function<void()> f) {
    if (auto b = get<QAbstractButton>(id)) { b->disconnect(); connect(b, &QAbstractButton::clicked, this, [f] { f(); }); }
}

// ------------------------------------------------------------ menu .rc
static QKeySequence keys(QString k) {
    k.replace("Shft", "Shift").replace("Ctrl-", "Ctrl+").replace(" Arrow", "").replace("Strzałka w lewo", "Left").replace("Strzałka w prawo", "Right");
    return QKeySequence(k);
}
void Menus::add(QMenu *menu, const QJsonArray &items) {
    for (const auto &v : items) {
        QJsonObject o = v.toObject();
        if (o["sep"].toBool()) { menu->addSeparator(); continue; }
        QStringList t = o["text"].toString().split('\t');
        QString id = o["id"].toString();
        if (t[0].isEmpty() && !o.contains("items")) continue;
        if (o.contains("items")) { QMenu *s = menu->addMenu(t[0]); m[id] = s; add(s, o["items"].toArray()); continue; }
        QAction *x = menu->addAction(t[0]);
        if (t.size() > 1) x->setShortcut(keys(t[1]));
        x->setEnabled(false); a[id] = x;
    }
}
void Menus::build(QMenuBar *bar, const char *module, const QString &id) {
    int n = 0;
    for (const auto &v : mod(module)["menus"][id].toArray()) {
        QJsonObject o = v.toObject();
        QMenu *s = bar->addMenu(o["text"].toString());
        m[QString::number(n++)] = s; m[o["id"].toString()] = s; add(s, o["items"].toArray());
    }
}
void Menus::build(QMenu *menu, const char *module, const QString &id, bool unwrap) {
    QJsonArray i = mod(module)["menus"][id].toArray();
    if (unwrap && i.size() == 1) i = i[0].toObject()["items"].toArray();
    add(menu, i);
}
QAction *Menus::on(const QString &id, std::function<void()> f) {
    QAction *x = a.value(id);
    if (!x) { qWarning() << "brak pozycji menu" << id; return new QAction(qApp); }
    x->setEnabled(true);
    QObject::connect(x, &QAction::triggered, x, [f] { f(); });
    return x;
}
QAction *Menus::toggle(const QString &id, bool init, std::function<void(bool)> f) {
    QAction *x = a.value(id);
    if (!x) return new QAction(qApp);
    x->setEnabled(true); x->setCheckable(true); x->setChecked(init);
    QObject::connect(x, &QAction::toggled, x, [f](bool b) { f(b); });
    return x;
}

void about(QWidget *parent, const QString &app, const QIcon &ic, const QString &other) {
    Dialog d("shell32", "IDD_ABOUT", parent);
    d.setWindowTitle(d.windowTitle().replace("%s", app));
    auto set = [&](const char *id, const QString &s) { if (auto l = d.get<QLabel>(id)) l->setText(s); };
    auto banner = new QLabel(&d); banner->setPixmap(bmp("shellreactos").scaledToWidth(d.width(), Qt::SmoothTransformation)); banner->move(0, 0); banner->adjustSize(); banner->lower();
    d.get<QLabel>("IDC_ABOUT_ICON")->setPixmap(ic.pixmap(32));
    set("IDC_ABOUT_APPNAME", app);
    QString pretty = "Debian"; QFile f("/etc/os-release");
    if (f.open(QIODevice::ReadOnly)) for (auto &l : QString(f.readAll()).split('\n')) if (l.startsWith("PRETTY_NAME=")) pretty = l.mid(12).remove('"');
    set("IDC_ABOUT_VERSION", QString("AtomDE " ROSWAY_VERSION ", %1, Linux %2").arg(pretty.remove(" GNU/Linux"), QSysInfo::kernelVersion().section('+', 0, 0)));
    set("IDC_ABOUT_OTHERSTUFF", other.isEmpty() ? TR("Interfejs na podstawie źródeł ReactOS 0.4.16 (GPL/LGPL).") : other);
    // nie jest to kopia ReactOS, więc podpis o rejestracji zastępujemy neutralnym
    set("IDC_ABOUT_REG_TO", TR("Użytkownik i komputer:"));
    set("IDC_ABOUT_REG_USERNAME", qEnvironmentVariable("USER")); set("IDC_ABOUT_REG_ORGNAME", QSysInfo::machineHostName());
    for (auto l : d.findChildren<QLabel *>()) if (l->text() == "COPYRIGHT_YEAR" || l->text().contains("ReactOS Team")) l->hide(); else if (l->text().startsWith("Copyright")) { l->setText("Copyright 1996-2025 ReactOS Team"); l->resize(d.width() - l->x() - 10, l->height()); }
    QFile mi("/proc/meminfo"); mi.open(QIODevice::ReadOnly);
    set("IDC_ABOUT_PHYSMEM", QLocale().toString(mi.readLine().simplified().split(' ').value(1).toLongLong()) + " KB");
    if (auto b = d.get<QPushButton>("IDC_ABOUT_AUTHORS")) {
        b->setText(TR("&Licencja"));
        d.press("IDC_ABOUT_AUTHORS", [] { launch("notepad " + dataDir() + "/licenses/COPYING"); });
    }
    d.exec();
}
}

using ros::g_en;
bool english() {   // nowa instalacja (puste ustawienia) jest po angielsku i z ikonami Papirus; kto używał pulpitu przed tą zmianą, zostaje przy polskim
    if (g_en < 0) { auto &c = ros::cfg(); if (!c.contains("ui/language")) { const bool fresh = c.allKeys().isEmpty(); c.setValue("ui/language", fresh ? "en" : "pl"); if (fresh) c.setValue("icons", "papirus"); c.sync(); } g_en = c.value("ui/language").toString() == "en"; }
    return g_en;
}
QString TR(const char *pl) {
    if (!english()) return QString::fromUtf8(pl);
    static const QJsonObject d = [] { QFile f(ros::dataDir() + "/lang/en.json"); if (!f.open(QIODevice::ReadOnly)) qWarning() << "brak tłumaczenia" << f.fileName(); return QJsonDocument::fromJson(f.readAll()).object(); }();
    QString k = QString::fromUtf8(pl); return d.value(k).toString(k);
}
void setLanguage(bool en) {   // daty, liczby i przyciski Qt idą za językiem okien
    static QTranslator *tr = nullptr; if (int(en) != g_en) ros::modCache().clear(); g_en = en;
    QLocale::setDefault(en ? QLocale(QLocale::English, QLocale::system().language() == QLocale::English ? QLocale::system().territory() : QLocale::UnitedKingdom) : QLocale(QLocale::Polish, QLocale::Poland));
    if (tr) { qApp->removeTranslator(tr); delete tr; tr = nullptr; }
    if (!en) { tr = new QTranslator(qApp); if (tr->load("qtbase_pl", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) qApp->installTranslator(tr); }
}
