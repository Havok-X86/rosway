// Panel boczny na wzór paska funkcji (charms) z Windows 8: wskaźnik w prawym górnym rogu pokazuje kwadrat, kliknięcie kwadratu wysuwa panel.
// Na górze panelu są zakładki: szybkie ustawienia (kafelki i suwaki) i powiadomienia (ta sama historia co pod dzwonkiem na pasku LiberNT).
#include <QVariantAnimation>
#include "ros.h"
#include <LayerShellQt/Window>
#include <QAbstractButton>
#include <QBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QProcess>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
#include <QWindow>
using namespace ros;
using LW = LayerShellQt::Window;

namespace {
const int kCorner = 2, kHint = 56, kWidth = 345;

LW *layer(QWidget *w, QScreen *s, LW::Layer l, const char *scope, LW::Anchors a) {
    w->setAttribute(Qt::WA_TranslucentBackground); w->setWindowFlag(Qt::FramelessWindowHint); w->winId(); w->windowHandle()->setScreen(s);
    auto x = LW::get(w->windowHandle()); x->setLayer(l); x->setScope(scope); x->setAnchors(a); return x;
}
QColor back() { auto &t = Theme::get(); return t.flat() ? t.palette().color(QPalette::Window) : t.palette().color(QPalette::Highlight); }
QColor fore() { auto &t = Theme::get(); return t.flat() ? t.palette().color(QPalette::WindowText) : t.palette().color(QPalette::HighlightedText); }

QColor onBack() { auto &t = Theme::get(); return t.palette().color(t.flat() ? QPalette::Highlight : QPalette::HighlightedText); }
QColor onFore() { auto &t = Theme::get(); return t.palette().color(t.flat() ? QPalette::HighlightedText : QPalette::Highlight); }
QColor wash(int a) { QColor c = fore(); c.setAlpha(a); return c; }
QPixmap glyph(const char *n, const QColor &c, int z = 20) {
    QPixmap m(QString("%1/liber/%2-32.png").arg(dataDir(), n)); if (m.isNull()) return m; QPainter p(&m); p.setCompositionMode(QPainter::CompositionMode_SourceIn); p.fillRect(m.rect(), c); p.end();
    const double r = qApp->devicePixelRatio(); m = m.scaled(QSize(z, z) * r, Qt::KeepAspectRatio, Qt::SmoothTransformation); m.setDevicePixelRatio(r); return m;
}
int radius() { return Theme::get().flat() ? 4 : 0; }

struct Button : QAbstractButton {   // wspólne: najechanie, obwódka fokusu
    Button() { setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); }
    void frame(QPainter &p, const QColor &bg) { p.setRenderHint(QPainter::Antialiasing); p.setPen(hasFocus() ? QPen(fore(), 1) : Qt::NoPen); p.setBrush(bg); p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), radius(), radius()); }
};
struct Tab : Button {
    Tab(const QString &t) { setText(t); setCheckable(true); setAutoExclusive(true); setFixedHeight(48); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    QSize sizeHint() const override { return {100, 48}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); if (underMouse()) p.fillRect(rect(), wash(18)); QFont f = font(); f.setBold(isChecked()); p.setFont(f); p.setPen(isChecked() ? fore() : wash(170)); p.drawText(rect(), Qt::AlignCenter, text());
        p.fillRect(QRect(0, height() - 1, width(), 1), wash(40)); if (isChecked()) p.fillRect(QRect(0, height() - 3, width(), 3), onBack());
        if (hasFocus()) { p.setPen(wash(120)); p.drawRect(rect().adjusted(3, 3, -4, -6)); }
    }
};
struct Tile : Button {
    const char *ic; QString sub; bool on = false;
    Tile(const char *i, const QString &t) : ic(i) { setText(t); setFixedHeight(62); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); setAccessibleName(t); }
    QSize sizeHint() const override { return {150, 62}; }
    void set(bool o, const QString &s) { if (on == o && sub == s) return; on = o; sub = s; setToolTip(s); update(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); QColor bg = on ? onBack() : wash(isDown() ? 45 : underMouse() ? 34 : 22), fg = on ? onFore() : fore(); if (on && underMouse()) bg = bg.lighter(108); frame(p, bg);
        p.drawPixmap(12, (height() - 20) / 2, glyph(ic, fg)); QRect r(42, 0, width() - 50, height()); p.setPen(fg); QFontMetrics m(font());
        if (sub.isEmpty()) { p.drawText(r, Qt::AlignVCenter | Qt::TextWordWrap, text()); return; }
        p.drawText(r.adjusted(0, 0, 0, -height() / 2), Qt::AlignBottom, m.elidedText(text(), Qt::ElideRight, r.width())); fg.setAlpha(190); p.setPen(fg); p.drawText(r.adjusted(0, height() / 2 + 1, 0, 0), Qt::AlignTop, m.elidedText(sub, Qt::ElideRight, r.width()));
    }
};
struct Small : Button {   // sam symbol albo sam tekst
    const char *ic;
    Small(const char *i, const QString &tip, int z = 32) : ic(i) { setToolTip(tip); setAccessibleName(tip); if (ic) setFixedSize(z, z); else { setText(tip); setToolTip({}); setFixedHeight(32); } }
    QSize sizeHint() const override { return ic ? size() : QSize(fontMetrics().horizontalAdvance(text()) + 24, 32); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); frame(p, wash(isDown() ? 45 : underMouse() ? 30 : ic ? 0 : 18)); if (!ic) { p.setPen(fore()); p.drawText(rect(), Qt::AlignCenter, text()); return; }
        const int z = width() < 30 ? 12 : 20; p.drawPixmap((width() - z) / 2, (height() - z) / 2, glyph(ic, fore(), z));
    }
};
void ask(QObject *ctx, const QString &prog, const QStringList &a, std::function<void(QString)> f) {   // odpowiedź programu bez blokowania powłoki; brak programu: pusty tekst
    auto p = new QProcess(ctx); auto env = QProcessEnvironment::systemEnvironment(); env.insert("LC_ALL", "C.UTF-8"); p->setProcessEnvironment(env);
    QObject::connect(p, &QProcess::finished, ctx, [p, f] { f(QString::fromUtf8(p->readAllStandardOutput())); p->deleteLater(); });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [p, f](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { f({}); p->deleteLater(); } }); p->start(prog, a);
}

