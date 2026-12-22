// Panel sterowania oraz Właściwości ekranu (układ z dll/cpl/desk).
#include "ros.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QMouseEvent>
#include <memory>
using namespace ros;
void applyLabwcTheme(const QString &t) { // ta sama nazwa motywu w dekoracjach okien
    QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return; QString s = f.readAll(); f.close(); s.replace(QRegularExpression("<cornerRadius>\\d+</cornerRadius>"), QString("<cornerRadius>%1</cornerRadius>").arg(t.startsWith(Theme::materiaName()) ? 4 : t.startsWith(Theme::liberName()) ? 12 : 0));
    s.remove(QRegularExpression("<icon>Papirus[\\w-]*</icon>")); if (papirus()) s.replace("<theme>", QString("<theme><icon>Papirus%1</icon>").arg(t == "Materia-1" || t == "Earzu-1" ? "-Dark" : ""));   // ikony na belkach okien
    s.replace(QRegularExpression("<name>ReactOS-[\\w-]+</name>"), "<name>ReactOS-" + t + "</name>"); bool cl = t.startsWith(Theme::classicName()); s.replace(QRegularExpression("(<font place=\"\\w+\">)<name>[^<]*</name><size>\\d+</size>(<weight>\\w+</weight>)?"), cl ? "\\1<name>Tahoma</name><size>8</size><weight>bold</weight>" : "\\1<name>Source Sans Pro</name><size>10</size>"); QSaveFile o(f.fileName()); if (o.open(QIODevice::WriteOnly)) { o.write(s.toUtf8()); if (o.commit()) QProcess::startDetached("labwc", {"--reconfigure"}); }
}
// Dwuklik ikony na belce zamyka okno. labwc z łatką RosWay robi to sam (pojedyncze kliknięcie otwiera menu okna); zwykły labwc po pierwszym kliknięciu
// otwierałby menu, które połyka drugie, więc tam lewy przycisk dostaje tylko dwuklik, a menu zostaje pod prawym. Własne ustawienia myszy zostają nietknięte.
void applyIconClicks() {
    const QString plain = "<mouse><default/></mouse>", own = "<mouse><default/><context name=\"Icon\"><mousebind button=\"Left\" action=\"Click\"><action name=\"None\"/></mousebind><mousebind button=\"Left\" action=\"DoubleClick\"><action name=\"Close\"/></mousebind></context></mouse>";
    QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return; QString s = f.readAll(); f.close();
    const bool patched = flip3dSupported(); const QString &from = patched ? own : plain; if (!s.contains(from)) return; s.replace(from, patched ? plain : own);
    QSaveFile o(f.fileName()); if (o.open(QIODevice::WriteOnly)) { o.write(s.toUtf8()); if (o.commit()) QProcess::startDetached("labwc", {"--reconfigure"}); }
}
// Odwrócone przewijanie: <libinput> w rc.xml, wspólne dla myszy i touchpada; działa od razu i we wszystkich programach.
static const QRegularExpression &libinputTag() { static const QRegularExpression r("<libinput>.*?</libinput>", QRegularExpression::DotMatchesEverythingOption); return r; }
bool naturalScroll() {
    QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return false;
    static const QRegularExpression on("<naturalScroll>\\s*(yes|true|on)\\s*</naturalScroll>", QRegularExpression::CaseInsensitiveOption); return libinputTag().match(QString::fromUtf8(f.readAll())).captured().contains(on);
}
void setNaturalScroll(bool on) {
    QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return; QString s = f.readAll(); f.close();
    const auto m = libinputTag().match(s); QString b = m.hasMatch() ? m.captured() : QString("<libinput></libinput>");
    b.remove(QRegularExpression("\\s*<naturalScroll>[^<]*</naturalScroll>|\\s*<naturalScroll\\s*/>")); b.replace(QRegularExpression("<device([^>]*)/>"), "<device\\1></device>");
    if (!b.contains(QRegularExpression("<device(\\s+category=\"(default)?\")?\\s*>"))) b.replace("<libinput>", "<libinput><device category=\"default\"></device>");
    b.replace(QRegularExpression("(<device[^>]*>)"), QString("\\1<naturalScroll>%1</naturalScroll>").arg(on ? "yes" : "no"));   // „no” wprost: po samym usunięciu wpisu labwc zostawia urządzenie odwrócone
    if (m.hasMatch()) s.replace(m.capturedStart(), m.capturedLength(), b); else { const int at = s.lastIndexOf("</labwc_config>"); if (at < 0) return; s.insert(at, "  " + b + "\n"); }
    QSaveFile o(f.fileName()); if (o.open(QIODevice::WriteOnly)) { o.write(s.toUtf8()); if (o.commit()) QProcess::startDetached("labwc", {"--reconfigure"}); }
}
// Ustawienia po usuniętych stylach (motyw „Catalina”, jego pasek i wskaźnik, menu na pełny ekran) wracają do zwykłych; powłoka woła to przy starcie.
void retireOldStyles() {
    auto &c = cfg(); const QString t = c.value("theme").toString(); bool ch = false; auto drop = [&](const char *k) { if (c.contains(k)) { c.remove(k); ch = true; } };
    const QString before = c.value("window/layoutBefore", "icon:iconify,max,close").toString();
    if (c.value("taskbar/skin").toString().startsWith("@mac")) { c.setValue("taskbar/skin", c.value("taskbar/skin") == "@mac-dark" ? "@liber-dark" : "@liber-light"); ch = true; }
    if (c.value("start/style").toString() == "launchpad") drop("start/style"); for (auto k : {"mouse/cursor", "window/layoutBefore"}) drop(k);
    if (t.startsWith("Catalina")) { c.setValue("theme", t.endsWith("Dark") ? Theme::liberDarkName() : Theme::liberName()); ch = true; }
    if (ch) c.sync();
    const QString dir = qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc"); auto edit = [&](const QString &n, const QString &a, const QString &b) {
        QFile f(dir + n); if (!f.open(QIODevice::ReadOnly)) return; QString s = f.readAll(); f.close(); if (!s.contains(a)) return; s.replace(a, b); QSaveFile o(f.fileName()); if (o.open(QIODevice::WriteOnly)) { o.write(s.toUtf8()); if (o.commit()) QProcess::startDetached("labwc", {"--reconfigure"}); } };
    if (qEnvironmentVariable("XCURSOR_THEME") == "Catalina") { qputenv("XCURSOR_THEME", "ReactOS"); QProcess::startDetached("dbus-update-activation-environment", {"--systemd", "XCURSOR_THEME"}); }
    edit("/environment", "XCURSOR_THEME=Catalina", "XCURSOR_THEME=ReactOS"); if (!t.startsWith("Catalina")) return;
    edit("/rc.xml", "<layout>close,iconify,max:</layout>", "<layout>" + before + "</layout>"); applyTheme(); applyLabwcTheme(Theme::labwcName(c.value("theme").toString(), 0));
}
static void mouseDialog() {
    QDialog d; d.setWindowTitle(TR("Właściwości: Mysz")); d.setWindowIcon(entryIcon("input-mouse")); auto v = new QVBoxLayout(&d); auto g = new QGroupBox(TR("Przewijanie")); v->addWidget(g); auto gl = new QVBoxLayout(g);
    auto c = new QCheckBox(TR("&Odwrócone przewijanie")); c->setChecked(naturalScroll()); gl->addWidget(c);
    auto i = new QLabel(TR("Treść przesuwa się w tę samą stronę co palce na touchpadzie albo kółko myszy.")); i->setWordWrap(true); gl->addWidget(i);
    v->addStretch();
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); v->addWidget(bb); auto ap = bb->button(QDialogButtonBox::Apply); ap->setEnabled(false);
    auto save = [=] { if (ap->isEnabled()) { if (c->isChecked() != naturalScroll()) setNaturalScroll(c->isChecked()); } ap->setEnabled(false); }; QObject::connect(c, &QCheckBox::toggled, ap, [ap] { ap->setEnabled(true); });
    QObject::connect(ap, &QPushButton::clicked, &d, save); QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&, save] { save(); d.accept(); }); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); d.resize(380, 180); d.exec();
}
// ---------------------------------------------------------------- ekrany (wlr-randr)
struct Mode { int w = 0, h = 0; double hz = 0; bool cur = false, pref = false; QString arg() const { return QString("%1x%2@%3Hz").arg(w).arg(h).arg(hz, 0, 'f', 3); } };
struct Output { QString name, desc; bool on = false; QList<Mode> modes; Mode cur() const { for (auto &m : modes) if (m.cur) return m; return {}; } };
static QList<Output> outputs() {
    QProcess p; p.start("wlr-randr", {"--json"}); p.waitForFinished(3000); QList<Output> r;
    for (auto v : QJsonDocument::fromJson(p.readAllStandardOutput()).array()) {
        auto o = v.toObject(); Output x; x.name = o["name"].toString(); x.on = o["enabled"].toBool();
        x.desc = QStringList{o["make"].toString(), o["model"].toString()}.join(' ').trimmed(); if (x.desc.isEmpty() || x.desc == "Unknown Unknown") x.desc = o["description"].toString();
        for (auto mv : o["modes"].toArray()) { auto m = mv.toObject(); x.modes << Mode{m["width"].toInt(), m["height"].toInt(), m["refresh"].toDouble(), m["current"].toBool(), m["preferred"].toBool()}; }
        r << x;
    }
    return r;
}
static bool setMode(const QString &out, const Mode &m) { return QProcess::execute("wlr-randr", {"--output", out, "--mode", m.arg()}) == 0; }
// zapisane tryby (rozdzielczość i odświeżanie) przywracane przez powłokę przy starcie sesji
void applyDisplayModes() {
    for (auto &o : outputs()) {
        QString s = cfg().value("display/" + o.name).toString(); if (s.isEmpty() || !o.on || o.cur().arg() == s) continue;
        for (auto &m : o.modes) if (m.arg() == s) { setMode(o.name, m); break; }
    }
}
// jasne/ciemne programy GTK i Qt (nie dotyczy okien RosWay, które mają własny motyw): zmienne dla programów uruchamianych odtąd
void applyAppScheme() {
    bool dark = cfg().value("apps/dark", false).toBool();
    QString gt = QFile::exists("/usr/share/themes/Yaru/gtk-3.0/gtk.css") ? "Yaru" : "Adwaita";   // Ubuntu: Yaru jak w GNOME
    bool mat = cfg().value("theme").toString().startsWith(Theme::materiaName()) && QFile::exists(dark ? "/usr/share/themes/Materia-dark/gtk-3.0/gtk.css" : "/usr/share/themes/Materia/gtk-3.0/gtk.css");   // pakiet materia-gtk-theme
    qputenv("GTK_THEME", mat ? QByteArray(dark ? "Materia-dark" : "Materia") : (gt + (dark ? ":dark" : "")).toUtf8());                   // GTK 3 i 4 (też LibreOffice, Firefox)
    qputenv("ADW_DEBUG_COLOR_SCHEME", dark ? "prefer-dark" : "prefer-light");      // programy libadwaita
    QStringList vars{"GTK_THEME", "ADW_DEBUG_COLOR_SCHEME"};
    if (QFile::exists(QLibraryInfo::path(QLibraryInfo::PluginsPath) + "/platformthemes/libqgtk3.so")) { qputenv("QT_QPA_PLATFORMTHEME", "gtk3"); vars << "QT_QPA_PLATFORMTHEME"; }   // Qt za motywem GTK
    QProcess::startDetached("dbus-update-activation-environment", QStringList{"--systemd"} + vars);
    // gdy RosWay jest jedynym pulpitem (Debian) także ustawienia GNOME/portalu; w sesji obok GNOME (Ubuntu) ich nie ruszamy
    if (qEnvironmentVariableIsEmpty("ROSWAY_LABWC_DIR")) {
        QProcess::startDetached("gsettings", {"set", "org.gnome.desktop.interface", "color-scheme", dark ? "prefer-dark" : "default"});
        QProcess::startDetached("gsettings", {"set", "org.gnome.desktop.interface", "gtk-theme", mat ? (dark ? "Materia-dark" : "Materia") : dark ? gt + "-dark" : gt});
    }
}
void offerPapirus(QWidget *p); void startupDialog();
static QString hzText(double hz) { return QString("%1 Hz").arg(qRound(hz)); }

