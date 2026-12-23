// Panel sterowania w układzie Ustawień z Windows 11 oraz małe okno „Wybór stylu” (Eksplorator, Panel sterowania i menu Start).
// Kolory, czcionki i ikony są z RosWay. Przełączniki działają od razu; pozycje ze strzałką otwierają te same okna co klasyczny Panel.
#pragma once
#include <QAccessible>
#include <QFileSystemWatcher>
#include <pwd.h>
#include <unistd.h>

namespace settings11 {
using namespace motion; using files::box; using files::card; using files::chevron; using files::ink; using files::radius;
// część motywów ReactOS (np. Mizu) ma zaznaczenie prawie w kolorze tła; przełącznik byłby wtedy niewidoczny
QColor accent() { const QColor a = files::accent(), w = qApp->palette().color(QPalette::Window); return qAbs(qGray(a.rgb()) - qGray(w.rgb())) > 60 ? a : QColor(0x1a, 0x78, 0xc2); }
QColor onAccent() { return accent() == files::accent() ? qApp->palette().color(QPalette::HighlightedText) : QColor(Qt::white); }
QPixmap mono(const QString &n, const QColor &c, int z = 20) {
    QPixmap m(QString("%1/liber/%2-32.png").arg(dataDir(), n)); if (m.isNull()) return m; QPainter p(&m); p.setCompositionMode(QPainter::CompositionMode_SourceIn); p.fillRect(m.rect(), c); p.end();
    const double r = qApp->devicePixelRatio(); m = m.scaled(QSize(z, z) * r, Qt::KeepAspectRatio, Qt::SmoothTransformation); m.setDevicePixelRatio(r); return m;
}
QFont sized(double k, bool bold) { QFont f = qApp->font(); f.setPointSizeF(f.pointSizeF() > 0 ? f.pointSizeF() * k : 9 * k); if (bold) f.setWeight(QFont::DemiBold); return f; }

struct Opt {   // jedno ustawienie; get i set: przełącznik, cmd: otwierane okno
    QString page, ic, name, about, cmd; std::function<bool()> get; std::function<void(bool)> set; QString why; bool tip = false;   // tip: na stronie głównej
};
void flag(const char *k, bool on) { cfg().setValue(k, on); cfg().sync(); }
QList<Opt> options() {
    const QString v = vulkanWhy(); auto is = [](const char *k, bool d) { return [k, d] { return cfg().value(k, d).toBool(); }; };
    QList<Opt> l{
        {"system", "desktop", TR("Ekran"), TR("Rozdzielczość, odświeżanie"), "control desk settings"},
        {"system", "speaker_2", TR("Dźwięk"), TR("Głośność programów, wybór głośnika"), "sndvol32"},
        {"system", "alert_snooze", TR("Nie przeszkadzać"), TR("Powiadomienia bez chmurek"), {}, is("notify/dnd", false), [](bool on) { flag("notify/dnd", on); }},
        {"system", "battery_charge", TR("Zasilanie"), TR("Wygaszanie ekranu, usypianie, blokada"), "control powercfg"},
        {"system", "rw_gauge", TR("Menedżer zadań"), TR("Uruchomione programy i obciążenie komputera"), "taskmgr"},
        {"system", "rw_camera", TR("Zrzut ekranu"), TR("Cały ekran, okno albo zaznaczony obszar"), "rosway screenshot"},
        {"system", "rw_record", TR("Nagrywanie ekranu"), TR("Film z całego ekranu albo zaznaczonego obszaru"), "rosway record"},
        {"system", "rw_term", TR("Wiersz poleceń"), TR("Okno poleceń systemu"), "cmd"},
        {"system", "rw_info", TR("Informacje"), TR("Wersja AtomDE i systemu"), "winver"},
        {"devices", "bluetooth", "Bluetooth", {}, {}, [] { return btState() == 1; }, [](bool on) { btPower(on); }},
        {"devices", "rw_add", TR("Urządzenia Bluetooth"), TR("Parowanie, łączenie i usuwanie"), "control bluetooth"},
        {"devices", "rw_mouse", TR("Odwrócone przewijanie"), TR("Treść przesuwa się za palcami i kółkiem myszy"), {}, [] { return naturalScroll(); }, [](bool on) { setNaturalScroll(on); }},
        {"devices", "rw_printer", TR("Drukarki i faksy"), TR("Kolejka wydruku, drukarka domyślna, strona testowa"), "control printers"},
        {"devices", "rw_globe", TR("Wykrywaj drukarki w sieci"), TR("Powiadamia o nowych drukarkach w sieci"), {}, is("printers/discover", true), [](bool on) { flag("printers/discover", on); }},
        {"devices", "rw_add", TR("Wyszukaj drukarki w sieci"), TR("Kreator dodawania drukarki"), "control printers add"},
        {"network", "wifi_1", TR("Połączenia sieciowe"), TR("Wi-Fi, sieć przewodowa, VPN"), "nm-connection-editor"},
        {"look", "rw_image", TR("Tło"), TR("Tapeta, jej położenie i kolor pulpitu"), "control desk", {}, {}, {}, true},
        {"look", "rw_film", TR("Animowane tapety"), TR("Wyszukiwanie i pobieranie z motionbgs.com"), "control wallpapers", {}, {}, v},
        {"look", "rw_brush", TR("Motywy"), TR("Motyw graficzny, kolory i ikony"), "control desk appearance", {}, {}, {}, true},
        {"look", "rw_style", TR("Wybór stylu"), TR("Eksplorator, Panel sterowania, menu Start i Wiersz poleceń"), "control styles", {}, {}, {}, true},
        {"look", "rw_dark", TR("Ciemne programy"), TR("Ciemny wygląd programów GTK i Qt"), {}, is("apps/dark", false), [](bool on) { flag("apps/dark", on); applyAppScheme(); }, {}, true},
        {"look", "rw_motion", TR("Animacje"), TR("Animacje okien i pulpitu"), {}, [] { return animationsOn(); }, [](bool on) { flag("effects/animations", on); applyAnimations(); }, v},
        {"look", "rw_flip", "Flip 3D", flip3dSupported() ? TR("Alt+Tab w trójwymiarze, jak w Windows 7") : TR("Działa z labwc z łatką AtomDE, po ponownym zalogowaniu"), {}, [] { return vulkan() && cfg().value("effects/flip3d", false).toBool(); }, [](bool on) { flag("effects/flip3d", on); }, v},
        {"look", "rw_taskbar", TR("Pasek zadań i menu Start"), TR("Położenie, motyw paska i ikony zasobnika"), "control taskbar"},
        {"look", "rw_apps", TR("Podgląd okien na pasku zadań"), TR("Miniatury okien po najechaniu na przycisk programu"), {}, is("taskbar/preview", true), [](bool on) { flag("taskbar/preview", on); }},
        {"look", "desktop", TR("Pulpity"), TR("Podgląd pulpitów i okien, też pod Win+Tab"), "rosway desks"},
        {"look", "rw_image", TR("Pełny ekran na osobnym pulpicie"), TR("Program w trybie pełnoekranowym dostaje własny pulpit"), {}, is("desks/fullscreen", true), [](bool on) { flag("desks/fullscreen", on); }},
        {"look", "rw_crop", TR("Lewy górny róg"), TR("Dotknięcie rogu ekranu pokazuje przycisk podglądu pulpitów"), {}, is("desks/corner", true), [](bool on) { flag("desks/corner", on); }},
        {"look", "rw_side", TR("Panel boczny"), TR("Szybkie ustawienia w prawym górnym rogu ekranu"), {}, is("sidepanel/enabled", true), [](bool on) { flag("sidepanel/enabled", on); }},
        {"look", "rw_settings", TR("Tryb ułatwiony panelu bocznego"), TR("Kliknięcie kafelka otwiera jego opcje zamiast go przełączać"), {}, is("sidepanel/easy", false), [](bool on) { flag("sidepanel/easy", on); }},
        {"look", "rw_apps", TR("Ikony pulpitu"), TR("Pokazuje ikony na pulpicie"), {}, is("desktop/showIcons", true), [](bool on) { flag("desktop/showIcons", on); }},
        {"apps", "rw_start", TR("Autostart"), TR("Programy uruchamiane po zalogowaniu"), "control startup"},
        {"apps", "rw_globe", "Microsoft 365", TR("Word, Excel i inne programy w osobnych oknach"), "control m365"},
        {"apps", "rw_music", TR("iCloud i Apple Music"), TR("Pages, Zdjęcia, Notatki i inne programy Apple w osobnych oknach"), "control icloud"},
        {"apps", "rw_folder", TR("Pliki"), TR("Otwiera Eksplorator"), "explorer"},
        {"time", "rw_clock", TR("Data i godzina"), TR("Kalendarz i strefa czasowa"), "control date"},
        {"time", "rw_globe", TR("Język i klawiatura"), TR("Kreator ustawień: język, układ klawiatury, strefa czasowa"), "rosway setup"},
        {"update", "rw_update", TR("Aktualizacje automatyczne"), TR("AtomDE, pakiety deb, Snap i Flatpak"), "wupdmgr", {}, {}, {}, true}};
    l.removeIf([](const Opt &o) { return !o.cmd.isEmpty() && QStandardPaths::findExecutable(o.cmd.section(' ', 0, 0)).isEmpty(); }); return l;
}
struct Page { QString id, ic, name; };
QList<Page> pages() { return {{"home", "rw_home", TR("Strona główna")}, {"system", "desktop", "System"}, {"devices", "bluetooth", TR("Bluetooth i urządzenia")}, {"network", "wifi_1", TR("Sieć i Internet")}, {"look", "rw_brush", TR("Personalizacja")}, {"apps", "rw_apps", TR("Aplikacje")}, {"time", "rw_clock", TR("Czas i język")}, {"update", "rw_update", TR("Aktualizacje")}}; }

struct Row : QAbstractButton {   // karta ustawienia; cała jest klikalna
    Opt o; QString sub; Live live{this, 55};
    Row(const Opt &x) : o(x), sub(x.about) { setText(o.name); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); setFixedHeight(qMax(64, 2 * fontMetrics().height() + 30)); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); setCheckable(bool(o.get)); state(); if (!o.why.isEmpty()) { setEnabled(false); explainDisabled(this, o.why); }
        connect(this, &QAbstractButton::clicked, this, [this](bool on) { if (o.set) o.set(on); else launch(o.cmd); state(); }); }
    void state() { if (o.get) setChecked(o.get()); if (o.ic == "bluetooth" && o.get) { QString w; const int b = btState(&w); if (o.why.isEmpty()) setEnabled(b >= 0); sub = b < 0 ? TR("Nie znaleziono adaptera Bluetooth") : w.isEmpty() ? TR("Włącza i wyłącza Bluetooth") : TR("Połączono: %1").arg(w); } setAccessibleName(o.name); setAccessibleDescription(o.why.isEmpty() ? sub : o.why); update(); }
    QSize sizeHint() const override { return {400, height()}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const bool on = isEnabled(); const double h = live("h", on && underMouse()), d = live("d", on && isDown()), dim = on ? 1 : .42; box(p, rect(), card(), radius() / 2.0, hasFocus() ? ink(170) : ink(24)); if (h > 0) box(p, rect(), ink(qRound(9 * h + 6 * d)), radius() / 2.0); p.setOpacity(dim);
        p.drawPixmap(20, (height() - 20) / 2, mono(o.ic, ink(225))); const int lh = fontMetrics().height(), w = width() - 60 - (o.get ? 112 : 48); int y = (height() - (sub.isEmpty() ? lh : 2 * lh + 2)) / 2;
        p.setFont(font()); p.setPen(ink(240)); p.drawText(QRect(60, y, w, lh), Qt::AlignVCenter, fontMetrics().elidedText(o.name, Qt::ElideRight, w)); if (!sub.isEmpty()) { p.setPen(ink(155)); p.drawText(QRect(60, y + lh + 2, w, lh), Qt::AlignVCenter, fontMetrics().elidedText(sub, Qt::ElideRight, w)); }
        if (!o.get) return chevron(p, QPointF(width() - 22 + 2 * d, height() / 2.0), 0, ink(190));
        const double k = live("on", isChecked()); const QRectF s(width() - 56, height() / 2.0 - 10, 40, 20); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(mix(ink(150), accent(), k), 1)); QColor off = ink(14); p.setBrush(mix(off, accent(), k)); p.drawRoundedRect(s.adjusted(.5, .5, -.5, -.5), 10, 10);
        const double r = 6 + h; p.setPen(Qt::NoPen); p.setBrush(mix(ink(190), onAccent(), k)); p.drawEllipse(QPointF(s.x() + 10 + 20 * k, s.center().y()), r, r); p.setPen(ink(235)); p.drawText(QRectF(s.x() - 70, 0, 60, height()), Qt::AlignVCenter | Qt::AlignRight, isChecked() ? TR("Wł.") : TR("Wył."));
    }
};
struct Nav : QAbstractButton {   // kategoria z lewej
    QString ic, id; bool cur = false; Live live{this, 55}; Nav(const Page &g) : ic(g.ic), id(g.id) { setText(g.name); setAccessibleName(g.name); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); setFixedHeight(38); }
    QSize sizeHint() const override { return {240, 38}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const QRect r = rect().adjusted(0, 1, 0, -1); const double c = live("c", cur), h = live("h", underMouse()); if (c + h > 0) box(p, r, ink(qRound(qMin(1.0, c + .6 * h) * 16)), radius() / 2.0); if (hasFocus()) box(p, r, Qt::transparent, radius() / 2.0, ink(150)); if (c > 0) box(p, QRectF(0, height() / 2.0 - 8 * c, 3, 16 * c), accent(), 1.5);
        p.drawPixmap(14, 9, mono(ic, mix(ink(220), accent(), c))); p.setPen(ink(235)); p.drawText(QRect(46, 0, width() - 54, height()), Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideRight, width() - 54));
    }
};
struct User : QWidget {   // kto jest zalogowany
    QPixmap face; QString name, login; User() {
        setFixedHeight(64); if (auto *u = getpwuid(getuid())) { login = QString::fromLocal8Bit(u->pw_name); name = QString::fromLocal8Bit(u->pw_gecos).section(',', 0, 0); } if (name.isEmpty()) name = login;
        for (auto &f : {QDir::homePath() + "/.face", "/var/lib/AccountsService/icons/" + login}) { QImageReader r(f); r.setDecideFormatFromContent(true); r.setAutoTransform(true); if (const QImage i = r.read(); !i.isNull()) { face = QPixmap::fromImage(i.scaled(96, 96, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)); break; } }
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform); const QRectF a(12, 8, 48, 48); QPainterPath c; c.addEllipse(a); if (!face.isNull()) { p.setClipPath(c); p.drawPixmap(a, face, QRectF((face.width() - 96) / 2.0, (face.height() - 96) / 2.0, 96, 96)); p.setClipping(false); }
        else { p.fillPath(c, accent()); p.setPen(onAccent()); p.setFont(sized(1.6, true)); p.drawText(a, Qt::AlignCenter, name.left(1).toUpper()); }
        const int x = 72, w = width() - x - 4; p.setFont(sized(1.1, true)); p.setPen(ink(240)); QFontMetrics m(p.font()); p.drawText(QRect(x, 12, w, 20), Qt::AlignVCenter, m.elidedText(name, Qt::ElideRight, w)); p.setFont(font()); p.setPen(ink(155)); p.drawText(QRect(x, 33, w, 18), Qt::AlignVCenter, fontMetrics().elidedText(name == login ? TR("Konto lokalne") : login, Qt::ElideRight, w));
    }
};
struct Hero : QWidget {   // strona główna: tapeta, nazwa komputera i system
    QPixmap wall; QString os; Hero() {
        setFixedHeight(96); QString f = cfg().value("wallpaper", dataDir() + "/wallpaper/Mizu.png").toString(); if (isVideo(f)) f = videoPoster(f); QImageReader r(f); if (r.size().isValid()) r.setScaledSize(r.size().scaled(300, 180, Qt::KeepAspectRatioByExpanding)); wall = QPixmap::fromImage(r.read()); os = QSysInfo::prettyProductName();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform); const QRectF a(0, 2, 150, 88); QPainterPath c; c.addRoundedRect(a, radius() / 2.0, radius() / 2.0); p.fillPath(c, QColor(cfg().value("background", "#21578d").toString()));
        if (!wall.isNull()) { p.setClipPath(c); const QSizeF s = QSizeF(wall.size()).scaled(a.size(), Qt::KeepAspectRatioByExpanding); p.drawPixmap(QRectF(a.center().x() - s.width() / 2, a.center().y() - s.height() / 2, s.width(), s.height()), wall, wall.rect()); p.setClipping(false); }
        const int x = 170, w = width() - x; p.setFont(sized(1.45, true)); p.setPen(ink(240)); p.drawText(QRect(x, 18, w, 30), Qt::AlignVCenter, QFontMetrics(p.font()).elidedText(QSysInfo::machineHostName(), Qt::ElideRight, w)); p.setFont(font()); p.setPen(ink(155)); p.drawText(QRect(x, 50, w, 20), Qt::AlignVCenter, fontMetrics().elidedText(os + " · AtomDE", Qt::ElideRight, w));
    }
};
struct Rise : QWidget {   // strona wjeżdża od dołu, jak w Windows 11
    QPixmap pm; QVariantAnimation a; double k = 0; Rise(QWidget *over) : QWidget(over) {
        setAttribute(Qt::WA_TransparentForMouseEvents); pm = over->grab(); setGeometry(over->rect()); a.setStartValue(0.0); a.setEndValue(1.0); a.setDuration(300); a.setEasingCurve(metroCurve()); connect(&a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { k = v.toDouble(); update(); }); connect(&a, &QVariantAnimation::finished, this, &QObject::deleteLater); show(); raise(); a.start(); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), palette().color(QPalette::Window)); p.setOpacity(k); p.drawPixmap(QPointF(0, 36 * (1 - k)), pm); }
};

