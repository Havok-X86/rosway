// Opcje zasilania (układ z dll/cpl/powercfg) i ich wykonanie w sesji:
// swayidle wyłącza ekran (wlopm) i usypia komputer po czasie bezczynności, a przed uśpieniem uruchamia blokadę (rosway lock);
// pokrywę i przyciski zasilania/uśpienia przejmujemy od logind (systemd-inhibit) i obsługujemy według ustawień.
#include <csignal>
#include <sys/prctl.h>
#include "ros.h"
#include <unistd.h>
using namespace ros;

namespace {
const QList<int> kMinutes = {1, 2, 3, 5, 10, 15, 20, 25, 30, 45, 60, 120, 180, 240, 300, 0};   // IDS_TIMEOUT1..16 (0 = Nigdy)
struct Scheme { const char *name; int monAC, monDC, sbAC, sbDC; };
// domyślne schematy jak w ReactOS/Windows XP (minuty, 0 = nigdy)
const Scheme kSchemes[] = { {/*pl*/"Domowy/biurowy", 20, 5, 0, 20}, {/*pl*/"Przenośny/laptop", 15, 5, 20, 5}, {/*pl*/"Prezentacja", 0, 0, 0, 15},
                            {/*pl*/"Zawsze włączony", 20, 15, 0, 0}, {/*pl*/"Minimalne zarządzanie energią", 15, 5, 0, 15}, {/*pl*/"Maksymalna bateria", 15, 1, 20, 1} };
bool hasBattery() { return !QDir("/sys/class/power_supply").entryList({"BAT*"}).isEmpty(); }
bool onAC() {
    if (!hasBattery()) return true;
    for (auto &n : QDir("/sys/class/power_supply").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile t("/sys/class/power_supply/" + n + "/type"), o("/sys/class/power_supply/" + n + "/online");
        if (t.open(QIODevice::ReadOnly) && t.readAll().trimmed() == "Mains" && o.open(QIODevice::ReadOnly)) return o.readAll().trimmed() == "1";
    }
    return true;
}
QString lidFile() { auto l = QDir("/proc/acpi/button/lid").entryList(QDir::Dirs | QDir::NoDotAndDotDot); return l.isEmpty() ? QString() : "/proc/acpi/button/lid/" + l[0] + "/state"; }
bool lidClosed() { QFile f(lidFile()); return f.open(QIODevice::ReadOnly) && f.readAll().contains("closed"); }
bool canHibernate() {
    QProcess p; p.start("busctl", {"call", "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "CanHibernate"}); p.waitForFinished(2000);
    return p.readAllStandardOutput().contains("\"yes\"");
}
int scheme() { return qBound(0, cfg().value("power/scheme", hasBattery() ? 1 : 0).toInt(), int(std::size(kSchemes)) - 1); }
int value(const QString &k) {   // bieżący schemat z ewentualnymi zmianami użytkownika
    const Scheme &s = kSchemes[scheme()]; int def = k == "monAC" ? s.monAC : k == "monDC" ? s.monDC : k == "sbAC" ? s.sbAC : s.sbDC;
    return cfg().value(QString("power/%1/%2").arg(scheme()).arg(k), def).toInt();
}
QString action(const QString &k) { return cfg().value("power/" + k, k == "lid" ? "sleep" : k == "powerButton" ? "ask" : "sleep").toString(); }
void runAction(const QString &a) {
    if (a == "sleep") QProcess::startDetached("systemctl", {"suspend"});
    else if (a == "hibernate") QProcess::startDetached("systemctl", {"hibernate"});
    else if (a == "shutdown") QProcess::startDetached("systemctl", {"poweroff"});
    else if (a == "ask") QProcess::startDetached("rosway", {"shutdown"});
}
}

bool powerOnAC() { return onAC(); } int powerMinutes(const QString &k) { return value(k); }
void setPowerMinutes(const QString &k, int m) { cfg().setValue(QString("power/%1/%2").arg(scheme()).arg(k), m); cfg().sync(); applyPower(); }

// ------------------------------------------------------------------ w powłoce: wołane przy starcie, zmianie ustawień i co 10 s (zasilacz/bateria)
bool keepAwake(int set) { static bool on = false; if (set >= 0 && on != bool(set)) { on = set; applyPower(); } return on; }   // „Nie usypiaj” w panelu bocznym, do wylogowania
void applyPower() {
    static QProcess *idle = nullptr, *inhibit = nullptr; static QStringList lastArgs, lastWhat; static QTimer *poll = nullptr; static bool wasClosed = false;
    bool ac = onAC(); int mon = value(ac ? "monAC" : "monDC"), sb = value(ac ? "sbAC" : "sbDC"); if (keepAwake()) mon = sb = 0;
    QStringList a{"-w"};
    if (mon > 0) a << "timeout" << QString::number(mon * 60) << "wlopm --off '*'" << "resume" << "wlopm --on '*'";
    if (sb > 0) a << "timeout" << QString::number(sb * 60) << "systemctl suspend";
    if (cfg().value("power/password", true).toBool()) a << "before-sleep" << "rosway lock -f";
    a << "lock" << "rosway lock -f" << "unlock" << "pkill -USR1 -f '^rosway lock'" << "after-resume" << "wlopm --on '*'";
    if (a != lastArgs || !idle || idle->state() == QProcess::NotRunning) {
        if (idle) { idle->disconnect(); idle->kill(); idle->waitForFinished(1000); idle->deleteLater(); }
        idle = new QProcess; idle->setProcessChannelMode(QProcess::ForwardedChannels); idle->setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });   // kończy się razem z powłoką, inaczej po jej restarcie działałyby dwa
        idle->start("swayidle", a); lastArgs = a;
    }
    // przyciski i pokrywa: logind ich nie obsługuje, dopóki trzymamy blokadę; proces kończy się razem z powłoką
    QStringList what{"handle-power-key", "handle-suspend-key"}; bool lid = !lidFile().isEmpty() && action("lid") != "sleep"; if (lid) what << "handle-lid-switch";
    if (what != lastWhat || !inhibit || inhibit->state() == QProcess::NotRunning) {
        if (inhibit) { inhibit->disconnect(); inhibit->kill(); inhibit->waitForFinished(1000); inhibit->deleteLater(); }
        inhibit = new QProcess; inhibit->start("systemd-inhibit", {"--what=" + what.join(':'), "--who=FireDesktop", "--why=Opcje zasilania", "--mode=block",
                                                                  "sh", "-c", "while kill -0 $1 2>/dev/null; do sleep 2; done", "sh", QString::number(getpid())});
        lastWhat = what;
    }
    if (!poll) {
        poll = new QTimer; QObject::connect(poll, &QTimer::timeout, [] {
            static int n = 0; if (++n % 10 == 0) applyPower();
            if (lidFile().isEmpty() || action("lid") == "sleep") return;
            bool c = lidClosed(); if (c && !wasClosed) runAction(action("lid")); wasClosed = c;
        });
        poll->start(1000); wasClosed = lidClosed();
    }
}