struct Quick : QWidget {
    std::function<void(std::function<void()>)> leave;   // zamknij panel, potem zrób
    Tile *net = new Tile("wifi_1", TR("Sieć")), *bt = new Tile("bluetooth", "Bluetooth"), *dnd = new Tile("alert_snooze", TR("Nie przeszkadzać")), *dark = new Tile("rw_dark", TR("Ciemne programy"));
    Small *mute = new Small("speaker_2", TR("Wycisz")); QSlider *vol = new QSlider(Qt::Horizontal), *bri = new QSlider(Qt::Horizontal); QWidget *volRow, *briRow; QTimer poll; bool wifi = false, radio = false, muted = false, busy = false;
    QWidget *row(QWidget *a, QSlider *s, const QString &name) {
        auto w = new QWidget; auto h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(8); h->addWidget(a); h->addWidget(s, 1); auto l = new QLabel; l->setFixedWidth(38); l->setAlignment(Qt::AlignRight | Qt::AlignVCenter); h->addWidget(l);
        s->setRange(0, 100); s->setAccessibleName(name); s->setToolTip(name); connect(s, &QSlider::valueChanged, l, [l](int v) { l->setText(QString("%1%").arg(v)); }); l->setText("0%"); return w;
    }
    Quick() {
        auto v = new QVBoxLayout(this); v->setContentsMargins(16, 16, 16, 16); v->setSpacing(8); auto g = new QGridLayout; g->setSpacing(8); g->setColumnStretch(0, 1); g->setColumnStretch(1, 1); v->addLayout(g);
        Tile *shot = new Tile("rw_camera", TR("Zrzut ekranu")), *lock = new Tile("rw_lock", TR("Zablokuj")), *off = new Tile("rw_power", TR("Zamknij system"));
        int n = 0; for (auto t : {net, bt, dnd, dark, shot, lock, off}) if (t != bt || btState() >= 0) { g->addWidget(t, n / 2, n % 2); n++; }
        if (btState() < 0) { bt->setParent(this); bt->hide(); }
        auto sun = new QLabel; sun->setPixmap(glyph("brightness_high", fore())); sun->setFixedSize(32, 32); sun->setAlignment(Qt::AlignCenter);
        v->addSpacing(8); v->addWidget(volRow = row(mute, vol, TR("Głośność"))); v->addWidget(briRow = row(sun, bri, TR("Jasność ekranu"))); bri->setMinimum(5); briRow->setVisible(brightnessPct() >= 0); volRow->setEnabled(false);
        v->addStretch(); auto all = new Small(nullptr, TR("Panel sterowania")); v->addWidget(all, 0, Qt::AlignRight);
        connect(net, &Button::clicked, this, [this] { if (wifi) { QProcess::startDetached("nmcli", {"radio", "wifi", radio ? "off" : "on"}); QTimer::singleShot(700, this, [this] { refresh(); }); } else leave([] { launch("nm-connection-editor"); }); });
        connect(bt, &Button::clicked, this, [] { btPower(btState() != 1); }); btWatch(this, [this] { refresh(); });
        connect(dnd, &Button::clicked, this, [this] { flip("notify/dnd"); if (cfg().value("notify/dnd").toBool()) notifyHide(); }); connect(dark, &Button::clicked, this, [this] { flip("apps/dark"); applyAppScheme(); });
        connect(shot, &Button::clicked, this, [this] { leave([] { launch("rosway screenshot"); }); }); connect(lock, &Button::clicked, this, [this] { leave([] { launch("rosway lock"); }); });
        connect(off, &Button::clicked, this, [this] { leave([] { launch("rosway shutdown"); }); }); connect(all, &Button::clicked, this, [this] { leave([] { launch("control"); }); });
        connect(vol, &QSlider::valueChanged, this, [this](int x) { if (!busy) QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(x) + "%"}); });
        connect(bri, &QSlider::valueChanged, this, [this](int x) { if (!busy) QProcess::startDetached("brightnessctl", {"-q", "set", QString::number(x) + "%"}); });
        connect(mute, &Button::clicked, this, [this] { QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", muted ? "0" : "1"}); QTimer::singleShot(150, this, [this] { refresh(); }); });
        connect(&poll, &QTimer::timeout, this, [this] { refresh(); }); poll.start(3000); refresh();
    }
    void flip(const char *k) { cfg().setValue(k, !cfg().value(k, false).toBool()); cfg().sync(); refresh(); }
    static QString onOff(bool b) { return b ? TR("Włączone") : TR("Wyłączone"); }
    void refresh() {
        bool d = cfg().value("notify/dnd", false).toBool(), k = cfg().value("apps/dark", false).toBool(); dnd->set(d, onOff(d)); dark->set(k, onOff(k));
        QString w; int b = btState(&w); if (b >= 0) bt->set(b, b && !w.isEmpty() ? w : onOff(b));
        if (int x = brightnessPct(); x >= 0 && !bri->isSliderDown()) { busy = true; bri->setValue(x); busy = false; }
        ask(this, "wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"}, [this](const QString &o) {
            auto f = o.split(' ', Qt::SkipEmptyParts); bool ok = f.value(0) == "Volume:"; volRow->setEnabled(ok); if (!ok) return;
            muted = o.contains("MUTED"); mute->ic = muted ? "speaker_mute" : "speaker_2"; mute->update(); if (!vol->isSliderDown()) { busy = true; vol->setValue(qRound(f.value(1).toDouble() * 100)); busy = false; }
        });
        ask(this, "nmcli", {"-t", "-f", "WIFI", "general"}, [this](const QString &r) {
            radio = r.trimmed() == "enabled";
            ask(this, "nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "device"}, [this](const QString &o) {
                QString air, wire; wifi = false;
                for (auto &l : o.split('\n', Qt::SkipEmptyParts)) { QString t = l.section(':', 0, 0), st = l.section(':', 1, 1), c = l.section(':', 2).replace("\\:", ":"); if (t == "wifi") wifi = true; if (!st.startsWith("connected")) continue; if (t == "wifi") air = c; if (t == "ethernet") wire = c; }
                net->ic = wifi ? radio ? "wifi_1" : "wifi_off" : wire.isEmpty() ? "plug_disconnected" : "desktop"; net->setText(wifi ? "Wi-Fi" : TR("Sieć")); net->update();
                net->set(wifi ? radio : !wire.isEmpty(), wifi ? !radio ? onOff(false) : air.isEmpty() ? TR("Brak połączenia") : air : wire.isEmpty() ? TR("Brak połączenia") : wire);
            });
        });
    }
};