// Efekty (Właściwości ekranu → Wygląd → Efekty…, IDD_EFFAPPEARANCE): animacje. Pozostałe efekty ReactOS nie mają tu odpowiednika.
// labwc (łatka rosway-animations) i powłoka czytają jeden znacznik, więc zmiana działa od razu.
static QString noAnimFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/rosway/no-animations"; }
bool animationsOn() { return cfg().value("effects/animations", true).toBool() && vulkan(); }
void applyAnimations() {
    if (animationsOn()) QFile::remove(noAnimFile()); else if (!QFile::exists(noAnimFile())) { QFile f(noAnimFile()); if (f.open(QIODevice::WriteOnly)) f.write(/*pl*/"wyłączone w Właściwościach ekranu\n"); }
}
// Elementy pulpitu (Właściwości ekranu → Pulpit → Dostosuj pulpit…): wielkość i widoczność ikon; zapisuje dopiero OK albo Zastosuj w głównym oknie
static void desktopItems(QWidget *p, std::function<void()> &save) {
    static QHash<QString, QVariant> set; if (!save) set.clear(); auto val = [&](const QString &k, const QVariant &def) { return set.contains(k) ? set[k] : cfg().value("desktop/" + k, def); };
    QDialog d(p); d.setWindowTitle(TR("Elementy pulpitu")); auto v = new QVBoxLayout(&d); auto all = new QCheckBox(TR("&Pokaż ikony pulpitu")); all->setChecked(val("showIcons", true).toBool()); v->addWidget(all);
    auto h = new QHBoxLayout; auto sl = new QLabel(TR("&Wielkość ikon:")); auto sz = new QComboBox; sl->setBuddy(sz); for (auto [t, z] : {std::pair<QString, int>(TR("Małe"), 32), std::pair<QString, int>(TR("Średnie"), 48), std::pair<QString, int>(TR("Duże"), 96)}) sz->addItem(t, z); sz->setCurrentIndex(qMax(0, sz->findData(val("iconSize", 32).toInt()))); h->addWidget(sl); h->addWidget(sz, 1); v->addLayout(h);
    auto g = new QGroupBox(TR("Ikony systemowe")); auto gv = new QVBoxLayout(g); v->addWidget(g); QList<std::pair<QString, QCheckBox *>> sys;
    for (auto [k, n] : {std::pair<QString, QString>("computer", str("shell32", "IDS_MYCOMPUTER")), std::pair<QString, QString>("documents", str("shell32", "IDS_PERSONAL")), std::pair<QString, QString>("recycle", str("shell32", "IDS_RECYCLEBIN_FOLDER_NAME"))}) { auto c = new QCheckBox(n); c->setChecked(val(k, true).toBool()); gv->addWidget(c); sys << std::pair(k, c); }
    auto en = [=](bool on) { sl->setEnabled(on); sz->setEnabled(on); g->setEnabled(on); }; en(all->isChecked()); QObject::connect(all, &QCheckBox::toggled, &d, en);
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); v->addWidget(bb); QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); all->setMinimumWidth(300); v->setSizeConstraint(QLayout::SetFixedSize);
    if (!d.exec()) return;
    set["showIcons"] = all->isChecked(); set["iconSize"] = sz->currentData(); for (auto &[k, c] : sys) set[k] = c->isChecked();
    save = [] { for (auto it = set.begin(); it != set.end(); ++it) cfg().setValue("desktop/" + it.key(), it.value()); };
}
static void effectsDialog(QWidget *p) {
    Dialog d("desk", "IDD_EFFAPPEARANCE", p);
    for (auto c : d.findChildren<QCheckBox *>()) c->setEnabled(false);
    for (auto c : d.findChildren<QComboBox *>()) { c->setEditable(false); c->setEnabled(false); }
    auto an = d.get<QCheckBox>("IDC_EFFAPPEARANCE_ANIMATION"); auto ty = d.get<QComboBox>("IDC_EFFAPPEARANCE_ANIMATIONTYPE");
    an->setText(TR("&Animuj okna, ikony pulpitu i przejście po zalogowaniu")); an->setEnabled(true); an->setChecked(animationsOn()); ty->addItem(TR("Jak w Windows 7"));
    // tak działa pulpit RosWay na stałe
    for (const char *id : {"IDC_EFFAPPEARANCE_SMOOTHING", "IDC_EFFAPPEARANCE_DRAGFULLWINDOWS"}) if (auto c = d.get<QCheckBox>(id)) c->setChecked(true);
    d.get<QComboBox>("IDC_EFFAPPEARANCE_SMOOTHINGTYPE")->addItem(TR("Standardowa"));
    // miejsce po „Użyj dużych ikon”, które w ReactOS też jest nieczynne
    auto fl = d.get<QCheckBox>("IDC_EFFAPPEARANCE_LARGEICONS"); bool can = flip3dSupported(); fl->setText(can ? TR("Alt+&Tab w trójwymiarze (Flip 3D z Windows 7)") : TR("Alt+&Tab w trójwymiarze (Flip 3D): działa po ponownym zalogowaniu")); fl->setEnabled(true); fl->setChecked(cfg().value("effects/flip3d", false).toBool());
    d.press("IDOK", [&] { cfg().setValue("effects/flip3d", fl->isChecked()); cfg().setValue("effects/animations", an->isChecked()); cfg().sync(); applyAnimations(); d.accept(); });
    d.press("IDCANCEL", [&] { d.reject(); });
    d.exec();
}

