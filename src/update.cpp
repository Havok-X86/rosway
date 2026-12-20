// Aktualizacje automatyczne: nowe wydania RosWay z GitHuba i nowe pakiety systemu z repozytoriów apt.
// Sprawdzanie działa bez uprawnień administratora; instalacja odbywa się w wierszu poleceń, gdzie sudo pyta o hasło.
#include "ros.h"
#include <QtDBus>
#include <QtNetwork>
#include <QVersionNumber>
using namespace ros;
static const char *API = "https://api.github.com/repos/Havok-X86/rosway/releases/latest";
static QString cacheDir() { QString d = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/rosway"; QDir().mkpath(d); return d; }
static bool hasApt() { static bool h = !QStandardPaths::findExecutable("apt-get").isEmpty(); return h; }
static QString run(const QString &p, const QStringList &a) { QProcess q; q.start(p, a); q.waitForFinished(5000); return QString::fromUtf8(q.readAllStandardOutput()).trimmed(); }

struct Release { QString version, notes, file, url, sha; qint64 size = 0; bool newer = false; };
struct Package { QString name, from, to; bool security = false; };

class Updates : public QObject {
public:
    explicit Updates(QObject *p) : QObject(p) {}
    QNetworkAccessManager net;
    QNetworkRequest req(const QString &u) { QNetworkRequest r{QUrl(u)}; r.setHeader(QNetworkRequest::UserAgentHeader, "FireDesktop/" ROSWAY_VERSION); r.setTransferTimeout(30000); r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy); return r; }
    void release(std::function<void(Release, QString)> done) {
        auto r = net.get(req(API)); connect(r, &QNetworkReply::finished, this, [r, done] {
            r->deleteLater(); if (r->error()) { done({}, TR("Nie udało się połączyć z GitHubem: ") + r->errorString()); return; }
            auto o = QJsonDocument::fromJson(r->readAll()).object(); Release x; x.version = o["tag_name"].toString(); if (x.version.startsWith('v')) x.version.remove(0, 1); x.notes = o["body"].toString();
            x.newer = QVersionNumber::compare(QVersionNumber::fromString(x.version), QVersionNumber::fromString(ROSWAY_VERSION)) > 0;
            // paczka dla tego wydania systemu, a gdy jej nie ma: zip ze źródłami i instalatorem
            QSettings os("/etc/os-release", QSettings::IniFormat); QString deb = QString("_%1%2_%3.deb").arg(os.value("ID").toString(), os.value("VERSION_ID").toString(), hasApt() ? ::run("dpkg", {"--print-architecture"}) : "-");
            for (QString want : {deb, QString("rosway-instalator.zip")}) { for (auto v : o["assets"].toArray()) { auto a = v.toObject(); if (a["name"].toString().endsWith(want)) { x.file = a["name"].toString(); x.url = a["browser_download_url"].toString(); x.size = a["size"].toInteger(); x.sha = a["digest"].toString(); break; } } if (!x.file.isEmpty()) break; }
            done(x, x.version.isEmpty() ? TR("GitHub nie podał żadnego wydania.") : QString());
        });
    }
    void download(const Release &x, std::function<void(int)> progress, std::function<void(QString path, QString err)> done) {
        static const QRegularExpression safe("^[A-Za-z0-9._-]+$"); if (!safe.match(x.file).hasMatch() || !x.url.startsWith("https://github.com/Havok-X86/rosway/") || !x.sha.startsWith("sha256:")) { done({}, TR("Wydanie nie ma pliku z sumą kontrolną dla tego systemu.")); return; }
        auto rq = req(x.url); rq.setTransferTimeout(60000); auto r = net.get(rq); connect(r, &QNetworkReply::downloadProgress, this, [=](qint64 a, qint64 b) { if (b > 0) progress(a * 100 / b); });
        connect(r, &QNetworkReply::finished, this, [=] {
            r->deleteLater(); if (r->error()) { done({}, r->errorString()); return; } QByteArray d = r->readAll();
            if ("sha256:" + QCryptographicHash::hash(d, QCryptographicHash::Sha256).toHex() != x.sha.toLatin1().toLower()) { done({}, TR("Suma kontrolna pobranego pliku się nie zgadza. Plik odrzucono.")); return; }
            QDir(cacheDir() + "/update").removeRecursively(); QDir().mkpath(cacheDir() + "/update"); QSaveFile f(cacheDir() + "/update/" + x.file); if (!f.open(QIODevice::WriteOnly) || f.write(d) != d.size() || !f.commit()) { done({}, f.errorString()); return; }
            done(f.fileName(), {});
        });
    }
    // własna kopia list pakietów w ~/.cache: można ją odświeżyć bez uprawnień administratora (jak checkupdates w Archu)
    static QString aptDir() { return cacheDir() + "/apt"; }
    static QDateTime sysStamp() { return qMax(QFileInfo("/var/lib/apt/lists").lastModified(), QFileInfo("/var/lib/apt/periodic/update-success-stamp").lastModified()); }
    static QDateTime ownStamp() { return QFileInfo(aptDir() + "/stamp").lastModified(); }
    static QDateTime aptChecked() { return qMax(sysStamp(), ownStamp()); }
    void sh(const QString &script, std::function<void(int, QString)> done) {
        auto p = new QProcess(this); auto e = QProcessEnvironment::systemEnvironment(); e.insert("LC_ALL", "C.UTF-8"); p->setProcessEnvironment(e); p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::finished, this, [p, done](int c) { p->deleteLater(); done(c, QString::fromUtf8(p->readAll())); }); p->start("sh", {"-c", script, "sh", aptDir()});
    }
    void packages(bool refresh, std::function<void(QList<Package>, QString)> done) {
        static const QString own = "-o Dir::State::Lists=\"$1/lists\" -o Dir::Cache=\"$1\" -o Dir::Cache::archives=\"$1/archives\" ";
        auto list = [=, this](QString warn) {
            bool o = ownStamp().isValid() && ownStamp() > sysStamp();
            sh("mkdir -p \"$1/archives/partial\"; apt-get -s " + (o ? own : QString("-o Dir::Cache=\"$1\" ")) + "upgrade --with-new-pkgs", [=](int c, QString out) {
                QList<Package> l; static const QRegularExpression re("^Inst (\\S+)(?: \\[([^\\]]*)\\])? \\((\\S+) ([^\\[)]*)", QRegularExpression::MultilineOption);
                for (auto i = re.globalMatch(out); i.hasNext();) { auto m = i.next(); l << Package{m.captured(1), m.captured(2), m.captured(3), m.captured(4).contains("security", Qt::CaseInsensitive)}; }
                std::stable_sort(l.begin(), l.end(), [](auto &a, auto &b) { return a.security > b.security; });
                done(l, c ? TR("Nie udało się odczytać listy pakietów:\n") + out.right(400).trimmed() : warn);
            });
        };
        if (!refresh) { list({}); return; }
        // listy systemu jako dowiązania: pobiera się tylko to, co się zmieniło
        sh("set -e; L=/var/lib/apt/lists; mkdir -p \"$1/lists/partial\" \"$1/archives/partial\"; if [ ! -e \"$1/stamp\" ] || [ $L -nt \"$1/stamp\" ]; then find \"$1/lists\" -maxdepth 1 ! -type d -delete; for f in $L/*; do [ -f \"$f\" ] && [ -r \"$f\" ] && [ \"${f##*/}\" != lock ] && ln -s \"$f\" \"$1/lists/\" || :; done; fi; "
           "r=0; apt-get " + own + "-o APT::Update::Error-Mode=any -o Acquire::Languages=none -q update 2>&1 || r=$?; printf 'kod=%s\\n' $r", [=](int, QString out) {
            bool bad = out.contains(QRegularExpression("^(Err:|E: Failed to fetch|W: Failed to fetch)", QRegularExpression::MultilineOption)) || !out.contains(QRegularExpression("^(Hit|Get|Ign):", QRegularExpression::MultilineOption));
            if (!bad) { QFile f(aptDir() + "/stamp"); if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(QDateTime::currentDateTime().toString(Qt::ISODate).toLatin1()); }
            list(bad ? TR("Nie udało się sprawdzić wszystkich repozytoriów. Sprawdź połączenie z internetem.") : QString());
        });
    }
};

