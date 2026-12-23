// Kreator pierwszego uruchomienia: strony, teksty i obrazki z instalatora ReactOS (dll/win32/syssetup/wizard.c).
// Język i klawiatura dotyczą sesji RosWay (~/.config/rosway/locale.conf), strefa czasowa i zegar całego systemu.
#include "ros.h"
#include <LayerShellQt/Window>
#include <QtDBus>
#include <QTimeZone>
#include <libintl.h>
QColor logonBackground();
using namespace ros;
static QString S(const char *id) { return str("syssetup", id); }
static QString localeFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/rosway/locale.conf"; }
static QMap<QString, QString> readLocale() {
    QMap<QString, QString> r; QFile f(localeFile()); static const QRegularExpression re("^(LANG|XKB_DEFAULT_LAYOUT)=([A-Za-z0-9_.@,-]+)$");
    if (f.open(QIODevice::ReadOnly)) for (auto &l : QString::fromUtf8(f.readAll()).split('\n')) { auto m = re.match(l); if (m.hasMatch()) r[m.captured(1)] = m.captured(2); } return r;
}
// powłoka przed startem programów: wybrany język (to samo robi rosway-session przy logowaniu)
void applyLocale() {
    QString l = readLocale().value("LANG"); if (l.isEmpty()) return;
    for (auto v : {"LC_ALL", "LANGUAGE", "LC_CTYPE", "LC_NUMERIC", "LC_TIME", "LC_COLLATE", "LC_MONETARY", "LC_MESSAGES", "LC_PAPER", "LC_NAME", "LC_ADDRESS", "LC_TELEPHONE", "LC_MEASUREMENT", "LC_IDENTIFICATION"}) qunsetenv(v);
    qputenv("LANG", l.toUtf8());
}
static QString norm(QString l) { return l.replace(".utf8", ".UTF-8", Qt::CaseInsensitive).replace(".utf-8", ".UTF-8", Qt::CaseInsensitive); }
static QString localeName(const QString &l) {
    QLocale q(l.section('.', 0, 0)); QString n = q.nativeLanguageName(), t = q.nativeTerritoryName(); if (n.isEmpty()) return l; n[0] = n[0].toUpper(); return n + (t.isEmpty() ? "" : " (" + t + ")");
}
static QString offsetText(int s) { int m = qAbs(s) / 60; return QString("(UTC%1%2:%3)").arg(s < 0 ? "-" : "+").arg(m / 60, 2, 10, QChar('0')).arg(m % 60, 2, 10, QChar('0')); }

class Page : public QWidget {   // strona z pliku .rc; wewnętrzne mają biały nagłówek, zewnętrzne pasek z obrazkiem po lewej
public:
    QWidget *body; Page(const QString &id, const char *title, const char *sub, int W, int H, int ico = 0) {
        setFixedSize(W, H);
        if (title) {
            auto h = new QFrame(this); h->setGeometry(0, 0, W, 58); h->setAutoFillBackground(true); QPalette p = h->palette(); p.setColor(QPalette::Window, Qt::white); p.setColor(QPalette::WindowText, Qt::black); h->setPalette(p);
            auto t = new QLabel(S(title), h); QFont f("Tahoma"); f.setPointSize(8); f.setBold(true); t->setFont(f); t->setGeometry(22, 9, W - 136, 16); auto s = new QLabel(S(sub).replace("System AtomDE", "AtomDE"), h); f.setBold(false); s->setFont(f); s->setWordWrap(true); s->setGeometry(42, 25, W - 156, 30);
            auto i = new QLabel(h); i->setPixmap(bmp("syssetup_header")); i->setGeometry(W - 110, 4, 104, 49); auto l = new QFrame(this); l->setFrameStyle(QFrame::HLine | QFrame::Sunken); l->setGeometry(0, 58, W, 2);
        }
        body = new QWidget(this); int y = title ? 66 : 0; body->setGeometry(0, y, W, H - y); fill(body, "syssetup", id); QSignalBlocker b(this);
        if (ico) for (auto l : body->findChildren<QLabel *>()) if (l->x() < 50 && l->width() == 32) l->setPixmap(icon(QString("syssetup_%1").arg(ico)).pixmap(32, 32));
        if (!title) {
            auto bg = new QLabel(body); QPixmap w = bmp("syssetup_watermark"); bg->setPixmap(w.copy(0, 0, w.width(), H)); bg->setGeometry(0, 0, w.width(), H); bg->lower(); setAutoFillBackground(true); QPalette p = palette(); p.setColor(QPalette::Window, Qt::white); p.setColor(QPalette::WindowText, Qt::black); setPalette(p);
        }
    }
    template <class T> T *put(const char *id, T *w) { auto o = body->findChild<QWidget *>(id); w->setParent(body); w->setGeometry(o->geometry()); o->hide(); w->show(); return w; }
    QLabel *label(const QString &starts) { for (auto l : body->findChildren<QLabel *>()) if (l->text().startsWith(starts)) return l; return nullptr; }
};