struct Card : QWidget {
    Card(const NoteInfo &n) {
        auto h = new QHBoxLayout(this); h->setContentsMargins(12, 10, 8, 10); h->setSpacing(10); auto ic = new QLabel; ic->setPixmap(n.icon.isNull() ? glyph("alert", fore()) : n.icon.pixmap(24, 24)); ic->setFixedSize(24, 24); ic->setAlignment(Qt::AlignCenter); h->addWidget(ic, 0, Qt::AlignTop);
        auto v = new QVBoxLayout; v->setSpacing(3); h->addLayout(v, 1); auto label = [&](const QString &s, bool bold, int a) { auto l = new QLabel(s); l->setTextFormat(Qt::PlainText); l->setWordWrap(true); l->setMinimumWidth(0); l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); QFont f = font(); f.setBold(bold); l->setFont(f); auto p = l->palette(); p.setColor(QPalette::WindowText, wash(a)); l->setPalette(p); v->addWidget(l); };
        label(n.title, true, 255); if (!n.body.isEmpty()) label(n.body, false, 210); label(n.time.date() == QDate::currentDate() ? n.time.toString("HH:mm") : QLocale().toString(n.time, QLocale::ShortFormat), false, 140);
        auto x = new Small("rw_dismiss", TR("Usuń"), 24); h->addWidget(x, 0, Qt::AlignTop); connect(x, &Button::clicked, this, [id = n.id] { QTimer::singleShot(0, qApp, [id] { notifyForget(id); }); });
    }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(wash(22)); p.drawRoundedRect(rect(), radius(), radius()); }
};
struct Notes : QWidget {
    QScrollArea *area = new QScrollArea; QLabel *none = new QLabel(TR("Brak nowych powiadomień")); Small *clear = new Small(nullptr, TR("Wyczyść wszystkie"));
    Notes() {
        auto v = new QVBoxLayout(this); v->setContentsMargins(16, 16, 16, 16); v->setSpacing(8); v->addWidget(none, 1); v->addWidget(area, 1); v->addWidget(clear, 0, Qt::AlignRight); none->setAlignment(Qt::AlignHCenter | Qt::AlignTop); none->setContentsMargins(0, 40, 0, 0);
        area->setWidgetResizable(true); area->setFrameShape(QFrame::NoFrame); area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); area->viewport()->setAutoFillBackground(false); connect(clear, &Button::clicked, this, [] { notifyForget(0); });
    }
    void reload() {
        auto l = notifyHistory(); none->setVisible(l.isEmpty()); area->setVisible(!l.isEmpty()); clear->setVisible(!l.isEmpty()); auto w = new QWidget; auto v = new QVBoxLayout(w); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(8);
        for (auto &n : l) v->addWidget(new Card(n)); v->addStretch(); const int y = area->verticalScrollBar()->value(); area->setWidget(w); w->setAutoFillBackground(false); area->verticalScrollBar()->setValue(y);
    }
};
int g_tab = 0;   // ostatnio otwarta zakładka

