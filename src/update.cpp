// Aktualizacje automatyczne: nowe wydania RosWay z GitHuba oraz nowe pakiety deb (apt), Snap i Flatpak.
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
struct Package { QString name, from, to; bool security = false; QString size, id; };
enum Source { Deb, Snap, Flatpak, Sources };
static bool has(int s) { static const bool h[]{hasApt(), !QStandardPaths::findExecutable("snap").isEmpty(), !QStandardPaths::findExecutable("flatpak").isEmpty()}; return h[s]; }
static bool hasAny() { return has(Deb) || has(Snap) || has(Flatpak); }
static QString sourceName(int s) { return s == Deb ? TR("Pakiety deb (apt)") : s == Snap ? "Snap" : "Flatpak"; }

class Updates : public QObject {
public:
    explicit Updates(QObject *p) : QObject(p) {}
    QNetworkAccessManager net;
    QNetworkRequest req(const QString &u) { QNetworkRequest r{QUrl(u)}; r.setHeader(QNetworkRequest::UserAgentHeader, "AtomDE/" ROSWAY_VERSION); r.setTransferTimeout(30000); r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy); return r; }
    void release(std::function<void(Release, QString)> done) {
        auto r = net.get(req(API)); connect(r, &QNetworkReply::finished, this, [r, done] {
            r->deleteLater(); if (r->error()) { done({}, TR("Nie udało się połączyć z GitHubem: ") + r->errorString()); return; }
            auto o = QJsonDocument::fromJson(r->readAll()).object(); Release x; x.version = o["tag_name"].toString(); if (x.version.startsWith('v')) x.version.remove(0, 1); x.notes = o["body"].toString();
            x.newer = QVersionNumber::compare(QVersionNumber::fromString(x.version), QVersionNumber::fromString(ROSWAY_VERSION)) > 0;
            // paczka .deb dla tego wydania systemu
            QSettings os("/etc/os-release", QSettings::IniFormat); QString deb = QString("_%1%2_%3.deb").arg(os.value("ID").toString(), os.value("VERSION_ID").toString(), hasApt() ? ::run("dpkg", {"--print-architecture"}) : "-");
            for (auto v : o["assets"].toArray()) if (auto a = v.toObject(); a["name"].toString().endsWith(deb)) { x.file = a["name"].toString(); x.url = a["browser_download_url"].toString(); x.size = a["size"].toInteger(); x.sha = a["digest"].toString(); break; }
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
    // Snap i Flatpak pytają swoje serwery bez uprawnień administratora
    void snaps(std::function<void(QList<Package>, QString)> done) {
        sh("echo '== list'; snap list; echo '== refresh'; timeout 90 snap refresh --list; echo \"kod=$?\"", [done](int, QString out) {
            QList<Package> l; QHash<QString, QString> have; const QString now = out.section("== refresh\n", 0, 0), later = out.section("== refresh\n", 1); static const QRegularExpression sp("\\s+");
            for (auto &x : now.split('\n')) if (auto c = x.split(sp, Qt::SkipEmptyParts); c.size() >= 3) have[c[0]] = c[1];
            bool in = false; for (auto &x : later.split('\n')) { auto c = x.split(sp, Qt::SkipEmptyParts); if (c.size() >= 4 && c[0] == "Name" && c[1] == "Version") { in = true; continue; } if (in && c.size() >= 5 && !x.startsWith("kod=")) l << Package{c[0], have.value(c[0]), c[1], false, c[3], c[0]}; }
            done(l, later.contains("kod=0") ? QString() : TR("Nie udało się sprawdzić pakietów Snap."));
        });
    }
    void flatpaks(std::function<void(QList<Package>, QString)> done) {   // osobno instalacja systemowa i użytkownika
        sh("flatpak list --columns=installation,ref,version; for s in system user; do echo \"== $s\"; timeout 90 flatpak remote-ls --updates --$s --columns=ref,name,version,branch,download-size; echo \"kod=$?\"; done", [done](int, QString out) {
            QList<Package> l; QHash<QString, QString> have; QString where; bool bad = false; for (auto &x : out.split('\n')) {
                if (x.startsWith("== ")) { where = x.mid(3); continue; } if (x.startsWith("kod=")) { bad |= x != "kod=0"; continue; } auto c = x.split('\t'); for (auto &y : c) y = y.simplified();
                if (where.isEmpty()) { if (c.size() >= 3) have[c[0] + " " + c[1]] = c[2]; continue; } if (c.size() < 5) continue; QString ref = c[0]; for (auto k : {"app/", "runtime/"}) if (ref.startsWith(k)) ref.remove(0, int(strlen(k)));
                const QString old = have.value(where + " " + ref); QString to = c[2].isEmpty() ? c[3] : c[2]; if (to == old || c[2].isEmpty()) to += TR(" (nowa kompilacja)"); l << Package{c[1].isEmpty() ? ref.section('/', 0, 0) : c[1], old.isEmpty() ? c[3] : old, to, false, c[4], ref + "=" + to};
            }
            std::stable_sort(l.begin(), l.end(), [](auto &a, auto &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; }); done(l, bad ? TR("Nie udało się sprawdzić programów Flatpak.") : QString());
        });
    }
    void source(int s, bool refresh, std::function<void(QList<Package>, QString)> done) { if (s == Deb) packages(refresh, done); else if (s == Snap) snaps(done); else flatpaks(done); }
};

static void terminal(QObject *ctx, const QString &script, const QString &arg, std::function<void()> done) {   // okno zostaje otwarte do naciśnięcia Enter
    auto p = new QProcess(ctx); QObject::connect(p, &QProcess::finished, ctx, [=] { p->deleteLater(); done(); }); QObject::connect(p, &QProcess::errorOccurred, ctx, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); done(); } });
    p->start("cmd", {"sh", "-c", script + TR("; printf '\\nNaciśnij Enter, aby zamknąć to okno. '; read -r x"), "sh", arg});
}
static const char *INSTALL_DEB = /*pl*/"echo 'Instalowanie aktualizacji AtomDE (potrzebne hasło administratora)'; sudo apt-get install -y \"$1\" && echo && echo 'AtomDE jest zaktualizowany.' && ok=1";
// wersja rozwojowa (serwer MCP) przesłaniałaby zaktualizowaną: odkładamy ją na bok; powłoka startuje wtedy z nowej wersji
static const char *AFTER = /*pl*/"; if [ -n \"$ok\" ]; then d=\"$HOME/.local/share/rosway/dev\"; [ ! -e \"$d\" ] || mv \"$d\" \"$d-$(date +%Y%m%d-%H%M%S)\"; pkill -u \"$(id -u)\" -f '^rosway shell$'; echo 'Wyloguj się i zaloguj ponownie, aby zaktualizować także menedżer okien.'; else echo; echo 'Aktualizacja się nie powiodła. Poprzednia wersja działa dalej.'; fi";