// rosway powerbutton power|sleep (skróty XF86PowerOff / XF86Sleep w labwc)
int powerButtonMain(const QStringList &a) {
    QString k = a.value(0) == "sleep" ? "sleepButton" : "powerButton", act = action(k);
    if (act == "ask") { shutdownDialog(); return 0; }
    runAction(act); return 0;
}

// ------------------------------------------------------------------ okno „Właściwości: Opcje zasilania”
void powerOptions() {
    QDialog d; d.setWindowTitle(TR("Właściwości: ") + str("powercfg", "IDS_CPLNAME")); d.setWindowIcon(icon("powercfg_acdc"));
    auto v = new QVBoxLayout(&d); v->setContentsMargins(7, 7, 7, 7); auto tabs = new QTabWidget; v->addWidget(tabs);
    bool bat = hasBattery(); QString sid = bat ? "IDD_POWERSCHEMESPAGE_ACDC" : "IDD_POWERSCHEMESPAGE_AC";
    auto page = [&](const QString &id) { auto w = new QWidget; fill(w, "powercfg", id); w->setFixedSize(dialogSize("powercfg", id)); return w; };
    auto s = page(sid), adv = page("IDD_PROPPAGEADVANCED"); tabs->addTab(s, TR("Schematy zasilania")); tabs->addTab(adv, TR("Zaawansowane"));
    for (auto w : {s, adv}) for (auto l : w->findChildren<QLabel *>()) {
        if (l->objectName() == "IDI_ACDC" || l->text() == "IDI_ACDC") { l->setPixmap(icon("powercfg_acdc").pixmap(32)); l->setFixedSize(32, 32); }
        if (l->objectName() == "IDC_IAC") { l->setPixmap(icon("powercfg_ac").pixmap(32)); l->setFixedSize(32, 32); }
        if (l->objectName() == "IDC_IDC") { l->setPixmap(icon("powercfg_dc").pixmap(32)); l->setFixedSize(32, 32); }
    }
    // --- schematy
    auto list = s->findChild<QComboBox *>("IDC_ENERGYLIST"); list->setEditable(false); for (auto &x : kSchemes) list->addItem(TR(x.name));
    for (auto n : {"IDC_SAVEAS_BTN", "IDC_DELETE_BTN"}) if (auto b = s->findChild<QWidget *>(n)) b->setEnabled(false);
    QStringList times; for (int i = 1; i <= 16; i++) times << str("powercfg", QString("IDS_TIMEOUT%1").arg(i));
    struct Row { const char *id; QString key; }; QList<Row> rows{{"IDC_MONITORACLIST", "monAC"}, {"IDC_STANDBYACLIST", "sbAC"}};
    if (bat) rows << Row{"IDC_MONITORDCLIST", "monDC"} << Row{"IDC_STANDBYDCLIST", "sbDC"};
    for (auto n : {"IDC_DISKACLIST", "IDC_DISKDCLIST", "IDC_HIBERNATEACLIST", "IDC_HIBERNATEDCLIST"}) if (auto c = s->findChild<QComboBox *>(n)) { c->setEditable(false); c->addItem(times.last()); c->setEnabled(false); }
    for (auto n : {"IDC_DISK", "IDC_HIBERNATE"}) if (auto l = s->findChild<QWidget *>(n)) l->setEnabled(false);
    auto vals = std::make_shared<QHash<QString, int>>(); auto sch = std::make_shared<int>(scheme()); auto edited = std::make_shared<QHash<int, QHash<QString, int>>>();
    auto grp = s->findChild<QGroupBox *>("IDC_GRPDETAIL");
    auto load = [=] {
        const Scheme &x = kSchemes[*sch];
        for (auto &r : rows) {
            int def = r.key == "monAC" ? x.monAC : r.key == "monDC" ? x.monDC : r.key == "sbAC" ? x.sbAC : x.sbDC;
            int m = (*edited)[*sch].value(r.key, cfg().value(QString("power/%1/%2").arg(*sch).arg(r.key), def).toInt()); (*vals)[r.key] = m;
            auto c = s->findChild<QComboBox *>(r.id); QSignalBlocker b(c); c->setCurrentIndex(qMax(0, int(kMinutes.indexOf(m))));
        }
        if (grp) grp->setTitle(str("powercfg", "IDS_CONFIG1").replace("%s", TR(x.name)));
    };
    for (auto &r : rows) { auto c = s->findChild<QComboBox *>(r.id); c->setEditable(false); c->addItems(times);
        QObject::connect(c, &QComboBox::currentIndexChanged, &d, [=, k = r.key](int i) { (*edited)[*sch][k] = kMinutes.value(i); }); }
    list->setCurrentIndex(*sch); load(); QObject::connect(list, &QComboBox::currentIndexChanged, &d, [=](int i) { *sch = i; load(); });
    // --- zaawansowane
    auto chk = [&](const char *n) { return adv->findChild<QCheckBox *>(n); };
    if (auto c = chk("IDC_SYSTRAYBATTERYMETER")) { c->setChecked(bat); c->setEnabled(false); }
    if (auto c = chk("IDC_VIDEODIMDISPLAY")) c->setEnabled(false);
    auto pwd = chk("IDC_PASSWORDLOGON"); pwd->setChecked(cfg().value("power/password", true).toBool());
    bool hib = canHibernate();
    auto acts = [&](const char *id, const QString &key, QStringList keys) {
        auto c = adv->findChild<QComboBox *>(id); c->setEditable(false);
        if (!hib) keys.removeAll("hibernate");
        QHash<QString, QString> names{{"none", str("powercfg", "IDS_PowerActionNone2")}, {"ask", str("powercfg", "IDS_PowerActionWarmEject")}, {"sleep", str("powercfg", "IDS_PowerActionSleep")},
                                      {"hibernate", str("powercfg", "IDS_PowerActionHibernate")}, {"shutdown", str("powercfg", "IDS_PowerActionShutdownOff")}};
        for (auto &k : keys) c->addItem(names[k], k); c->setCurrentIndex(qMax(0, c->findData(action(key)))); return c;
    };
    auto lid = acts("IDC_LIDCLOSE", "lid", {"none", "sleep", "hibernate"});
    if (lidFile().isEmpty()) { lid->setEnabled(false); if (auto l = adv->findChild<QWidget *>("IDC_SLIDCLOSE")) l->setEnabled(false); }
    auto pb = acts("IDC_POWERBUTTON", "powerButton", {"none", "ask", "sleep", "hibernate", "shutdown"}), sbt = acts("IDC_SLEEPBUTTON", "sleepButton", {"none", "sleep", "hibernate"});

    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); v->addWidget(bb);
    auto save = [&] {
        cfg().setValue("power/scheme", *sch);
        for (auto it = edited->begin(); it != edited->end(); ++it) for (auto k = it->begin(); k != it->end(); ++k) cfg().setValue(QString("power/%1/%2").arg(it.key()).arg(k.key()), k.value());
        edited->clear();
        cfg().setValue("power/password", pwd->isChecked()); cfg().setValue("power/lid", lid->currentData()); cfg().setValue("power/powerButton", pb->currentData()); cfg().setValue("power/sleepButton", sbt->currentData());
        cfg().sync();   // powłoka obserwuje plik ustawień i sama uruchomi swayidle na nowo
    };
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] { save(); d.accept(); }); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, &d, save);
    v->setSizeConstraint(QLayout::SetFixedSize); d.exec();
}