class Wizard : public QDialog {
public:
    QStackedWidget *st = new QStackedWidget; QPushButton *bk = new QPushButton(TR("< &Wstecz")), *nx = new QPushButton(TR("&Dalej >")), *ca = new QPushButton(TR("Anuluj"));
    QComboBox *lang = new QComboBox, *kbd = new QComboBox, *zone, *apps = new QComboBox; QDateEdit *date; QTimeEdit *time; QCheckBox *ntp; QListWidget *themes; QTimer tick; bool edited = false;
    QDBusInterface td{"org.freedesktop.timedate1", "/org/freedesktop/timedate1", "org.freedesktop.timedate1", QDBusConnection::systemBus()}; QString zone0, kbd0, lang0; bool ntp0 = false; QSet<QString> have;
    Wizard() {
        setWindowTitle(TR("Kreator AtomDE")); setWindowIcon(icon("shell16")); auto v = new QVBoxLayout(this); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0); v->addWidget(st); auto ln = new QFrame; ln->setFrameStyle(QFrame::HLine | QFrame::Sunken); v->addWidget(ln);
        auto h = new QHBoxLayout; h->setContentsMargins(11, 10, 11, 10); v->addLayout(h); h->addStretch(); h->setSpacing(0); h->addWidget(bk); h->addWidget(nx); h->addSpacing(10); h->addWidget(ca); bk->setAutoDefault(false); ca->setAutoDefault(false); nx->setDefault(true);
        connect(bk, &QPushButton::clicked, this, [this] { to(st->currentIndex() - 1); }); connect(ca, &QPushButton::clicked, this, &QDialog::reject); connect(nx, &QPushButton::clicked, this, [this] { if (st->currentIndex() + 1 < st->count()) { if (st->currentIndex() + 2 == st->count()) apply(); to(st->currentIndex() + 1); } else accept(); });
        QSize z = dialogSize("syssetup", "IDD_WELCOMEPAGE"); int W = z.width(), H = qMax(z.height(), dialogSize("syssetup", "IDD_THEMEPAGE").height() + 70);

        auto w = new Page("IDD_WELCOMEPAGE", nullptr, nullptr, W, H); st->addWidget(w); outer(w, "IDC_WELCOMETITLE", TR("Witamy w Kreatorze ustawień AtomDE"));
        if (auto l = w->label(TR("Ten Kreator"))) { l->setText(TR("Ten Kreator pomoże ustawić język, klawiaturę, datę i godzinę oraz wygląd pulpitu.\n\nKreator można później otworzyć z Panelu sterowania.")); l->setFixedHeight(90); }

        // język okien RosWay: po zmianie kreator zaczyna się od nowa w wybranym języku, a powłoka (zasłonięta) uruchamia się ponownie
        auto ll = new QLabel("&Language / Język:", w->body); auto ui = new QComboBox(w->body); ui->addItems({"English", "Polski"}); ui->setCurrentIndex(!english()); ll->setBuddy(ui); { int x = w->body->findChild<QWidget *>("IDC_WELCOMETITLE")->x(); ll->setGeometry(x, 176, 110, 16); ui->setGeometry(x + 114, 173, 130, 22); }
        connect(ui, &QComboBox::activated, this, [this](int n) { const bool i = n == 0; if (i == english()) return; cfg().setValue("ui/language", i ? "en" : "pl"); cfg().sync(); setLanguage(i); QProcess::startDetached("pkill", {"-u", qEnvironmentVariable("USER"), "-f", "^rosway shell$"}); done(77); });
        auto l = new Page("IDD_LOCALEPAGE", "IDS_LOCALETITLE", "IDS_LOCALESUBTITLE", W, H, 4); st->addWidget(l); locale(l);
        auto d = new Page("IDD_DATETIMEPAGE", "IDS_DATETIMETITLE", "IDS_DATETIMESUBTITLE", W, H, 3); st->addWidget(d); clock(d);
        auto t = new Page("IDD_THEMEPAGE", "IDS_THEMESELECTIONTITLE", "IDS_THEMESELECTIONSUBTITLE", W, H); st->addWidget(t); theme(t);