static void settingsTab(QWidget *s, QDialog &d, std::function<void()> &saveHook) {
    auto outs = std::make_shared<QList<Output>>(outputs()); auto sel = std::make_shared<int>(0);
    for (int i = 0; i < outs->size(); i++) if ((*outs)[i].on) { *sel = i; break; }
    auto mon = s->findChild<QWidget *>("IDC_SETTINGS_MONSEL"); auto pv = new QLabel(s); pv->setGeometry(mon->geometry()); pv->setAlignment(Qt::AlignCenter); mon->hide();
    if (auto x = s->findChild<QWidget *>("IDC_RESOLUTION_PREVIEW")) x->hide();
    auto dev = s->findChild<QLabel *>("IDC_SETTINGS_DEVICE"); auto res = s->findChild<QSlider *>("IDC_SETTINGS_RESOLUTION"); auto rt = s->findChild<QLabel *>("IDC_SETTINGS_RESOLUTION_TEXT");
    auto bpp = s->findChild<QComboBox *>("IDC_SETTINGS_BPP"); auto spec = s->findChild<QLabel *>("IDC_SETTINGS_SPECTRUM");
    bpp->setEditable(false); bpp->addItem(str("desk", "IDS_COLOR_32BIT")); { QPixmap g(spec->size()); QPainter p(&g); QLinearGradient lg(0, 0, g.width(), 0); for (int i = 0; i <= 6; i++) lg.setColorAt(i / 6.0, QColor::fromHsv(i * 60 % 360, 255, 255)); p.fillRect(g.rect(), lg); spec->setPixmap(g); spec->setFrameStyle(QFrame::Panel | QFrame::Sunken); }
    if (auto a = s->findChild<QPushButton *>("IDC_SETTINGS_ADVANCED")) a->hide();
    // częstotliwość odświeżania (w ReactOS pod „Zaawansowane… → Monitor”; tu od razu na karcie)
    auto hl = new QLabel(TR("Częstotli&wość odświeżania ekranu:"), s); auto hz = new QComboBox(s); hl->setBuddy(hz);
    QRect g = s->findChild<QWidget *>("1818")->geometry(); hl->setGeometry(g.x(), g.bottom() + 10, 170, 16); hz->setGeometry(g.x() + 172, g.bottom() + 7, s->width() - g.x() - 178, 22);
    auto sizes = [=] { QList<QSize> l; for (auto &m : (*outs)[*sel].modes) if (!l.contains(QSize(m.w, m.h))) l << QSize(m.w, m.h); std::sort(l.begin(), l.end(), [](QSize a, QSize b) { return a.width() * a.height() < b.width() * b.height(); }); return l; };
    auto draw = [=] {
        QPixmap px(pv->size()); px.fill(Qt::transparent); QPainter p(&px); int n = outs->size(); QPixmap m = bmp("monitor"); if (!n) { pv->setText(TR("Nie znaleziono ekranu (wlr-randr).")); return; }
        int w = qMin(px.width() / n - 6, int(px.height() * 1.4)); QPixmap sm = m.scaled(w, px.height(), Qt::KeepAspectRatio, Qt::SmoothTransformation); w = sm.width();
        for (int i = 0; i < n; i++) {
            QRect r(px.width() / 2 - n * (w + 6) / 2 + i * (w + 6), (px.height() - sm.height()) / 2, sm.width(), sm.height()); p.drawPixmap(r.topLeft(), sm);
            QFont f = p.font(); f.setPointSize(18); f.setBold(true); p.setFont(f); p.setPen(i == *sel ? QColor("#0a246a") : Qt::gray); p.drawText(r.adjusted(0, 0, 0, -sm.height() / 4), Qt::AlignCenter, QString::number(i + 1));
            if (i == *sel && n > 1) { p.setPen(QPen(QColor("#0a246a"), 2, Qt::DotLine)); p.drawRect(r.adjusted(1, 1, -1, -1)); }
        }
        pv->setPixmap(px);
    };
    auto fillHz = [=] {
        QSize z = sizes().value(res->value()); QSignalBlocker b(hz); hz->clear(); Mode c = (*outs)[*sel].cur(); QList<Mode> l;
        for (auto &m : (*outs)[*sel].modes) if (QSize(m.w, m.h) == z) l << m; std::sort(l.begin(), l.end(), [](auto &a, auto &b) { return a.hz > b.hz; });
        for (auto &m : l) { hz->addItem(hzText(m.hz) + (m.pref ? TR(" (zalecana)") : ""), m.arg()); if (QSize(c.w, c.h) == z && qAbs(m.hz - c.hz) < 0.01) hz->setCurrentIndex(hz->count() - 1); }
        rt->setText(QString(str("desk", "IDS_PIXEL")).replace("%lux%lu", QString(TR("%1 na %2")).arg(z.width()).arg(z.height())));
    };
    auto pick = [=] {
        auto &o = (*outs)[*sel]; dev->setText(QString("%1. %2 (%3)").arg(*sel + 1).arg(o.desc.isEmpty() ? o.name : o.desc, o.name));
        auto l = sizes(); Mode c = o.cur(); QSignalBlocker b(res); res->setRange(0, qMax(0, int(l.size()) - 1)); res->setPageStep(1); res->setValue(qMax(0, int(l.indexOf(QSize(c.w, c.h))))); fillHz(); draw();
    };
    QObject::connect(res, &QSlider::valueChanged, s, [=] { fillHz(); });
    // klik w numer monitora wybiera ekran
    struct Click : QObject { std::function<void(QPoint)> f; bool eventFilter(QObject *, QEvent *e) override { if (e->type() == QEvent::MouseButtonPress) f(static_cast<QMouseEvent *>(e)->position().toPoint()); return false; } };
    auto c = new Click; c->setParent(pv); c->f = [=](QPoint pt) { int n = outs->size(); if (n < 2) return; int w = pv->width() / n; *sel = qBound(0, pt.x() / qMax(1, w), n - 1); pick(); }; pv->installEventFilter(c);
    if (outs->isEmpty()) { res->setEnabled(false); hz->setEnabled(false); dev->setText(TR("Brak informacji o ekranie (wlr-randr).")); draw(); return; }
    pick();
    saveHook = [=, &d] {
        auto &o = (*outs)[*sel]; QString want = hz->currentData().toString(); Mode old = o.cur(); if (want.isEmpty() || want == old.arg()) return;
        Mode nm; for (auto &m : o.modes) if (m.arg() == want) nm = m;
        if (!setMode(o.name, nm)) { QMessageBox::warning(&d, TR("Ustawienia monitora"), TR("Ekran nie przyjął trybu ") + want + "."); return; }
        // jak w ReactOS: potwierdzenie z odliczaniem, inaczej powrót do poprzedniego trybu
        Dialog q("desk", "IDD_CONFIRMSETTINGS", &d); auto tl = q.get<QLabel>("IDC_TIMEOUTTEXT"); int left = 15; QTimer t;
        auto tick = [&] { tl->setText(QString(str("desk", "IDS_TIMEOUTTEXT")).replace("%d", QString::number(left))); if (left-- <= 0) q.reject(); };
        QObject::connect(&t, &QTimer::timeout, &q, tick); tick(); t.start(1000); q.press("IDYES", [&] { q.accept(); }); q.press("IDNO", [&] { q.reject(); });
        if (q.exec() == QDialog::Accepted) { cfg().setValue("display/" + o.name, want); cfg().sync(); *outs = outputs(); pick(); }
        else { setMode(o.name, old); *outs = outputs(); pick(); }
    };
}