static void terminal(QObject *ctx, const QString &script, const QString &arg, std::function<void()> done) {   // okno zostaje otwarte do naciśnięcia Enter
    auto p = new QProcess(ctx); QObject::connect(p, &QProcess::finished, ctx, [=] { p->deleteLater(); done(); }); QObject::connect(p, &QProcess::errorOccurred, ctx, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); done(); } });
    p->start("cmd", {"sh", "-c", script + TR("; printf '\\nNaciśnij Enter, aby zamknąć to okno. '; read -r x"), "sh", arg});
}
static const char *INSTALL_DEB = /*pl*/"echo 'Instalowanie aktualizacji FireDesktop (potrzebne hasło administratora)'; sudo apt-get install -y \"$1\" && echo && echo 'FireDesktop jest zaktualizowany.' && ok=1";
static const char *INSTALL_ZIP = "cd \"$(dirname \"$1\")\" && { unzip -q -o \"$1\" 2>/dev/null || python3 -m zipfile -e \"$1\" .; } && bash rosway-instalator/instaluj.sh --tak && ok=1";
// wersja rozwojowa (serwer MCP) przesłaniałaby zaktualizowaną: odkładamy ją na bok; powłoka startuje wtedy z nowej wersji
static const char *AFTER = /*pl*/"; if [ -n \"$ok\" ]; then d=\"$HOME/.local/share/rosway/dev\"; [ ! -e \"$d\" ] || mv \"$d\" \"$d-$(date +%Y%m%d-%H%M%S)\"; pkill -u \"$(id -u)\" -f '^rosway shell$'; echo 'Wyloguj się i zaloguj ponownie, aby zaktualizować także menedżer okien.'; else echo; echo 'Aktualizacja się nie powiodła. Poprzednia wersja działa dalej.'; fi";