        auto f = new Page("IDD_FINISHPAGE", nullptr, nullptr, W, H); st->addWidget(f); outer(f, "IDC_FINISHTITLE", TR("Kończenie pracy Kreatora ustawień AtomDE")); f->body->findChild<QWidget *>("IDC_RESTART_PROGRESS")->hide();
        if (auto x = f->label("Your computer")) x->hide(); fin = f->label(TR("Instalacja systemu")); fin->setFixedHeight(150);
        v->setSizeConstraint(QLayout::SetFixedSize); to(0);
    }
    QLabel *fin; std::function<void(bool)> cover;
    void outer(Page *p, const char *id, const QString &t) { auto l = p->body->findChild<QLabel *>(id); l->setText(t); QFont f("Tahoma"); f.setPointSize(12); f.setBold(true); l->setFont(f); l->setWordWrap(true); l->setFixedHeight(46); for (auto x : p->body->findChildren<QLabel *>()) if (x != l && x->y() > l->y() && x->y() < l->y() + 60 && x->x() == l->x()) x->move(x->x(), l->y() + 60); }
    void to(int i) { st->setCurrentIndex(i); bool last = i + 1 == st->count(); bk->setEnabled(i > 0 && !last); ca->setEnabled(!last); nx->setText(last ? TR("&Zakończ") : TR("&Dalej >")); nx->setFocus(); }
    void locale(Page *p) {
        QProcess q; q.start("locale", {"-a"}); q.waitForFinished(3000); QStringList l; for (auto &x : QString::fromUtf8(q.readAllStandardOutput()).split('\n')) if (x.contains("utf", Qt::CaseInsensitive) && x.contains('_')) { QString n = norm(x); have << n; l << n; }
        lang0 = readLocale().value("LANG", norm(qEnvironmentVariable("LANG"))); if (!lang0.contains('_')) lang0 = "en_US.UTF-8";
        // języki, których jeszcze nie ma w systemie, da się doinstalować tam, gdzie działa locale-gen (Debian, Ubuntu, Arch)
        if (QFile::exists("/etc/locale.gen")) for (auto x : {"pl_PL", "en_US", "en_GB", "de_DE", "fr_FR", "es_ES", "it_IT", "pt_BR", "cs_CZ", "sk_SK", "uk_UA", "ru_RU", "lt_LT", "nl_NL", "sv_SE", "nb_NO", "ja_JP", "zh_CN"}) { QString n = QString(x) + ".UTF-8"; if (!l.contains(n)) l << n; }
        if (!l.contains(lang0)) l << lang0; QCollator c; std::sort(l.begin(), l.end(), [&](auto &a, auto &b) { return c.compare(localeName(a), localeName(b)) < 0; }); l.removeDuplicates();
        for (auto &x : l) { lang->addItem(localeName(x) + (have.contains(x) ? "" : TR(" – do pobrania")), x); } lang->setCurrentIndex(lang->findData(lang0));
        p->put("IDC_LOCALETEXT", lang); lang->resize(lang->width() * 0.92, 22); if (auto t = p->label(TR("By zmienić"))) t->setText(TR("Dotyczy programów. Okna AtomDE są po polsku.")), t->setFixedWidth(300);
        p->body->findChild<QWidget *>("IDC_CUSTOMLOCALE")->hide(); p->body->findChild<QWidget *>("IDC_CUSTOMLAYOUT")->hide(); if (auto t = p->label(TR("Aby zmienić układ"))) t->hide();
        QFile f("/usr/share/X11/xkb/rules/evdev.lst"); bool in = false; QList<std::pair<QString, QString>> ks; bindtextdomain("xkeyboard-config", "/usr/share/locale"); bind_textdomain_codeset("xkeyboard-config", "UTF-8"); QByteArray lg = qgetenv("LANGUAGE"); qputenv("LANGUAGE", "pl"); textdomain(textdomain(nullptr));   // nazwy układów po polsku, jak reszta okien
        if (f.open(QIODevice::ReadOnly)) for (auto &x : f.readAll().split('\n')) { if (x.startsWith('!')) { in = x.contains("layout"); continue; } QString y = QString::fromUtf8(x).trimmed(); if (!in || y.isEmpty()) continue; QString id = y.section(' ', 0, 0), n = y.section(' ', 1).trimmed(); if (id != "custom") ks << std::pair(QString::fromUtf8(dgettext("xkeyboard-config", n.toUtf8().constData())), id); }
        if (lg.isNull()) qunsetenv("LANGUAGE"); else qputenv("LANGUAGE", lg);
        std::sort(ks.begin(), ks.end(), [&](auto &a, auto &b) { return c.compare(a.first, b.first) < 0; }); for (auto &k : ks) kbd->addItem(k.first + " (" + k.second + ")", k.second);
        QFile e(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/environment"); if (e.open(QIODevice::ReadOnly)) for (auto &x : QString::fromUtf8(e.readAll()).split('\n')) if (x.startsWith("XKB_DEFAULT_LAYOUT=")) kbd0 = x.section('=', 1).trimmed();
        if (kbd->findData(kbd0) < 0 && !kbd0.isEmpty()) kbd->addItem(kbd0, kbd0); kbd->setCurrentIndex(kbd->findData(kbd0)); p->put("IDC_LAYOUTTEXT", kbd); kbd->resize(lang->size());
    }
    void clock(Page *p) {
        date = p->put("IDC_DATEPICKER", new QDateEdit); time = p->put("IDC_TIMEPICKER", new QTimeEdit); date->setCalendarPopup(true); date->setDisplayFormat("d MMMM yyyy"); time->setDisplayFormat("HH:mm:ss"); for (QWidget *w : {(QWidget *)date, (QWidget *)time}) w->resize(w->width(), 22);
        zone = p->body->findChild<QComboBox *>("IDC_TIMEZONELIST"); ntp = p->body->findChild<QCheckBox *>("IDC_AUTODAYLIGHT"); ntp->setText(TR("&Synchronizuj zegar z internetem")); QDBusMessage ga = QDBusMessage::createMethodCall(td.service(), td.path(), "org.freedesktop.DBus.Properties", "GetAll"); ga << td.interface(); QVariantMap pr = QDBusReply<QVariantMap>(QDBusConnection::systemBus().call(ga)).value(); zone0 = pr["Timezone"].toString(); if (zone0.isEmpty()) zone0 = QString::fromUtf8(QTimeZone::systemTimeZoneId()); ntp0 = pr["NTP"].toBool();
        auto now = QDateTime::currentDateTimeUtc(); QList<std::pair<int, QString>> zs; QFile f("/usr/share/zoneinfo/tzdata.zi"); for (auto &z : QTimeZone::availableTimeZoneIds()) { QString n = QString::fromUtf8(z); if (n == zone0 || n == "UTC" || (n.contains('/') && !n.startsWith("Etc/") && !n.startsWith("SystemV/") && !n.startsWith("US/") && !n.startsWith("posix") && !n.startsWith("right"))) zs << std::pair(QTimeZone(z).standardTimeOffset(now), n); }
        std::sort(zs.begin(), zs.end()); for (auto &z : zs) zone->addItem(offsetText(z.first) + " " + QString(z.second).replace('_', ' '), z.second); zone->setCurrentIndex(zone->findData(zone0)); zone->setMaxVisibleItems(16);
        ntp->setChecked(ntp0); ntp->setEnabled(pr["CanNTP"].toBool()); auto en = [this] { date->setEnabled(!ntp->isChecked()); time->setEnabled(!ntp->isChecked()); if (ntp->isChecked()) edited = false; show_(); }; connect(ntp, &QCheckBox::toggled, this, en); connect(zone, &QComboBox::currentIndexChanged, this, [this] { show_(); });
        for (auto e : {(QDateTimeEdit *)date, (QDateTimeEdit *)time}) connect(e, &QDateTimeEdit::dateTimeChanged, this, [this] { if (!busy) edited = true; }); connect(&tick, &QTimer::timeout, this, [this] { show_(); }); tick.start(1000); en();
    }
    bool busy = false;
    void show_() { if (edited) return; busy = true; auto n = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone(zone->currentData().toString().toUtf8())); date->setDate(n.date()); time->setTime(n.time()); busy = false; }
    void theme(Page *p) {
        themes = p->put("IDC_THEMEPICKER", new QListWidget); int h = p->body->height(); themes->setGeometry(22, 4, p->width() - 44, h - 36); themes->setViewMode(QListView::IconMode); themes->setMovement(QListView::Static); themes->setIconSize({180, 163}); themes->setGridSize({194, 192}); themes->setWordWrap(true);
        QString cur = cfg().value("theme", Theme::defaultName()).toString(); for (auto &t : Theme::available()) { bool cl = t == Theme::classicName(); auto i = new QListWidgetItem(QIcon(bmp("syssetup_thm" + (cl ? QString("classic") : t.toLower().remove(' ')))), Theme::title(t), themes); i->setData(Qt::UserRole, t); if (t == cur) themes->setCurrentItem(i); }
        auto al = new QLabel(TR("&Programy GTK i Qt:"), p->body); apps->setParent(p->body); al->setBuddy(apps); apps->addItems({TR("Jasne"), TR("Ciemne")}); apps->setCurrentIndex(cfg().value("apps/dark", false).toBool()); al->setGeometry(22, h - 24, 120, 16); apps->setGeometry(146, h - 27, 130, 22); al->show(); apps->show();
    }
    bool call(const char *m, const QVariantList &a) { return td.callWithArgumentList(QDBus::Block, m, a).type() != QDBusMessage::ErrorMessage; }
    void apply() {
        QApplication::setOverrideCursor(Qt::WaitCursor); QStringList root, done; bool restart = false; QString L = lang->currentData().toString(), K = kbd->currentData().toString(), Z = zone->currentData().toString();
        if (L != lang0 || K != kbd0) {
            QDir().mkpath(QFileInfo(localeFile()).path()); auto m = readLocale(); if (L != lang0) m["LANG"] = L; if (K != kbd0 && !K.isEmpty()) m["XKB_DEFAULT_LAYOUT"] = K;
            QSaveFile f(localeFile()); if (f.open(QIODevice::WriteOnly)) { for (auto i = m.begin(); i != m.end(); ++i) f.write((i.key() + "=" + i.value() + "\n").toUtf8()); f.commit(); }
        }
        if (L != lang0) { restart = true; done << TR("Język: ") + localeName(L) + TR(" (programy uruchomione od teraz)"); if (!have.contains(L)) root << QString("{ grep -qE '^%1 UTF-8' /etc/locale.gen || echo '%1 UTF-8' >> /etc/locale.gen; locale-gen; }").arg(L); }
        if (K != kbd0 && !K.isEmpty()) {
            QFile e(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/environment"); if (e.open(QIODevice::ReadOnly)) { QString s = e.readAll(); e.close(); s.replace(QRegularExpression("^XKB_DEFAULT_LAYOUT=.*$", QRegularExpression::MultilineOption), "XKB_DEFAULT_LAYOUT=" + K); QSaveFile o(e.fileName()); if (o.open(QIODevice::WriteOnly)) { o.write(s.toUtf8()); o.commit(); } }
            QProcess::startDetached("labwc", {"--reconfigure"}); done << TR("Klawiatura: ") + kbd->currentText();
        }
        // zegar jest wspólny dla całego systemu: bez uprawnień dokończy to sudo w wierszu poleceń
        if (Z != zone0) { if (!call("SetTimezone", {Z, false})) root << "timedatectl set-timezone '" + Z + "'"; done << TR("Strefa czasowa: ") + QString(Z).replace('_', ' '); }
        bool n = ntp->isChecked(); if (n != ntp0) { if (!call("SetNTP", {n, false})) root << QString("timedatectl set-ntp %1").arg(n ? "true" : "false"); done << (n ? TR("Zegar synchronizowany z internetem") : TR("Zegar ustawiany ręcznie")); }
        if (edited && !n) { QDateTime t(date->date(), time->time(), QTimeZone(Z.toUtf8())); if (!call("SetTime", {qlonglong(t.toMSecsSinceEpoch() * 1000), false, false})) root << "timedatectl set-time '" + t.toString("yyyy-MM-dd HH:mm:ss") + "'"; done << TR("Data i godzina: ") + QLocale().toString(t, "d MMMM yyyy, HH:mm"); }
        QString T = themes->currentItem() ? themes->currentItem()->data(Qt::UserRole).toString() : QString(); bool cl = T == Theme::classicName();
        if (!T.isEmpty() && T != cfg().value("theme", Theme::defaultName()).toString()) { cfg().setValue("theme", T); int sc = cfg().value("scheme", 0).toInt(); if (sc >= Theme::schemesOf(T).size()) sc = 0; cfg().setValue("scheme", sc); cfg().sync(); applyLabwcTheme(Theme::labwcName(T, sc)); done << TR("Motyw: ") + T; }
        if (bool dk = apps->currentIndex() == 1; dk != cfg().value("apps/dark", false).toBool()) { cfg().setValue("apps/dark", dk); cfg().sync(); applyAppScheme(); done << QString(TR("Programy GTK i Qt: ")) + (dk ? "ciemne" : "jasne"); }
        QApplication::restoreOverrideCursor(); bool ok = true;
        if (!root.isEmpty()) { fin->setText(TR("Dokończ w oknie wiersza poleceń…")); ok = runRoot(root.join(" && ")); }
        if (!ok && L != lang0 && !have.contains(L)) {   // język nie został zainstalowany: nie zapisuj go dla sesji
            restart = false; auto m = readLocale(); if (lang0 == norm(qEnvironmentVariable("LANG"))) m.remove("LANG"); else m["LANG"] = lang0;
            QSaveFile f(localeFile()); if (f.open(QIODevice::WriteOnly)) { for (auto i = m.begin(); i != m.end(); ++i) f.write((i.key() + "=" + i.value() + "\n").toUtf8()); f.commit(); }
        }
        if (restart) QProcess::startDetached("pkill", {"-u", qEnvironmentVariable("USER"), "-f", "^rosway shell$"});   // powłoka wstaje sama, już z nowym językiem
        fin->setText((done.isEmpty() ? TR("Ustawienia pozostały bez zmian.") : TR("Zapisano ustawienia:\n• ") + done.join("\n• ")) + (ok ? "" : TR("\n\nCzęść zmian wymagała hasła administratora i nie została zapisana.")) + TR("\n\nKliknij Zakończ."));
    }
    bool runRoot(const QString &cmd) {
        QTemporaryFile mark; if (!mark.open()) return false; QProcess p; QEventLoop l; connect(&p, &QProcess::finished, &l, &QEventLoop::quit); connect(&p, &QProcess::errorOccurred, &l, &QEventLoop::quit); setEnabled(false); if (cover) cover(false);   // okno wiersza poleceń musi być widoczne
        p.start("cmd", {"sh", "-c", TR("echo 'Ustawienia całego komputera wymagają hasła administratora.'; if sudo sh -c \"$1\"; then echo ok > \"$2\"; else printf 'Nie udało się. Naciśnij Enter. '; read -r x; fi"), "sh", cmd, mark.fileName()}); l.exec(); if (cover) cover(true); setEnabled(true); return mark.readAll().startsWith("ok");
    }
};
// Na czas kreatora pulpit, pasek i okna są zasłonięte (warstwa nad wszystkim, na każdym ekranie). Nic nie jest zamykane ani
// minimalizowane, więc po zakończeniu kreatora, także awaryjnym, wszystko wraca dokładnie tak, jak było.
class Cover : public QWidget {
public:
    QWidget *box = nullptr;
    Cover(QScreen *s, bool keys) {
        using LW = LayerShellQt::Window; setWindowTitle(TR("Kreator AtomDE")); setScreen(s); QPalette p = palette(); p.setColor(QPalette::Window, logonBackground()); setPalette(p); setAutoFillBackground(true); setGeometry(s->geometry());
        winId(); windowHandle()->setScreen(s); auto l = LW::get(windowHandle()); l->setLayer(LW::LayerOverlay); l->setScope("setup"); l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(keys ? LW::KeyboardInteractivityExclusive : LW::KeyboardInteractivityNone);
    }
    void hold(QWidget *w) {
        auto f = new QFrame(this); f->setFrameStyle(QFrame::Panel | QFrame::Raised); f->setLineWidth(1); f->setAutoFillBackground(true); f->setPalette(QApplication::palette()); auto v = new QVBoxLayout(f); v->setContentsMargins(2, 2, 2, 2); v->setSpacing(0); v->setSizeConstraint(QLayout::SetFixedSize);
        auto t = new QWidget; t->setFixedHeight(26); t->setAutoFillBackground(true); const bool li = Theme::get().liber(); t->setFixedHeight(li ? 34 : 26); t->setBackgroundRole(li ? QPalette::Window : QPalette::Highlight);   // LiberNT: belka w kolorze okna
        auto h = new QHBoxLayout(t); h->setContentsMargins(6, 0, 6, 0); h->setSpacing(6);
        auto i = new QLabel; i->setPixmap(w->windowIcon().pixmap(16, 16)); auto n = new QLabel(w->windowTitle()); QFont b = n->font(); b.setBold(!li); n->setFont(b); n->setForegroundRole(li ? QPalette::WindowText : QPalette::HighlightedText); h->addWidget(i); h->addWidget(n); h->addStretch();
        v->addWidget(t); w->setParent(f, Qt::Widget); v->addWidget(w); w->show(); box = f; place();
    }
    void place() { if (box) { box->adjustSize(); box->move((width() - box->width()) / 2, (height() - box->height()) / 2); } }
    void resizeEvent(QResizeEvent *) override { place(); }
    void closeEvent(QCloseEvent *e) override { e->ignore(); }
};
int setupMain() {
    cfg().setValue("setup/done", true); cfg().sync(); int rc = 77;
  while (rc == 77) {   // 77: zmieniono język okien
    Wizard w; QEventLoop l; QObject::connect(&w, &QDialog::finished, &l, [&](int r) { rc = r == 77 ? 77 : r == QDialog::Accepted ? 0 : 1; l.quit(); });
    if (!QGuiApplication::platformName().startsWith("wayland")) { w.exec(); continue; }
    QList<Cover *> cs; for (auto s : QGuiApplication::screens()) { bool main = s == QGuiApplication::primaryScreen(); auto c = new Cover(s, main); if (main) c->hold(&w); cs << c; }
    QObject::connect(qApp, &QGuiApplication::screenAdded, &w, [&](QScreen *s) { auto c = new Cover(s, false); cs << c; c->show(); });
    QObject::connect(qApp, &QGuiApplication::screenRemoved, &w, [&](QScreen *s) { for (int i = cs.size() - 1; i >= 0; i--) if (!cs[i]->box && cs[i]->screen() == s) cs.takeAt(i)->deleteLater(); });
    w.cover = [&](bool on) { for (auto c : cs) c->setVisible(on); }; w.cover(true); w.nx->setFocus(); l.exec(); w.hide(); w.setParent(nullptr); qDeleteAll(cs);
  }
  return rc;
}
// pierwsze uruchomienie: konto bez żadnych ustawień RosWay
void startSetup() {
    bool fresh = !cfg().contains("setup/done") && !cfg().contains("theme") && !cfg().contains("wallpaper") && !cfg().contains("quicklaunch/items");
    if (!cfg().contains("theme")) {   // nowe konto dostaje motyw domyślny; kto używał RosWay przed zmianą domyślnego, zostaje przy Mizu
        cfg().setValue("theme", fresh ? Theme::defaultName() : QString("Mizu")); if (fresh) { cfg().setValue("apps/dark", Theme::defaultName() == Theme::liberDarkName());
            for (auto [k, v] : {std::pair("explorer/style", "files"), {"control/style", "win11"}, {"start/style", "win10"}, {"terminal/style", "wt"}}) if (!cfg().contains(k)) cfg().setValue(k, v); }   // style nowych kont; istniejące zostają przy swoich
        cfg().sync(); applyTheme(); if (fresh) applyLabwcTheme(Theme::labwcName(Theme::defaultName(), 0));
    }
    if (cfg().contains("setup/done")) return;
    if (fresh) QProcess::startDetached("rosway", {"setup"}); else cfg().setValue("setup/done", true);
}