// Zmiana stylu Panelu sterowania w innym oknie: otwarte okno w starym stylu ustępuje nowemu
bool chosen() { return cfg().value("control/style").toString() == "win11"; }
void watch(QObject *ctx, std::function<void()> f) {
    auto w = new QFileSystemWatcher({QFileInfo(cfg().fileName()).path()}, ctx); auto t = new QTimer(ctx); t->setSingleShot(true); t->setInterval(200);
    QObject::connect(w, &QFileSystemWatcher::directoryChanged, t, qOverload<>(&QTimer::start)); QObject::connect(t, &QTimer::timeout, ctx, [f] { cfg().sync(); f(); });
}

class Window : public QWidget {
    QList<Opt> opts = options(); QList<Nav *> nav; QList<Row *> rows; QLineEdit *find = new QLineEdit; QLabel *title = new QLabel; QScrollArea *area = new QScrollArea; QString cur; QStringList past; files::Btn *back = new files::Btn("back", TR("Wstecz"));
    void fill(const QString &id, const QString &q) {
        rows.clear(); auto w = new QWidget; auto out = new QHBoxLayout(w); out->setContentsMargins(0, 0, 12, 24); auto col = new QWidget; col->setMaximumWidth(1000); out->addWidget(col, 1); out->setAlignment(col, Qt::Alignment()); auto v = new QVBoxLayout(col); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(4);
        auto add = [&](const Opt &o) { auto r = new Row(o); rows << r; v->addWidget(r); return r; }; auto head = [&](const QString &t) { auto l = new QLabel(t); l->setFont(sized(1.05, true)); v->addSpacing(10); v->addWidget(l); v->addSpacing(4); };
        if (!q.isEmpty()) {
            for (auto &o : opts) { QString where; for (auto &g : pages()) if (g.id == o.page) where = g.name; if (!o.name.contains(q, Qt::CaseInsensitive) && !o.about.contains(q, Qt::CaseInsensitive) && !where.contains(q, Qt::CaseInsensitive)) continue; add(o); }
            if (rows.isEmpty()) { auto l = new QLabel(TR("Nic nie znaleziono.")); v->addWidget(l); }
        } else if (id == "home") { v->addWidget(new Hero); head(TR("Polecane ustawienia")); for (auto &o : opts) if (o.tip) add(o); }
        else for (auto &o : opts) if (o.page == id) add(o);
        v->addStretch(); area->setWidget(w); w->setAutoFillBackground(false); area->verticalScrollBar()->setValue(0);
    }
    void enter() { if (!animationsOn() || !isVisible()) return; layout()->activate(); new Rise(area->viewport()); }
public:
    void go(const QString &id, bool hist = true) {
        if (hist && !cur.isEmpty() && cur != id) past << cur; cur = id; { QSignalBlocker b(find); find->clear(); } for (auto n : nav) { n->cur = n->id == id; n->update(); } for (auto &g : pages()) if (g.id == id) title->setText(g.name); back->setEnabled(!past.isEmpty()); fill(id, {}); enter();
    }
    void goBack() { if (!find->text().isEmpty()) return go(cur, false); if (!past.isEmpty()) go(past.takeLast(), false); }
    Window() {
        setWindowTitle(S("IDS_CONTROLPANEL")); setWindowIcon(icon("shell137")); setMinimumSize(620, 420); resize(cfg().value("control/size", QSize(1020, 680)).toSize()); auto h = new QHBoxLayout(this); h->setContentsMargins(8, 4, 4, 0); h->setSpacing(20);
        auto left = new QWidget; left->setFixedWidth(260); auto l = new QVBoxLayout(left); l->setContentsMargins(4, 4, 4, 8); l->setSpacing(2); l->addWidget(new User); l->addSpacing(6); find->setPlaceholderText(TR("Znajdź ustawienie")); find->setClearButtonEnabled(true); find->setMinimumHeight(32); find->setTextMargins(6, 0, 4, 0); find->setAccessibleName(TR("Znajdź ustawienie")); l->addWidget(find); l->addSpacing(10); h->addWidget(left);
        for (auto &g : pages()) { auto n = new Nav(g); nav << n; l->addWidget(n); connect(n, &QAbstractButton::clicked, this, [this, n] { go(n->id); }); } l->addStretch();
        auto r = new QVBoxLayout; r->setContentsMargins(0, 8, 0, 0); r->setSpacing(14); auto top = new QHBoxLayout; top->setSpacing(8); top->addWidget(back); title->setFont(sized(2, true)); top->addWidget(title, 1); r->addLayout(top); h->addLayout(r, 1);
        area->setWidgetResizable(true); area->setFrameShape(QFrame::NoFrame); area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); area->setFocusPolicy(Qt::NoFocus); area->viewport()->setAutoFillBackground(false); new Glide(area); r->addWidget(area, 1);
        connect(back, &QAbstractButton::clicked, this, [this] { goBack(); }); connect(find, &QLineEdit::textChanged, this, [this](const QString &t) { const QString q = t.trimmed(); if (q.isEmpty()) return go(cur, false); title->setText(TR("Wyniki wyszukiwania")); back->setEnabled(true); for (auto n : nav) { n->cur = false; n->update(); } fill({}, q); });
        connect(find, &QLineEdit::returnPressed, this, [this] { for (auto x : rows) if (x->isEnabled()) { x->setFocus(); break; } }); new QShortcut(QKeySequence::Find, this, [this] { find->setFocus(); find->selectAll(); }); new QShortcut(QKeySequence("Alt+Left"), this, [this] { goBack(); }); new QShortcut(QKeySequence("Escape"), this, [this] { if (!find->text().isEmpty()) find->clear(); });
        btWatch(this, [this] { for (auto x : rows) x->state(); }); watch(this, [this] { if (!chosen()) { launch("control"); close(); return; } for (auto x : rows) x->state(); }); go("home", false);
    }
    void closeEvent(QCloseEvent *e) override { if (!isMaximized()) { cfg().setValue("control/size", size()); cfg().sync(); } QWidget::closeEvent(e); }
};
int run() { (new motion::Driver)->install(); Window w; w.show(); return qApp->exec(); }