class UpdateWindow : public QDialog {
public:
    Updates u{this}; Release rel; QLabel *rs = new QLabel, *ps = new QLabel; QPushButton *ri = new QPushButton(TR("Zainstaluj &AtomDE…")), *pi = new QPushButton(TR("Zainstaluj &pakiety…")), *chk = new QPushButton(TR("&Sprawdź teraz")); QTextBrowser *notes = new QTextBrowser; QTreeWidget *tr = new QTreeWidget; int busy = 0; QTreeWidgetItem *top[Sources]{}; int waiting = 0, security = 0; QStringList errors;
    UpdateWindow() {
        setWindowTitle(TR("Aktualizacje automatyczne")); setWindowIcon(icon("shell47")); resize(620, 600); auto v = new QVBoxLayout(this);
        auto h = new QHBoxLayout; v->addLayout(h); auto ic = new QLabel; ic->setPixmap(icon("shell47").pixmap(32, 32)); h->addWidget(ic, 0, Qt::AlignTop); auto t = new QLabel(TR("AtomDE może sprawdzać, czy są nowe wersje pulpitu, pakietów deb oraz programów Snap i Flatpak. Przed instalacją zawsze pyta o zgodę i hasło administratora.")); t->setWordWrap(true); h->addWidget(t, 1);
        auto g = new QGroupBox("AtomDE"); v->addWidget(g); auto gl = new QGridLayout(g); rs->setWordWrap(true); gl->addWidget(rs, 0, 0); gl->addWidget(ri, 0, 1, Qt::AlignTop); gl->setColumnStretch(0, 1); notes->setMaximumHeight(110); notes->setOpenLinks(false); notes->hide(); gl->addWidget(notes, 1, 0, 1, 2);
        auto c1 = new QCheckBox(TR("Powiadamiaj o nowych &wersjach AtomDE")); gl->addWidget(c1, 2, 0, 1, 2);
        auto s = new QGroupBox(TR("Pakiety i programy")); v->addWidget(s, 1); auto sl = new QGridLayout(s); ps->setWordWrap(true); sl->addWidget(ps, 0, 0); sl->addWidget(pi, 0, 1, Qt::AlignTop); sl->setColumnStretch(0, 1); sl->addWidget(tr, 1, 0, 1, 2); tr->setHeaderLabels({TR("Pakiet"), TR("Zainstalowana"), TR("Nowa"), TR("Rodzaj lub rozmiar")}); tr->setColumnWidth(0, 210); tr->setColumnWidth(1, 120); tr->setColumnWidth(2, 120);
        auto c2 = new QCheckBox(TR("Powiadamiaj o nowych p&akietach")); sl->addWidget(c2, 2, 0, 1, 2); s->setVisible(hasAny()); connect(tr, &QTreeWidget::itemChanged, this, [this] { ready(); });
        for (int i = 0; i < Sources; i++) if (has(i)) { auto g = top[i] = new QTreeWidgetItem(tr); g->setFirstColumnSpanned(true); g->setFlags(g->flags() | Qt::ItemIsUserCheckable); g->setCheckState(0, Qt::Checked); QFont f = tr->font(); f.setBold(true); g->setFont(0, f); }
        for (auto [c, k] : {std::pair(c1, "update/rosway"), std::pair(c2, "update/apt")}) { c->setChecked(cfg().value(k, true).toBool()); connect(c, &QCheckBox::toggled, this, [k = QString(k)](bool b) { cfg().setValue(k, b); cfg().sync(); }); }
        auto b = new QHBoxLayout; v->addLayout(b); b->addWidget(chk); b->addStretch(); auto cl = new QPushButton(TR("Zamknij")); b->addWidget(cl); connect(cl, &QPushButton::clicked, this, &QDialog::accept); for (auto x : {ri, pi, chk}) x->setAutoDefault(false);
        connect(chk, &QPushButton::clicked, this, [this] { check(true); }); connect(ri, &QPushButton::clicked, this, [this] { installRosway(); });
        connect(pi, &QPushButton::clicked, this, [this] {
            QString s = "bad=; "; const char *run[]{"sudo apt-get update -q && sudo apt-get upgrade --with-new-pkgs -y", "sudo snap refresh", "sudo flatpak update --system -y && flatpak update --user -y"};
            for (int i = 0; i < Sources; i++) if (picked(i)) s += QString("printf '\\n== %1 ==\\n'; { %2; } || bad=1; ").arg(sourceName(i), run[i]);
            pi->setEnabled(false); chk->setEnabled(false); terminal(this, TR("echo 'Instalowanie aktualizacji (potrzebne hasło administratora)'; ") + s + TR("echo; if [ -z \"$bad\" ]; then echo 'Wszystko jest zaktualizowane.'; else echo 'Część aktualizacji się nie powiodła. Szczegóły są powyżej.'; fi"), {}, [this] { check(false); }); });
        ri->setEnabled(false); pi->setEnabled(false); check(Updates::aptChecked() < QDateTime::currentDateTime().addDays(-1));
    }
    bool picked(int i) const { return top[i] && top[i]->childCount() && top[i]->checkState(0) == Qt::Checked; }
    void ready() { pi->setEnabled(!waiting && (picked(Deb) || picked(Snap) || picked(Flatpak))); }
    void work(int d) { busy += d; chk->setEnabled(!busy); }
    void check(bool refresh) {
        work(1); rs->setText(TR("Sprawdzanie na GitHubie…")); ri->setEnabled(false);
        u.release([this](Release r, QString e) {
            work(-1); rel = r; QString have = TR("Zainstalowana wersja: ") + ROSWAY_VERSION ".\n"; notes->setVisible(r.newer);
            if (!e.isEmpty()) rs->setText(have + e); else if (!r.newer) rs->setText(have + TR("To jest najnowsza wersja.")); else if (r.file.isEmpty()) { rs->setText(have + QString(TR("Dostępna jest wersja %1, ale nie ma w niej paczki dla tego systemu.")).arg(r.version)); notes->setMarkdown(r.notes); } else { rs->setText(have + QString(TR("Dostępna jest wersja %1 (%2, %3).")).arg(r.version, r.file, humanSize(r.size))); notes->setMarkdown(r.notes); ri->setEnabled(true); }
        });
        if (!hasAny()) return; errors.clear(); security = 0; ps->setText(refresh ? TR("Pobieranie list pakietów…") : TR("Sprawdzanie pakietów…"));
        for (int n = 0; n < Sources; n++) {
            auto g = top[n]; if (!g) continue; work(1); waiting++; qDeleteAll(g->takeChildren()); g->setText(0, sourceName(n) + " – " + TR("sprawdzanie…"));
            u.source(n, refresh, [this, n, g](QList<Package> l, QString e) {
                work(-1); waiting--; for (auto &p : l) { security += p.security; auto i = new QTreeWidgetItem(g, {p.name, p.from.isEmpty() ? TR("(nowy)") : p.from, p.to, n != Deb ? p.size : p.security ? TR("Zabezpieczenia") : TR("Zwykła")}); i->setIcon(0, icon(p.security ? "msgina115" : "shell271")); i->setToolTip(0, p.id.section('=', 0, 0)); }
                if (!e.isEmpty()) errors << e; g->setText(0, sourceName(n) + " – " + (!l.isEmpty() ? TR("do zaktualizowania: %1").arg(l.size()) : e.isEmpty() ? TR("aktualne") : TR("nie sprawdzono"))); g->setExpanded(!l.isEmpty()); if (!waiting) sum(); ready();
            });
        }
        ready();
    }
    void sum() {
        int all = 0; for (auto g : top) if (g) all += g->childCount();
        QString s = all ? TR("Nowe pakiety: %1%2.").arg(all).arg(security ? TR(", w tym poprawki zabezpieczeń: %1").arg(security) : QString()) : errors.isEmpty() ? TR("Wszystkie pakiety są aktualne.") : TR("Nie znaleziono nowych pakietów."); if (auto c = Updates::aptChecked(); has(Deb) && c.isValid()) s += TR(" Listy deb z ") + QLocale().toString(c, "d MMMM, HH:mm") + ".";
        if (QFile::exists("/run/reboot-required")) s += TR("\nUruchom komputer ponownie, aby dokończyć poprzednią aktualizację."); if (!errors.isEmpty()) s += "\n" + errors.join('\n'); ps->setText(s);
    }
    void installRosway() {
        work(1); ri->setEnabled(false); QString base = rs->text();
        u.download(rel, [this](int p) { rs->setText(QString(TR("Pobieranie %1: %2%")).arg(rel.file).arg(p)); }, [=, this](QString f, QString e) {
            if (!e.isEmpty()) { work(-1); rs->setText(base); ri->setEnabled(true); QMessageBox::critical(this, TR("Aktualizacje automatyczne"), e); return; }
            rs->setText(TR("Instalowanie w wierszu poleceń…")); terminal(this, TR(INSTALL_DEB) + TR(AFTER), f, [this] { work(-1); rs->setText(TR("Okno pokazuje wersję sprzed instalacji. Otwórz je ponownie, aby sprawdzić wynik.")); });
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
        bool r = cfg().value("update/rosway", true).toBool(), a = hasAny() && cfg().value("update/apt", true).toBool(); QFileInfo s(stamp()); if ((!r && !a) || (s.exists() && s.lastModified().secsTo(QDateTime::currentDateTime()) < 23 * 3600)) return;
        text.clear(); sig.clear(); if (!r) { apt(a, false); return; }
        u.release([=, this](Release x, QString e) { if (x.newer) { text = "AtomDE " + x.version; sig = x.version + ";"; } apt(a, !e.isEmpty()); });
    }
    void apt(bool on, bool failed) {
        if (!on) { finish(failed); return; }
        struct Sum { int left = 0, count = 0, sec = 0; bool failed; QStringList n; }; auto m = std::make_shared<Sum>(); m->failed = failed; for (int s = 0; s < Sources; s++) m->left += has(s);
        for (int s = 0; s < Sources; s++) if (has(s)) u.source(s, Updates::aptChecked() < QDateTime::currentDateTime().addDays(-1), [this, m, s](QList<Package> l, QString e) {
            for (auto &p : l) { m->count++; m->sec += p.security; m->n << (s ? sourceName(s) + ":" + p.id + "=" : p.name + "=") + p.to; } m->failed |= !e.isEmpty(); if (--m->left) return;
            if (m->count) { m->n.sort(); if (!text.isEmpty()) text += "\n"; text += TR("Nowe pakiety: %1").arg(m->count); if (m->sec) text += TR(", w tym poprawki zabezpieczeń: %1").arg(m->sec); sig += QCryptographicHash::hash(m->n.join(' ').toUtf8(), QCryptographicHash::Sha256).toHex(); }
            finish(m->failed);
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