class UpdateWindow : public QDialog {
public:
    Updates u{this}; Release rel; QLabel *rs = new QLabel, *ps = new QLabel; QPushButton *ri = new QPushButton(TR("Zainstaluj &FireDesktop…")), *pi = new QPushButton(TR("Zainstaluj &pakiety…")), *chk = new QPushButton(TR("&Sprawdź teraz")); QTextBrowser *notes = new QTextBrowser; QTreeWidget *tr = new QTreeWidget; int busy = 0;
    UpdateWindow() {
        setWindowTitle(TR("Aktualizacje automatyczne")); setWindowIcon(icon("shell47")); resize(560, 540); auto v = new QVBoxLayout(this);
        auto h = new QHBoxLayout; v->addLayout(h); auto ic = new QLabel; ic->setPixmap(icon("shell47").pixmap(32, 32)); h->addWidget(ic, 0, Qt::AlignTop); auto t = new QLabel(TR("FireDesktop może sprawdzać, czy są nowe wersje pulpitu i pakietów systemu. Przed instalacją zawsze pyta o zgodę i hasło administratora.")); t->setWordWrap(true); h->addWidget(t, 1);
        auto g = new QGroupBox("FireDesktop"); v->addWidget(g); auto gl = new QGridLayout(g); rs->setWordWrap(true); gl->addWidget(rs, 0, 0); gl->addWidget(ri, 0, 1, Qt::AlignTop); gl->setColumnStretch(0, 1); notes->setMaximumHeight(110); notes->setOpenLinks(false); notes->hide(); gl->addWidget(notes, 1, 0, 1, 2);
        auto c1 = new QCheckBox(TR("Powiadamiaj o nowych &wersjach FireDesktop")); gl->addWidget(c1, 2, 0, 1, 2);
        auto s = new QGroupBox(TR("Pakiety systemu (apt)")); v->addWidget(s, 1); auto sl = new QGridLayout(s); ps->setWordWrap(true); sl->addWidget(ps, 0, 0); sl->addWidget(pi, 0, 1, Qt::AlignTop); sl->setColumnStretch(0, 1); sl->addWidget(tr, 1, 0, 1, 2); tr->setHeaderLabels({TR("Pakiet"), TR("Zainstalowana"), TR("Nowa"), TR("Rodzaj")}); tr->setRootIsDecorated(false); tr->setColumnWidth(0, 170); tr->setColumnWidth(1, 120); tr->setColumnWidth(2, 120);
        auto c2 = new QCheckBox(TR("Powiadamiaj o nowych p&akietach")); sl->addWidget(c2, 2, 0, 1, 2); s->setVisible(hasApt());
        for (auto [c, k] : {std::pair(c1, "update/rosway"), std::pair(c2, "update/apt")}) { c->setChecked(cfg().value(k, true).toBool()); connect(c, &QCheckBox::toggled, this, [k = QString(k)](bool b) { cfg().setValue(k, b); cfg().sync(); }); }
        auto b = new QHBoxLayout; v->addLayout(b); b->addWidget(chk); b->addStretch(); auto cl = new QPushButton(TR("Zamknij")); b->addWidget(cl); connect(cl, &QPushButton::clicked, this, &QDialog::accept); for (auto x : {ri, pi, chk}) x->setAutoDefault(false);
        connect(chk, &QPushButton::clicked, this, [this] { check(true); }); connect(ri, &QPushButton::clicked, this, [this] { installRosway(); });
        connect(pi, &QPushButton::clicked, this, [this] { pi->setEnabled(false); chk->setEnabled(false); terminal(this, TR("echo 'Instalowanie aktualizacji systemu (potrzebne hasło administratora)'; sudo apt-get update -q && sudo apt-get upgrade --with-new-pkgs -y && { echo; echo 'System jest zaktualizowany.'; } || { echo; echo 'Aktualizacja się nie powiodła.'; }"), {}, [this] { check(false); }); });
        ri->setEnabled(false); pi->setEnabled(false); check(Updates::aptChecked() < QDateTime::currentDateTime().addDays(-1));
    }
    void work(int d) { busy += d; chk->setEnabled(!busy); }
    void check(bool refresh) {
        work(1); rs->setText(TR("Sprawdzanie na GitHubie…")); ri->setEnabled(false);
        u.release([this](Release r, QString e) {
            work(-1); rel = r; QString have = TR("Zainstalowana wersja: ") + ROSWAY_VERSION ".\n"; notes->setVisible(r.newer);
            if (!e.isEmpty()) rs->setText(have + e); else if (!r.newer) rs->setText(have + TR("To jest najnowsza wersja.")); else { rs->setText(have + QString(TR("Dostępna jest wersja %1 (%2, %3).")).arg(r.version, r.file, humanSize(r.size))); notes->setMarkdown(r.notes); ri->setEnabled(!r.file.isEmpty()); }
        });
        if (!hasApt()) return;
        work(1); ps->setText(refresh ? TR("Pobieranie list pakietów…") : TR("Sprawdzanie pakietów…")); pi->setEnabled(false);
        u.packages(refresh, [this](QList<Package> l, QString e) {
            work(-1); tr->clear(); int sec = 0; for (auto &p : l) { sec += p.security; auto i = new QTreeWidgetItem(tr, {p.name, p.from.isEmpty() ? TR("(nowy)") : p.from, p.to, p.security ? TR("Zabezpieczenia") : TR("Zwykła")}); i->setIcon(0, icon(p.security ? "msgina115" : "shell271")); }
            QString s = l.isEmpty() ? TR("Wszystkie pakiety są aktualne.") : QString(TR("Nowe pakiety: %1%2.")).arg(l.size()).arg(sec ? QString(TR(", w tym poprawki zabezpieczeń: %1")).arg(sec) : ""); auto c = Updates::aptChecked(); if (c.isValid()) s += TR(" Listy z ") + QLocale().toString(c, "d MMMM, HH:mm") + ".";
            if (QFile::exists("/run/reboot-required")) s += TR("\nUruchom komputer ponownie, aby dokończyć poprzednią aktualizację."); if (!e.isEmpty()) s += "\n" + e; ps->setText(s); pi->setEnabled(!l.isEmpty());
        });
    }
    void installRosway() {
        work(1); ri->setEnabled(false); QString base = rs->text();
        u.download(rel, [this](int p) { rs->setText(QString(TR("Pobieranie %1: %2%")).arg(rel.file).arg(p)); }, [=, this](QString f, QString e) {
            if (!e.isEmpty()) { work(-1); rs->setText(base); ri->setEnabled(true); QMessageBox::critical(this, TR("Aktualizacje automatyczne"), e); return; }
            rs->setText(TR("Instalowanie w wierszu poleceń…")); terminal(this, QString(f.endsWith(".deb") ? TR(INSTALL_DEB) : INSTALL_ZIP) + TR(AFTER), f, [this] { work(-1); rs->setText(TR("Okno pokazuje wersję sprzed instalacji. Otwórz je ponownie, aby sprawdzić wynik.")); });
        });
    }
};
int updateMain() { UpdateWindow w; w.show(); return qApp->exec(); }