static void display(const QString &tab = {}) {
    QDialog d; d.setWindowTitle(TR("Właściwości: Ekran")); d.setWindowIcon(icon("shell35")); auto v = new QVBoxLayout(&d); v->setContentsMargins(7, 7, 7, 7); auto tabs = new QTabWidget; v->addWidget(tabs); auto pg = [&](const char *i) { auto w = new QWidget; fill(w, "desk", i); w->setFixedSize(dialogSize("desk", i)); return w; }; auto b = pg("IDD_BACKGROUND"), a = pg("IDD_APPEARANCE"), st = pg("IDD_SETTINGS"); tabs->addTab(b, TR("Pulpit")); tabs->addTab(a, TR("Wygląd")); tabs->addTab(st, TR("Ustawienia"));
    std::function<void()> saveDisplay; settingsTab(st, d, saveDisplay); std::function<void()> saveNight; nightLightTab(tabs, st->minimumSize(), saveNight);
    auto list = b->findChild<QTreeWidget *>("IDC_BACKGROUND_LIST"); list->setHeaderHidden(true); auto prev = b->findChild<QLabel *>("IDC_BACKGROUND_PREVIEW"); auto mode = b->findChild<QComboBox *>("IDC_PLACEMENT_COMBO"); auto colb = b->findChild<QPushButton *>("IDC_COLOR_BUTTON"); QStringList mk = {"fill", "fit", "stretch", "center", "tile"}; mode->setEditable(false); mode->addItems({TR("Wypełnij"), TR("Dopasuj"), TR("Rozciągnij"), TR("Wyśrodkuj"), TR("Sąsiadująco")}); mode->setCurrentIndex(qMax(0, int(mk.indexOf(cfg().value("wallpaperMode", "fill").toString())))); QColor col(cfg().value("background", "#21578d").toString()); QString cur = cfg().value("wallpaper", dataDir() + "/wallpaper/Mizu.png").toString(); std::function<void()> saveIcons; QObject::connect(b->findChild<QPushButton *>("IDC_DESKTOP_CUSTOM"), &QPushButton::clicked, &d, [&] { desktopItems(&d, saveIcons); });
    auto add = [&](const QString &n, const QString &p) { auto i = new QTreeWidgetItem(list, {n}); i->setData(0, Qt::UserRole, p); i->setIcon(0, icon(p.isEmpty() ? "shell200" : isVideo(p) ? "shell224" : "shell226")); if (p == cur) list->setCurrentItem(i); return i; }; add(TR("(Brak)"), ""); for (auto &f : QDir(dataDir() + "/wallpaper").entryInfoList({"*.png", "*.jpg"})) add(f.completeBaseName(), f.filePath()); if (!cur.isEmpty() && !cur.startsWith(dataDir())) add(QFileInfo(cur).completeBaseName(), cur);
    auto show = [&] { QPixmap m = bmp("monitor"); QRect scr(13, 10, 152, 112); QPalette p = colb->palette(); QPixmap sw(40, 10); sw.fill(col); colb->setIcon(sw); colb->setIconSize({40, 10}); QPainter q(&m); double k = m.width() / 178.0; QImage im(m.size(), QImage::Format_RGB32); im = m.toImage(); int W = m.width(), H = m.height(); QRgb c0 = im.pixel(W / 2, H / 3); int l = W / 2, r = W / 2, t = H / 3, o = H / 3; while (l > 0 && im.pixel(l - 1, H / 3) == c0) l--; while (r < W - 1 && im.pixel(r + 1, H / 3) == c0) r++; while (t > 0 && im.pixel(W / 2, t - 1) == c0) t--; while (o < H - 1 && im.pixel(W / 2, o + 1) == c0) o++; scr = QRect(QPoint(l, t), QPoint(r, o)); Q_UNUSED(k) q.fillRect(scr, col); QPixmap w(isVideo(cur) ? videoPoster(cur, true) : cur); if (!w.isNull()) { q.setClipRect(scr); int i = mode->currentIndex(); if (i == 4) { w = w.scaledToWidth(qMax(8, w.width() * scr.width() / 1280)); q.drawTiledPixmap(scr, w); } else { QSize s = i == 3 ? w.size() * scr.width() / 1280 : w.size().scaled(scr.size(), i == 2 ? Qt::IgnoreAspectRatio : i == 1 ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding); q.drawPixmap(QRect(scr.center() - QPoint(s.width() / 2, s.height() / 2), s), w); } } q.end(); prev->setPixmap(m.scaled(prev->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)); prev->setAlignment(Qt::AlignCenter); };
    QObject::connect(list, &QTreeWidget::currentItemChanged, &d, [&](QTreeWidgetItem *i) { if (i) { cur = i->data(0, Qt::UserRole).toString(); show(); } }); QObject::connect(mode, &QComboBox::currentIndexChanged, &d, show); QObject::connect(colb, &QPushButton::clicked, &d, [&] { QColor c = QColorDialog::getColor(col, &d); if (c.isValid()) { col = c; show(); } }); QObject::connect(b->findChild<QPushButton *>("IDC_BROWSE_BUTTON"), &QPushButton::clicked, &d, [&] { QString f = QFileDialog::getOpenFileName(&d, {}, QDir::homePath(), vulkan() ? TR("Obrazy i filmy (*.png *.jpg *.jpeg *.bmp *.webp *.mp4 *.m4v *.webm *.mkv *.mov)") : TR("Obrazy (*.png *.jpg *.jpeg *.bmp *.webp)")); int code = 0; if (isVideo(f) && !vulkan()) { QMessageBox::information(&d, TR("Tapeta"), vulkanWhy()); return; } if (isVideo(f) && videoPoster(f, true, &code).isEmpty()) { QMessageBox::warning(&d, TR("Tapeta"), code == 3 ? TR("Do tapet wideo potrzebne są pakiety gstreamer1.0-plugins-good i gstreamer1.0-libav.") : TR("Nie udało się odtworzyć tego filmu. Plik jest uszkodzony albo brakuje dekodera (pakiet gstreamer1.0-libav).")); return; } if (!f.isEmpty()) list->setCurrentItem(add(QFileInfo(f).completeBaseName(), f)); });
    if (auto dc = b->findChild<QPushButton *>("IDC_DESKTOP_CUSTOM")) { auto mb = new QPushButton(TR("&Animowane tapety…"), b); mb->setGeometry(dc->geometry().translated(dc->width() + 8, 0)); mb->resize(qMax(dc->width(), mb->sizeHint().width()), dc->height()); needsVulkan(mb); QObject::connect(mb, &QPushButton::clicked, &d, [&] { QString f = motionDialog(&d); if (!f.isEmpty()) { QTreeWidgetItem *it = nullptr; for (int i = 0; i < list->topLevelItemCount(); i++) if (list->topLevelItem(i)->data(0, Qt::UserRole).toString() == f) it = list->topLevelItem(i); list->setCurrentItem(it ? it : add(QFileInfo(f).completeBaseName(), f)); } }); }
    show();
    auto vs = a->findChild<QComboBox *>("IDC_APPEARANCE_VISUAL_STYLE"), cs = a->findChild<QComboBox *>("IDC_APPEARANCE_COLORSCHEME"), sz = a->findChild<QComboBox *>("IDC_APPEARANCE_SIZE");
    if (auto ef = a->findChild<QPushButton *>("IDC_APPEARANCE_EFFECTS")) { QObject::connect(ef, &QPushButton::clicked, &d, [&d] { effectsDialog(&d); }); needsVulkan(ef); }
    // ikony: w miejscu nieczynnego przycisku „Zaawansowane…”
    auto icl = new QLabel(TR("&Ikony:"), a); auto icc = new QComboBox(a); icl->setBuddy(icc); icc->addItems({"ReactOS", "Papirus"}); icc->setCurrentIndex(papirus());
    if (auto ad = a->findChild<QWidget *>("IDC_APPEARANCE_ADVANCED")) ad->hide();
    { int x0 = vs->geometry().right() + 14, w = a->width() - x0 - 7; if (auto ef = a->findChild<QWidget *>("IDC_APPEARANCE_EFFECTS")) ef->move(ef->x(), vs->y() - 2); icl->setGeometry(x0, cs->y() - 16, w, 15); icc->setGeometry(x0, cs->y(), w, cs->height()); }
    // motyw innych programów (GTK, Qt): prawa kolumna pod przyciskami Efekty/Zaawansowane
    auto apl = new QLabel(TR("&Programy GTK i Qt:"), a); auto apc = new QComboBox(a); apl->setBuddy(apc); apc->addItems({TR("Jasne"), TR("Ciemne")}); apc->setCurrentIndex(cfg().value("apps/dark", false).toBool());
    { int x0 = vs->geometry().right() + 14, w = a->width() - x0 - 7; QWidget *szl = nullptr; for (auto l : a->findChildren<QLabel *>()) if (l->text().startsWith(TR("Rozmiar czcionki"))) szl = l;
      apl->setGeometry(x0, szl ? szl->y() : sz->y() - 16, w, 15); apc->setGeometry(x0, sz->y(), w, sz->height()); apc->setToolTip(TR("Zmiana obejmie programy uruchomione od teraz (np. Firefox, LibreOffice, GIMP, Telegram).")); } vs->setEditable(false); for (auto &n : Theme::available()) vs->addItem(n == Theme::classicName() ? str("desk", "IDS_CLASSIC_THEME") : Theme::title(n), n); vs->setCurrentIndex(vs->findData(Theme::get().name())); cs->setEditable(false);
    auto th = [vs] { return vs->currentData().toString(); }; int sch = cfg().value("scheme", 0).toInt(); auto fillCs = [&] { QSignalBlocker q(cs); cs->clear(); auto l = Theme::schemesOf(th()); bool c = !l.isEmpty(); if (sch >= l.size()) sch = 0; cs->addItems(c ? l : QStringList{TR("Domyślny")}); if (c) cs->setCurrentIndex(sch); cs->setEnabled(c); }; fillCs(); sz->addItem(TR("Normalny")); for (auto w : {(QWidget *)sz, a->findChild<QWidget *>("IDC_APPEARANCE_ADVANCED")}) if (w) w->setEnabled(false); auto pv = a->findChild<QWidget *>("IDC_APPEARANCE_PREVIEW"); auto pl = new QLabel(a); pl->setGeometry(pv->geometry()); pv->hide();
    auto tprev = [&] { Theme t; t.load(th(), sch); QPixmap m(pl->size()); m.fill(t.sys("background", {33, 87, 141})); QPainter p(&m); auto win = [&](QRect r, int st, const QString &s) { t.draw(&p, {r.x(), r.y(), r.width(), 24}, "Window.Caption", st); p.fillRect(r.adjusted(0, 24, 0, 0), t.sys("btnface", {240, 240, 240})); t.draw(&p, {r.x(), r.y() + 24, 5, r.height() - 24}, "Window.FrameLeft", st); t.draw(&p, {r.right() - 4, r.y() + 24, 5, r.height() - 24}, "Window.FrameRight", st); t.draw(&p, {r.x(), r.bottom() - 4, r.width(), 5}, "Window.FrameBottom", st); p.setPen(t.sys(st == 1 ? "captiontext" : "inactivecaptiontext", Qt::black)); p.setFont(t.font("sysmetrics", "captionfont")); p.drawText(QRect(r.x() + 10, r.y(), r.width(), 24), Qt::AlignVCenter, s); }; win({20, 14, 250, 110}, 2, TR("Nieaktywne okno")); win({45, 48, 280, 118}, 1, TR("Aktywne okno")); t.draw(&p, {230, 128, 80, 24}, "Button.Pushbutton", 5); p.setPen(t.sys("btntext", Qt::black)); p.setFont(QFont("Tahoma", 8)); if (t.flat()) p.setPen(t.sys("onprimary")); p.drawText(QRect(230, 128, 80, 24), Qt::AlignCenter, "OK"); p.setPen(t.sys("btntext", Qt::black)); t.draw(&p, {62, 84, 13, 13}, "Button.Checkbox", 5); p.drawText(82, 95, TR("Opcja")); t.draw(&p, {302, 74, 16, 40}, "ScrollBar.ThumbBtnVert", 1); t.draw(&p, {0, m.height() - 22, m.width(), 22}, "TaskBar.BackgroundBottom"); pl->setPixmap(m); }; QObject::connect(vs, &QComboBox::currentIndexChanged, &d, [&] { fillCs(); tprev(); }); QObject::connect(cs, &QComboBox::currentIndexChanged, &d, [&](int i) { if (!Theme::schemesOf(th()).isEmpty() && i >= 0) { sch = i; tprev(); } }); tprev();
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); v->addWidget(bb); auto save = [&] { if (saveIcons) { saveIcons(); saveIcons = {}; } cfg().setValue("wallpaper", cur); cfg().setValue("wallpaperMode", mk[mode->currentIndex()]); cfg().setValue("background", col.name()); bool cl = !Theme::schemesOf(th()).isEmpty(), ch = th() != cfg().value("theme", "Mizu").toString() || (cl && sch != cfg().value("scheme", 0).toInt()); bool ic = icc->currentIndex() != int(papirus()); if (ic && icc->currentIndex()) offerPapirus(&d); if (ch || ic) freezeForTheme(); cfg().setValue("icons", icc->currentIndex() ? "papirus" : "reactos"); if (ic) { cfg().sync(); QProcess::startDetached("pkill", {"-u", qEnvironmentVariable("USER"), "-f", "^rosway shell$"}); } cfg().setValue("theme", th()); cfg().setValue("scheme", sch); cfg().sync(); if (ch || ic) applyLabwcTheme(Theme::labwcName(th(), sch)); if (apc->currentIndex() != cfg().value("apps/dark", false).toBool()) { cfg().setValue("apps/dark", apc->currentIndex() == 1); cfg().sync(); applyAppScheme(); } if (saveDisplay) saveDisplay(); if (saveNight) saveNight(); }; QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] { save(); d.accept(); }); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); QObject::connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, &d, save); v->setSizeConstraint(QLayout::SetFixedSize); tabs->setCurrentIndex(tab == "appearance" ? 1 : tab == "settings" ? 2 : tab == "nightlight" ? 3 : 0); d.exec();
}
static void date() { QDialog d; d.setWindowTitle(TR("Właściwości: Data i godzina")); auto v = new QVBoxLayout(&d); auto c = new QCalendarWidget; v->addWidget(c); auto l = new QLabel; QFont f = l->font(); f.setPointSize(16); l->setFont(f); l->setAlignment(Qt::AlignCenter); v->addWidget(l); auto h = new QHBoxLayout; h->addWidget(new QLabel(TR("Strefa czasowa:"))); auto z = new QComboBox; for (auto &i : QTimeZone::availableTimeZoneIds()) z->addItem(i); QString now = QTimeZone::systemTimeZoneId(); z->setCurrentText(now); h->addWidget(z, 1); v->addLayout(h); QTimer t; auto u = [l] { l->setText(QTime::currentTime().toString("HH:mm:ss")); }; QObject::connect(&t, &QTimer::timeout, l, u); t.start(500); u(); v->addWidget(new QLabel(TR("Zegar jest synchronizowany automatycznie przez Internet."))); auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); v->addWidget(bb); QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); v->setSizeConstraint(QLayout::SetFixedSize); if (d.exec() && z->currentText() != now) { if (QProcess::execute("sudo", {"-n", "timedatectl", "set-timezone", z->currentText()})) QMessageBox::warning(nullptr, TR("Data i godzina"), TR("Nie udało się zmienić strefy czasowej.")); } }
// zawartość folderu Panel sterowania (pokazuje go Eksplorator)
QList<ControlItem> controlItems() {
    QList<ControlItem> l; for (auto [n, i, c] : {std::tuple<QString, const char *, const char *>(TR("Ekran"), "shell35", "control desk"), std::tuple<QString, const char *, const char *>(TR("Pasek zadań i menu Start"), "shell40", "control taskbar"), std::tuple<QString, const char *, const char *>(TR("Wybór stylu"), "shell4", "control styles"), std::tuple<QString, const char *, const char *>(TR("Animowane tapety"), "shell224", "control wallpapers"), std::tuple<QString, const char *, const char *>(TR("Autostart"), "shell25", "control startup"), std::tuple<QString, const char *, const char *>(TR("Kreator ustawień"), "shell278", "rosway setup"), std::tuple<QString, const char *, const char *>(TR("Data i godzina"), "shell276", "control date"), std::tuple<QString, const char *, const char *>(TR("Aktualizacje automatyczne"), "shell47", "wupdmgr"), std::tuple<QString, const char *, const char *>(TR("Opcje zasilania"), "powercfg_acdc", "control powercfg"), std::tuple<QString, const char *, const char *>("Microsoft 365", "applications-office", "control m365"), std::tuple<QString, const char *, const char *>(TR("iCloud i Apple Music"), "applications-internet", "control icloud"), std::tuple<QString, const char *, const char *>(TR("Urządzenia Bluetooth"), "bluetooth", "control bluetooth"), std::tuple<QString, const char *, const char *>(TR("Mysz"), "input-mouse", "control mouse"), std::tuple<QString, const char *, const char *>(TR("Drukarki i faksy"), "shell138", "control printers"), std::tuple<QString, const char *, const char *>(TR("Połączenia sieciowe"), "shell18", "nm-connection-editor"), std::tuple<QString, const char *, const char *>(TR("Menedżer zadań"), "taskmgr", "taskmgr"), std::tuple<QString, const char *, const char *>("System", "shell16", "winver"), std::tuple<QString, const char *, const char *>(TR("Wiersz poleceń"), "shell3", "cmd")})
        if (!QStandardPaths::findExecutable(QString(c).section(' ', 0, 0)).isEmpty()) l << ControlItem{n, QFile::exists(dataDir() + "/icons/16/" + i + ".png") ? icon(i) : entryIcon(i), c, QString(c) == "control wallpapers" ? vulkanWhy() : QString()};
    return l;
}
int controlMain(const QStringList &a) {
    QString w = a.value(0); if (w == "desk") { display(a.value(1)); return 0; } if (w == "taskbar") { taskbarProperties(); return 0; } if (w == "mouse") { mouseDialog(); return 0; } if (w == "date") { date(); return 0; } if (w == "startup") { startupDialog(); return 0; } if (w == "explorer" || w == "styles") { stylesDialog(); return 0; } if (w == "wallpapers") { if (!vulkan()) { QMessageBox::information(nullptr, TR("Animowane tapety"), vulkanWhy()); return 0; } motionDialog(nullptr); return 0; } if (w == "powercfg") { powerOptions(); return 0; } if (w == "m365" || w == "icloud") { webAppsDialog(w); return 0; } if (w == "printers") { printersFolder(a.mid(1)); return 0; } if (w == "bluetooth") { bluetoothManager(a.value(1) == "scan"); return 0; }
    return explorerMain({"control:"});   // samo „control”: folder Panel sterowania w Eksploratorze
}