// zajmuje cały ekran, więc kliknięcie obok panelu go zamyka
struct SidePanel : QWidget {
    QWidget *body; QVariantAnimation anim; double open = 0; bool closing = false;
    SidePanel(QScreen *s) {
        setAttribute(Qt::WA_DeleteOnClose); resize(s->size());
        auto l = layer(this, s, LW::LayerOverlay, "side-panel", LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
        body = new QWidget(this); body->setPalette(QPalette(fore(), back())); body->setGeometry(width(), 0, kWidth, height()); fill();
        anim.setDuration(220); anim.setEasingCurve(QEasingCurve::OutCubic);
        connect(&anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { move_(v.toDouble()); });
        connect(&anim, &QVariantAnimation::finished, this, [this] { if (closing) close(); });
        setFocusPolicy(Qt::StrongFocus); show(); setFocus(); slide(1);
    }
    ~SidePanel() override { notifyWatch({}); }
    void fill() {
        body->setFont(Theme::get().font("sysmetrics", "msgboxfont")); auto v = new QVBoxLayout(body); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0); auto h = new QHBoxLayout; h->setSpacing(0); v->addLayout(h); auto st = new QStackedWidget; v->addWidget(st, 1);
        auto q = new Quick; auto n = new Notes; st->addWidget(q); st->addWidget(n); Tab *a = new Tab(TR("Szybkie ustawienia")), *b = new Tab(TR("Powiadomienia")); h->addWidget(a); h->addWidget(b);
        auto sel = [st](int i) { g_tab = i; st->setCurrentIndex(i); if (i) notifyHide(); }; connect(a, &Button::clicked, this, [sel] { sel(0); }); connect(b, &Button::clicked, this, [sel] { sel(1); });
        auto upd = [n, b] { n->reload(); int c = notifyHistory().size(); b->setText(TR("Powiadomienia") + (c ? QString(" (%1)").arg(c) : QString())); b->update(); }; upd(); notifyWatch(upd); (g_tab ? b : a)->setChecked(true); sel(g_tab);
        q->leave = [this](std::function<void()> f) { after = f; dismiss(); };
    }
    std::function<void()> after;   // po schowaniu panelu (zrzut ekranu ma go nie obejmować)
    void closeEvent(QCloseEvent *) override { if (after) QTimer::singleShot(120, qApp, after); }
    QRect strip() const { int w = qMin(kWidth, width()); return {width() - qRound(w * open), 0, w, height()}; }
    void move_(double v) { auto a = strip(); open = v; body->setGeometry(strip()); update((a | strip()).adjusted(-1, 0, 0, 0)); }
    void slide(double to) { if (!animationsOn()) { move_(to); if (closing) close(); return; } anim.stop(); anim.setStartValue(open); anim.setEndValue(to); anim.start(); }
    void dismiss() { if (!closing) { closing = true; slide(0); } }
    void resizeEvent(QResizeEvent *) override { body->setGeometry(strip()); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); auto r = strip(); p.fillRect(r, back()); QColor c = fore(); c.setAlpha(40); p.fillRect(QRect(r.x() - 1, 0, 1, r.height()), c);
    }
    void mousePressEvent(QMouseEvent *e) override { if (!strip().contains(e->pos())) dismiss(); }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) dismiss(); }
};
QPointer<SidePanel> g_panel;