// powłoka: dwie minuty po starcie i co 6 godzin zagląda, czy minęła doba od ostatniego sprawdzenia
class UpdateNotifier : public QObject {
    Q_OBJECT
public:
    Updates u{this}; QTimer t; uint id = 0; QString text, sig;
    UpdateNotifier() : QObject(qApp) {
        QDBusConnection::sessionBus().connect("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "ActionInvoked", this, SLOT(invoked(uint, QString)));
        connect(&t, &QTimer::timeout, this, [this] { tick(); }); t.start(6 * 3600 * 1000); QTimer::singleShot(120 * 1000, this, [this] { tick(); });
    }
    static QString stamp() { return cacheDir() + "/update-check"; }   // data sprawdzenia; w środku to, o czym już było powiadomienie
    void tick() {
        bool r = cfg().value("update/rosway", true).toBool(), a = hasApt() && cfg().value("update/apt", true).toBool(); QFileInfo s(stamp()); if ((!r && !a) || (s.exists() && s.lastModified().secsTo(QDateTime::currentDateTime()) < 23 * 3600)) return;
        text.clear(); sig.clear(); if (!r) { apt(a, false); return; }
        u.release([=, this](Release x, QString e) { if (x.newer) { text = "FireDesktop " + x.version; sig = x.version + ";"; } apt(a, !e.isEmpty()); });
    }
    void apt(bool on, bool failed) {
        if (!on) { finish(failed); return; }
        u.packages(Updates::aptChecked() < QDateTime::currentDateTime().addDays(-1), [=, this](QList<Package> l, QString e) {
            if (!l.isEmpty()) { int sec = 0; QStringList n; for (auto &p : l) { sec += p.security; n << p.name + "=" + p.to; } n.sort(); if (!text.isEmpty()) text += "\n"; text += QString(TR("Nowe pakiety systemu: %1")).arg(l.size()); if (sec) text += QString(TR(", w tym poprawki zabezpieczeń: %1")).arg(sec); sig += QCryptographicHash::hash(n.join(' ').toUtf8(), QCryptographicHash::Sha256).toHex(); }
            finish(failed || !e.isEmpty());
        });
    }
    void finish(bool failed) {
        QFile f(stamp()); QString old; if (f.open(QIODevice::ReadOnly)) { old = QString::fromUtf8(f.readAll()); f.close(); }
        if (!sig.isEmpty() && sig != old) {
            auto w = new QDBusPendingCallWatcher(QDBusInterface("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications").asyncCall("Notify", QString(TR("Aktualizacje")), 0u, dataDir() + "/icons/32/shell47.png", QString(TR("Dostępne są aktualizacje")), text + TR("\nKliknij, aby je zobaczyć."), QStringList{"default", TR("Pokaż")}, QVariantMap(), 20000), this);
            connect(w, &QDBusPendingCallWatcher::finished, this, [=, this] { w->deleteLater(); id = QDBusPendingReply<uint>(*w).value(); });
        }
        if (failed && sig.isEmpty()) return;   // brak sieci: następna próba przy kolejnym zegarze
        if (f.open(QIODevice::WriteOnly)) f.write(sig.toUtf8());
    }
public slots:
    void invoked(uint i, const QString &key) { if (id && i == id && key == "default") { id = 0; launch("wupdmgr"); } }
};
void startUpdates() { new UpdateNotifier; }
#include "update.moc"

// Papirus w RosWay obejmuje ikony systemowe; ikony pozostałych programów dostarcza pakiet dystrybucji
void offerPapirus(QWidget *p) {
    for (auto &d : QIcon::themeSearchPaths()) if (QDir(d + "/Papirus").exists()) return;
    if (QStandardPaths::findExecutable("apt-get").isEmpty() || QMessageBox::question(p, TR("Ikony Papirus"), TR("Ikony systemowe zmienią się od razu. Ikony pozostałych programów (np. Firefox, GIMP) są w pakiecie papirus-icon-theme.\n\nZainstalować go teraz?")) != QMessageBox::Yes) return;
    // niezależny proces: okno właściwości zaraz się zamknie
    QProcess::startDetached("cmd", {"sh", "-c", TR("echo 'Instalowanie ikon Papirus (potrzebne hasło administratora)'; sudo apt-get install -y papirus-icon-theme && pkill -u \"$(id -u)\" -f '^rosway shell$'") + TR("; printf '\\nNaciśnij Enter, aby zamknąć to okno. '; read -r x"), "sh"});
}