// ---- „Wybór stylu”
struct Look : QAbstractButton {   // podgląd stylu z podpisem
    int kind; Live live{this, 55}; Look(int k, const QString &t) : kind(k) { setText(t); setAccessibleName(t); setCheckable(true); setAutoExclusive(true); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::StrongFocus); setFixedSize(212, 156); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const double s = live("s", isChecked()), h = live("h", underMouse()); box(p, QRectF(rect()).adjusted(1, 1, -1, -1), ink(qRound(6 + 8 * h)), radius() / 2.0); p.setBrush(Qt::NoBrush); p.setPen(QPen(mix(ink(40), accent(), s), 1 + s)); p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), radius() / 2.0, radius() / 2.0);
        const QRectF w(14, 12, 184, 106); const bool neu = kind % 2; const double q = neu ? 5 : 0; box(p, w, palette().color(QPalette::Window), q, ink(90)); auto bar = [&](double x, double y, double l, int a = 110, double t = 3) { box(p, {w.x() + x, w.y() + y, l, t}, ink(a), neu ? t / 2 : 0); };
        auto pic = [&](const char *n, double x, double y, int z) { ros::icon(n).paint(&p, QRect(qRound(w.x() + x), qRound(w.y() + y), z, z)); };
        if (!neu) box(p, {w.x() + 1, w.y() + 1, w.width() - 2, 11}, accent(), 0);
        switch (kind) {
        case 0: for (int i = 0; i < 4; i++) bar(6 + i * 20, 16, 14); box(p, {w.x() + 5, w.y() + 23, 174, 9}, card(), 0, ink(70)); box(p, {w.x() + 5, w.y() + 36, 48, 65}, card(), 0, ink(50)); for (int i = 0; i < 5; i++) bar(10 + (i % 3) * 5, 42 + i * 11, 24, 90); box(p, {w.x() + 57, w.y() + 36, 122, 65}, card(), 0, ink(50)); for (int i = 0; i < 6; i++) pic("shell4", 66 + (i % 3) * 38, 42 + i / 3 * 28, 16); break;
        case 1: box(p, {w.x() + 6, w.y() + 4, 48, 11}, card(), 3); pic("shell4", 9, 5, 8); bar(20, 8, 26); box(p, {w.x() + 40, w.y() + 19, 136, 9}, card(), 4.5, ink(40)); for (int i = 0; i < 6; i++) { pic("shell4", 8, 33 + i * 11, 8); bar(20, 36 + i * 11, 22, 90); } box(p, {w.x() + 52, w.y() + 33, 126, 67}, card(), 4, ink(30)); for (int i = 0; i < 4; i++) { box(p, {w.x() + 58 + (i % 2) * 59, w.y() + 39 + i / 2 * 28, 54, 23}, ink(16), 3); pic(i == 3 ? "shell9" : "shell4", 62 + (i % 2) * 59, 43 + i / 2 * 28, 14); bar(80 + (i % 2) * 59, 49 + i / 2 * 28, 26); } break;
        case 2: for (int i = 0; i < 4; i++) bar(6 + i * 20, 16, 14); box(p, {w.x() + 5, w.y() + 23, 174, 78}, card(), 0, ink(50)); { const char *n[] = {"shell35", "shell40", "shell276", "shell47", "shell25", "shell18", "shell16", "shell3"}; for (int i = 0; i < 8; i++) { pic(n[i], 18 + (i % 4) * 41, 30 + i / 4 * 34, 16); bar(13 + (i % 4) * 41, 50 + i / 4 * 34, 26, 90); } } break;
        case 3: p.setPen(Qt::NoPen); p.setBrush(accent()); p.drawEllipse(QPointF(w.x() + 14, w.y() + 14), 6, 6); bar(24, 11, 24); box(p, {w.x() + 8, w.y() + 25, 42, 8}, card(), 2, ink(50)); for (int i = 0; i < 5; i++) { if (i == 1) { box(p, {w.x() + 6, w.y() + 37 + i * 12, 46, 10}, ink(20), 2); box(p, {w.x() + 6, w.y() + 39 + i * 12, 2, 6}, accent(), 1); } box(p, {w.x() + 11, w.y() + 39 + i * 12, 6, 6}, ink(130), 2); bar(21, 41 + i * 12, 24, 90); }
            bar(60, 10, 44, 200, 5); for (int i = 0; i < 4; i++) { box(p, {w.x() + 60, w.y() + 23 + i * 20, 116, 17}, card(), 3, ink(30)); box(p, {w.x() + 65, w.y() + 28 + i * 20, 7, 7}, ink(130), 2); bar(78, 28 + i * 20, 34); bar(78, 33 + i * 20, 48, 60, 2); if (i % 2) box(p, {w.x() + 156, w.y() + 28 + i * 20, 14, 7}, accent(), 3.5); else chevron(p, {w.x() + 168, w.y() + 31.5 + i * 20}, 0, ink(150)); } break;
        case 4: box(p, {w.x(), w.y() + 96, 184, 10}, ink(60), 0); box(p, {w.x() + 2, w.y() + 97, 24, 8}, accent(), 1); box(p, {w.x() + 1, w.y() + 14, 72, 82}, card(), 0, ink(70)); { const char *n[] = {"shell46", "shell3", "shell20", "shell21", "shell22", "shell24", "shell28"}; for (int i = 0; i < 7; i++) { if (i == 2) box(p, {w.x() + 3, w.y() + 38, 68, 11}, accent(), 0); pic(n[i], 5, 17 + i * 11, 9); bar(18, 20 + i * 11, 30, 110); } } box(p, {w.x() + 73, w.y() + 36, 58, 48}, card(), 0, ink(70)); for (int i = 0; i < 4; i++) { pic("shell20", 77, 39 + i * 11, 9); bar(90, 42 + i * 11, 26, 110); } break;
        case 5: box(p, {w.x() + 1, w.y() + 95, 182, 10}, ink(60), 0); box(p, {w.x() + 2, w.y() + 96, 12, 8}, accent(), 0); box(p, {w.x() + 1, w.y() + 10, 142, 85}, QColor(38, 38, 42), 0); { const QColor l(255, 255, 255, 190), t(255, 255, 255, 34); auto dot = [&](double x, double y, double a, double b, QColor c) { box(p, {w.x() + x, w.y() + y, a, b}, c, 0); }; for (double y : {14., 72., 80., 88.}) dot(4, y, 5, 3, l); const char *n[] = {"shell46", "shell3", "shell14", "shell152", "shell137", "shell24"};
            for (int i = 0; i < 6; i++) { pic(n[i], 14, 14 + i * 13, 9); dot(27, 17 + i * 13, 22, 3, l); } const QRectF q[] = {{58, 20, 38, 18}, {98, 20, 18, 18}, {118, 20, 18, 18}, {58, 40, 18, 18}, {78, 40, 18, 18}, {98, 40, 38, 38}, {58, 60, 38, 18}}; for (int i = 0; i < 7; i++) { dot(q[i].x(), q[i].y(), q[i].width(), q[i].height(), t); pic(n[i % 6], qRound(q[i].center().x() - 5), qRound(q[i].center().y() - 5), 10); } } break;
        case 6: box(p, {w.x() + 1, w.y() + 12, 182, 93}, QColor(0, 0, 0), 0); for (int i = 0; i < 4; i++) box(p, {w.x() + 6, w.y() + 18 + i * 9, 26. + i * 17 % 60, 3}, QColor(192, 192, 192), 0); box(p, {w.x() + 6, w.y() + 57, 6, 3}, QColor(192, 192, 192), 0); break;
        case 7: box(p, {w.x() + 6, w.y() + 4, 52, 16}, QColor(12, 12, 12), 4); box(p, {w.x() + 1, w.y() + 15, 182, 90}, QColor(12, 12, 12), 4); box(p, {w.x() + 11, w.y() + 8, 26, 3}, QColor(204, 204, 204), 1.5); bar(68, 8, 7, 150, 2); chevron(p, {w.x() + 84, w.y() + 9}, 90, ink(150)); { const QRgb k[] = {0xff16c60c, 0xffcccccc, 0xff3b78ff, 0xfff9f1a5, 0xffcccccc, 0xff61d6d6}; for (int i = 0; i < 6; i++) box(p, {w.x() + 7 + (i % 2) * 34, w.y() + 22 + i / 2 * 9, 28. - i * 3, 3}, QColor(k[i]), 1.5); box(p, {w.x() + 101, w.y() + 15, 1, 90}, QColor(90, 90, 90), 0); for (int i = 0; i < 4; i++) box(p, {w.x() + 108, w.y() + 22 + i * 9, 30. + i * 13 % 40, 3}, QColor(k[(i + 1) % 6]), 1.5); box(p, {w.x() + 7, w.y() + 48, 2, 7}, Qt::white, 0); } break;
        }
        const double cy = 137; p.setPen(QPen(mix(ink(150), accent(), s), 1.2)); p.setBrush(Qt::NoBrush); p.drawEllipse(QPointF(22, cy), 6.5, 6.5); if (s > 0) { p.setPen(Qt::NoPen); p.setBrush(accent()); p.drawEllipse(QPointF(22, cy), 3.5 * s, 3.5 * s); } p.setPen(ink(235)); p.setFont(font()); p.drawText(QRectF(36, cy - 10, width() - 42, 20), Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideRight, width() - 42)); if (hasFocus()) { p.setBrush(Qt::NoBrush); p.setPen(QPen(ink(200), 1, Qt::DotLine)); p.drawRect(QRectF(32, cy - 10, fontMetrics().horizontalAdvance(text()) + 8, 20)); }
    }
};
}
void stylesDialog() {   // małe okno: osobny wybór dla Eksploratora, Panelu sterowania, menu Start i Wiersza poleceń
    using namespace settings11; QDialog d; d.setWindowTitle(TR("Wybór stylu")); d.setWindowIcon(icon("shell4")); auto v = new QVBoxLayout(&d); v->setContentsMargins(16, 10, 16, 10); v->setSpacing(6); auto g = new QGridLayout; g->setHorizontalSpacing(28); g->setVerticalSpacing(12); v->addLayout(g);
    auto pair = [&](const QString &t, int k, const QString &a, const QString &b, bool second) { auto o = new QVBoxLayout; o->setSpacing(6); g->addLayout(o, k / 4, k / 2 % 2); auto l = new QLabel(t); l->setFont(sized(1.05, true)); o->addWidget(l); auto w = new QWidget; auto h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(12); auto x = new Look(k, a), y = new Look(k + 1, b); h->addWidget(x); h->addWidget(y); (second ? y : x)->setChecked(true); o->addWidget(w); return y; };
    const bool f0 = cfg().value("explorer/style").toString() == "files", c0 = chosen(), m0 = cfg().value("start/style").toString() == "win10"; auto f = pair(TR("Eksplorator plików"), 0, "ReactOS", TR("W stylu Files"), f0), c = pair(S("IDS_CONTROLPANEL"), 2, "ReactOS", TR("W stylu Windows 11"), c0), m = pair(TR("Menu Start"), 4, "ReactOS", TR("W stylu Windows 10"), m0), c2 = pair(TR("Wiersz poleceń"), 6, "ReactOS", TR("W stylu Windows Terminal"), newTerminal());
    auto n = new QLabel(TR("Nowy styl Eksploratora i Wiersza poleceń dostaną okna otwarte od teraz. Panel sterowania i menu Start zmienią się od razu.")); n->setWordWrap(true); n->setFixedWidth(900); v->addWidget(n); auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); v->addWidget(bb); QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject); v->setSizeConstraint(QLayout::SetFixedSize);
    if (!d.exec()) return; if (f->isChecked() != f0) cfg().setValue("explorer/style", f->isChecked() ? "files" : "reactos"); if (c->isChecked() != c0) cfg().setValue("control/style", c->isChecked() ? "win11" : "reactos"); if (m->isChecked() != m0) cfg().setValue("start/style", m->isChecked() ? "win10" : "reactos"); if (c2->isChecked() != newTerminal()) cfg().setValue("terminal/style", c2->isChecked() ? "wt" : "reactos"); cfg().sync();
}