struct Hint : QWidget {
    QVariantAnimation fade; QTimer hide_; double a = 0; bool over = false; QScreen *scr; QWidget *corner = nullptr;
    Hint(QScreen *s) : scr(s) {
        setFixedSize(kHint, kHint); auto l = layer(this, s, LW::LayerTop, "side-panel-hint", LW::Anchors(LW::AnchorTop | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);   // sam kąt, także nad paskiem zadań
        hide_.setSingleShot(true); hide_.setInterval(350); connect(&hide_, &QTimer::timeout, this, [this] { if (corner->underMouse()) hide_.start(); else hide(); });   // zasłania przycisk „Zamknij” zmaksymalizowanego okna, więc znika zaraz po zjechaniu
        fade.setDuration(140); connect(&fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { a = v.toDouble(); update(); });
    }
    void pop() { over = false; hide_.start(); if (isVisible()) return; a = animationsOn() ? 0 : 1; show(); if (animationsOn()) { fade.setStartValue(0.0); fade.setEndValue(1.0); fade.start(); } }
    void enterEvent(QEnterEvent *) override { over = true; hide_.stop(); update(); }
    void leaveEvent(QEvent *) override { over = false; hide_.start(); update(); }
    void activate() { hide_.stop(); over = false; hide(); if (!g_panel) g_panel = new SidePanel(scr); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) activate(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setOpacity(a); p.fillRect(rect(), over ? back().lighter(Theme::get().dark() ? 160 : 108) : back());
        QColor c = fore(); c.setAlpha(70); p.setPen(c); p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(fore(), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); QPointF m = QRectF(rect()).center(); p.drawPolyline(QPolygonF{m + QPointF(4, -9), m + QPointF(-5, 0), m + QPointF(4, 9)});
    }
};

// warstwa Top: pod oknami na pełnym ekranie (gry, filmy), więc róg tam nie przeszkadza
struct Corner : QWidget {
    Hint hint; QTimer dwell;
    Corner(QScreen *s) : hint(s) {
        hint.corner = this; setFixedSize(kCorner, kCorner); auto l = layer(this, s, LW::LayerTop, "side-panel-corner", LW::Anchors(LW::AnchorTop | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        dwell.setSingleShot(true); dwell.setInterval(120); connect(&dwell, &QTimer::timeout, this, [this] { if (!g_panel) hint.pop(); }); show();
    }
    void enterEvent(QEnterEvent *) override { dwell.start(); }
    void leaveEvent(QEvent *) override { dwell.stop(); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton && hint.isVisible()) hint.activate(); }   // kliknięcie bez ruszenia wskaźnika po pokazaniu kwadratu
};
QHash<QScreen *, Corner *> g_corners;
}

void applySidePanel() {
    static bool once = false;
    if (!once) {
        once = true; QObject::connect(qApp, &QGuiApplication::screenAdded, qApp, [] { applySidePanel(); });
        QObject::connect(qApp, &QGuiApplication::screenRemoved, qApp, [](QScreen *s) { delete g_corners.take(s); if (g_panel && g_panel->screen() == s) delete g_panel; });
    }
    if (!cfg().value("sidepanel/enabled", true).toBool()) { qDeleteAll(g_corners); g_corners.clear(); return; }
    for (auto s : qApp->screens()) if (!g_corners.contains(s) && !s->name().isEmpty()) g_corners[s] = new Corner(s);
}
