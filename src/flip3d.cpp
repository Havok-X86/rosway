// Alt+Tab w stylu Flip 3D (Aero z Windows 7): żywe obrazy okien ustawione w perspektywie jedno za drugim.
// Obrazy okien, także zminimalizowanych, daje labwc z łatką RosWay (protokół rosway-thumbnails-v1). Bez niej zostaje Alt+Tab z ReactOS.
// Tab, strzałki i kółko przewijają stos, puszczenie Alt albo kliknięcie otwiera okno, Esc anuluje.
#include "toplevels.h"
#include "rosway-thumbnails-v1-client-protocol.h"
#include <LayerShellQt/Window>
#include <sys/mman.h>
#include <unistd.h>
#include <cmath>
#include <QElapsedTimer>
#include <thread>
using namespace ros;
using LW = LayerShellQt::Window;

namespace {
rosway_thumbnails_v1 *g_thumbs = nullptr;
std::function<void(uint32_t, QImage)> g_got, g_peek;
void give(uint32_t n, const QImage &im) { auto &f = n & 0x80000000u ? g_peek : g_got; if (f) f(n, im); }

WindowMove g_move; std::function<void()> g_moved;
void onThumb(void *, rosway_thumbnails_v1 *, uint32_t serial, int32_t fd, uint32_t w, uint32_t h, uint32_t stride) {
    QImage im; size_t n = size_t(stride) * h;
    if (void *d = mmap(nullptr, n, PROT_READ, MAP_SHARED, fd, 0); d != MAP_FAILED) { im = QImage(static_cast<uchar *>(d), w, h, stride, QImage::Format_ARGB32_Premultiplied).copy(); munmap(d, n); }
    close(fd); if (qEnvironmentVariableIsSet("ROSWAY_TEST_HOLD_ALT")) fprintf(stderr, "obraz %u: %dx%d, narozniki %08x srodek %08x, t=%lld\n", serial & 0xfff, w, h, im.isNull() ? 0 : im.pixel(2, 2), im.isNull() ? 0 : im.pixel(w / 2, h / 2), QDateTime::currentMSecsSinceEpoch() % 100000);
    give(serial, im);
}
void onFailed(void *, rosway_thumbnails_v1 *, uint32_t serial) { give(serial, QImage()); }
const rosway_thumbnails_v1_listener kThumbs = {onThumb, onFailed, [](void *, rosway_thumbnails_v1 *, uint32_t on, uint32_t fixed, uint32_t corner, uint32_t pid) { g_move = {on != 0, fixed != 0, corner != 0, true, on ? int(pid) : g_move.pid}; if (g_moved) g_moved(); }};
void onGlobal(void *, wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
    if (!strcmp(iface, rosway_thumbnails_v1_interface.name)) g_thumbs = static_cast<rosway_thumbnails_v1 *>(wl_registry_bind(r, name, &rosway_thumbnails_v1_interface, qMin(v, 2u)));
}
const wl_registry_listener kReg = {onGlobal, [](void *, wl_registry *, uint32_t) {}};
wl_display *display() { auto a = qApp->nativeInterface<QNativeInterface::QWaylandApplication>(); return a ? a->display() : nullptr; }

class Flip3D : public QWidget {
public:
    struct Win { QPointer<Toplevel> t; QImage img; QSize size; bool asked = false, done = false, desk = false; };   // size: prawdziwy rozmiar okna
    QList<Win> wins; QWidget *desk; QImage back; LW *ls; QTimer poll, live; QElapsedTimer clock, shown; qint64 last = 0;
    double pos = 0, target = 0, open = 0; bool closing = false, go = false, focused = false, ready = false; int round = 0, liveAt = 0;
    QList<std::pair<int, QPolygonF>> hits;   // od najbliższego okna

    Flip3D() {
        setAttribute(Qt::WA_TranslucentBackground); setWindowTitle("Flip 3D"); winId(); ls = LW::get(windowHandle()); ls->setLayer(LW::LayerOverlay); ls->setScope("flip3d");
        ls->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); ls->setExclusiveZone(0);   // pasek zadań zostaje widoczny, jak w Windows 7
        ls->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
        poll.setInterval(15); connect(&poll, &QTimer::timeout, this, [this] { check(); });
        live.setInterval(70); connect(&live, &QTimer::timeout, this, [this] { if (!ready || closing || wins.isEmpty()) return; liveAt = (liveAt + 1) % wins.size(); ask(liveAt); });   // obrazy odświeżają się po kolei
    }
    int front() const { int n = wins.size(); return n ? ((int(std::lround(target)) % n) + n) % n : -1; }
    void ask(int i) {
        auto &w = wins[i]; if (w.desk) { w.done = true; return; } if (w.asked || !w.t) return; w.asked = true; QSize s = w.size.isEmpty() ? QSize(4096, 4096) : (QSizeF(w.size) * 0.6).toSize().expandedTo(QSize(200, 200));   // pierwszy obraz pełny, bo z niego wynika rozmiar okna
        rosway_thumbnails_v1_capture(g_thumbs, wl_proxy_get_id(reinterpret_cast<wl_proxy *>(w.t->object())), uint32_t(round << 12 | i), s.width(), s.height()); wl_display_flush(display());
    }
    void start(bool backward, const QList<Toplevel *> &l, QWidget *desktop) {
        desk = desktop; wins.clear(); for (auto t : l) wins << Win{t}; round = (round + 1) & 0xfffff;
        pos = open = 0; target = wins.size() > 1 ? (backward ? -1 : 1) : 0; closing = go = focused = ready = false; hits.clear();
        g_got = [this](uint32_t s, QImage im) { int i = s & 0xfff; if (int(s >> 12) != round || i >= wins.size()) return; auto &w = wins[i]; w.asked = false; w.done = true; if (!im.isNull()) { bool first = w.size.isEmpty(); if (first) w.size = im.size(); w.img = im; if (first) ask(i); } if (!ready && std::all_of(wins.begin(), wins.end(), [](const Win &x) { return x.done; })) begin(); update(); };
        back = desk->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied); back.setDevicePixelRatio(1); if (!wins.isEmpty()) { Win w; w.desk = w.done = true; w.img = back; w.size = back.size(); wins << w; target = backward ? -1 : 1; }   // ostatni w stosie: pulpit
        for (int i = 0; i < wins.size(); i++) ask(i);
        shown.start(); clock.start(); last = 0; show(); poll.start(); live.start();
        QTimer::singleShot(150, this, [this, r = round] { if (r == round && isVisible()) begin(); });   // okno bez obrazu nie wstrzymuje reszty
    }
    void begin() { if (ready) return; ready = true; last = clock.elapsed(); update(); }
    void step(int d) { if (!closing && wins.size() > 1) { target += d; update(); } }
    void check() {
        if (closing) return; if (isActiveWindow()) focused = true;
        static bool keep = qEnvironmentVariableIsSet("ROSWAY_TEST_HOLD_ALT"); if (keep) return;   // testy: klawiatura wirtualna nie trzyma Alt; zamyka Enter
        if ((focused || shown.elapsed() > 400) && !(QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier)) finish(true);
    }
    void finish(bool g) {
        if (closing) return; closing = true; go = g; poll.stop(); live.stop();
        if (!animationsOn() || open < 0.5) return end();   // szybkie Alt+Tab przełącza od razu
        pos = target; last = clock.elapsed(); update();
    }
    void end() {
        int f = front(); QPointer<Toplevel> t = go && f >= 0 ? wins[f].t : nullptr; bool toDesk = go && f >= 0 && wins[f].desk && std::any_of(wins.begin(), wins.end(), [](const Win &w) { return w.t && !w.t->minimized; }); hide(); round = (round + 1) & 0xfffff; wins.clear(); back = QImage(); hits.clear();
        if (t) t->raise(); else if (toDesk) QProcess::startDetached("rosway", {"desktop"});
    }
    // Czworokąt okna na głębokości d (0 = najbliżej). Kamera dopasowana do zrzutu Windows 7 (1920×1080): lewe krawędzie okien w jednej linii
    // i bliżej patrzącego, widok trochę z góry, stos odchodzi w lewo, w górę i w głąb. Jednostka: wysokość ekranu. o = 0: okno płasko na środku.
    QPolygonF quad(double d, QSizeF s, double o) const {
        const double yaw = -0.258, pitch = 0.112, roll = -0.016; double W = width(), H = height(), n = wins.size() - 1, k = d > 0 && n > 7 ? 7 / n : 1, i = d * k;
        const double ax = -0.0955 - 0.687 * i, ay = 0.0965 - 0.233 * i, az = 0.986 + 0.558 * i; QPolygonF q;
        for (auto c : {QPointF(0, -.5), QPointF(1, -.5), QPointF(1, .5), QPointF(0, .5)}) {
            double u = c.x() * s.width() / H, v = c.y() * s.height() / H, x = u * std::cos(yaw), z = -u * std::sin(yaw);
            double y = v * std::cos(pitch) - z * std::sin(pitch); z = v * std::sin(pitch) + z * std::cos(pitch);
            double xr = x * std::cos(roll) - y * std::sin(roll), yr = x * std::sin(roll) + y * std::cos(roll), m = 1 / qMax(0.2, 1 + az + z);
            QPointF flat(W / 2 + (c.x() - .5) * s.width(), H / 2 + c.y() * s.height()), deep(W / 2 + (ax + xr) * m * H, H / 2 + (ay + yr) * m * H); q << flat + (deep - flat) * o;
        }
        return q;
    }
    void tick() {
        qint64 now = clock.elapsed(); double dt = qBound(0.0, (now - last) / 1000.0, 0.05); last = now;
        if (!animationsOn()) { pos = target; open = 1; return; }
        pos += (target - pos) * (1 - std::exp(-dt * 13)); if (std::abs(target - pos) < 0.002) pos = target;
        open = qBound(0.0, open + (closing ? -dt / 0.14 : dt / 0.24), 1.0);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter w(this); w.setCompositionMode(QPainter::CompositionMode_Source); if (!ready) { w.fillRect(rect(), Qt::transparent); return; }
        QElapsedTimer cost; cost.start(); tick(); if (closing && open <= 0) { w.fillRect(rect(), Qt::transparent); QTimer::singleShot(0, this, [this] { if (closing && isVisible()) end(); }); return; }
        double o = 1 - std::pow(1 - open, 3), dpr = devicePixelRatioF(); int n = wins.size();
        struct Item { double d, alpha; int i; }; QList<Item> items;
        for (int i = 0; i < n; i++) {
            double d = std::fmod(i - pos, n); if (d < 0) d += n;
            if (d > n - 1 + 1e-6) { double out = n - d; items << Item{d, 1 - out, i} << Item{-out, 1 - out, i}; }   // odlatuje do przodu i wraca na koniec stosu
            else items << Item{d, 1, i};
        }
        std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.d > b.d; });
        struct Draw { QPolygonF q; const QImage *im; double alpha; }; QList<Draw> draws; hits.clear(); static QImage none;
        if (none.isNull()) { none = QImage(480, 320, QImage::Format_ARGB32_Premultiplied); none.fill(palette().color(QPalette::Window)); }
        for (auto &it : items) {
            auto &win = wins[it.i]; if (!win.t && !win.desk) continue; const QImage &im = win.img.isNull() ? none : win.img;
            double al = it.alpha; if (closing) al *= it.i == front() ? 1 : o; else if (it.i != 0) al *= o;
            QPolygonF q = quad(it.d, QSizeF(win.size.isEmpty() ? im.size() : win.size) / dpr, o); hits.prepend({it.i, q}); draws << Draw{q, &im, al};
        }
        QSize px = (QSizeF(size()) * dpr).toSize(); QImage fr(px, QImage::Format_ARGB32_Premultiplied); fr.fill(Qt::transparent); uchar *bits = fr.bits(); qsizetype bpl = fr.bytesPerLine();
        const QImage &bg = back;
        int bands = qBound(1, int(std::thread::hardware_concurrency()) - 1, 12); std::vector<std::thread> th;   // obrót liczy procesor: pasami, na wszystkich rdzeniach
        for (int b = 0; b < bands; b++) th.emplace_back([&, b] {
            int y0 = px.height() * b / bands, y1 = px.height() * (b + 1) / bands; QImage part(bits + y0 * bpl, px.width(), y1 - y0, bpl, QImage::Format_ARGB32_Premultiplied);
            QPainter p(&part); p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing); QTransform base = QTransform::fromScale(dpr, dpr) * QTransform::fromTranslate(0, -y0);
            p.setOpacity(o); if (bg.size() == px) p.drawImage(0, -y0, bg); else p.drawImage(QRectF(0, -y0, px.width(), px.height()), bg);
            for (auto &d : draws) {
                QRectF br = base.mapRect(d.q.boundingRect()); if (br.bottom() < 0 || br.top() > y1 - y0 || d.alpha <= 0) continue; QSizeF s = d.im->size(); QTransform t;
                if (!QTransform::quadToQuad(QPolygonF({QPointF(0, 0), QPointF(s.width(), 0), QPointF(s.width(), s.height()), QPointF(0, s.height())}), d.q, t)) continue;
                p.setTransform(t * base); p.setOpacity(d.alpha); p.drawImage(0, 0, *d.im);
            }
        });
        for (auto &t : th) t.join();
        fr.setDevicePixelRatio(dpr); w.drawImage(0, 0, fr); w.setCompositionMode(QPainter::CompositionMode_SourceOver);
        static bool test = qEnvironmentVariableIsSet("ROSWAY_TEST_HOLD_ALT"); if (test) fprintf(stderr, "flip3d %.1f ms\n", cost.nsecsElapsed() / 1e6);
        if (pos != target || (closing ? open > 0 : open < 1)) update();
    }
    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) {
        case Qt::Key_Tab: step(e->modifiers() & Qt::ShiftModifier ? -1 : 1); break; case Qt::Key_Backtab: case Qt::Key_Left: case Qt::Key_Up: step(-1); break;
        case Qt::Key_Right: case Qt::Key_Down: step(1); break;
        case Qt::Key_Escape: finish(false); break; case Qt::Key_Return: case Qt::Key_Enter: finish(true); break;
        }
    }
    void wheelEvent(QWheelEvent *e) override { if (int d = e->angleDelta().y()) step(d < 0 ? 1 : -1); }
    void mousePressEvent(QMouseEvent *e) override {
        if (closing) return; int n = wins.size();
        for (auto &[i, q] : hits) if (q.containsPoint(e->position(), Qt::OddEvenFill)) { int d = ((i - front()) % n + n) % n; target += d; finish(true); return; }
        finish(false);
    }
};
}

bool flip3dSupported() {
    static bool done = false; if (!done && display()) { done = true; auto r = wl_display_get_registry(display()); wl_registry_add_listener(r, &kReg, nullptr); wl_display_roundtrip(display()); if (g_thumbs) rosway_thumbnails_v1_add_listener(g_thumbs, &kThumbs, nullptr); }
    return g_thumbs;
}
WindowMove windowMove() { return g_move; }
void windowMoved(std::function<void()> f) { flip3dSupported(); g_moved = f; }
void thumbPeek(std::function<void(uint32_t, QImage)> f) { g_peek = f; }
void thumbSink(std::function<void(uint32_t, QImage)> f) { g_got = f; }
bool thumbAsk(Toplevel *t, uint32_t n, QSize z) { if (!flip3dSupported()) return false; rosway_thumbnails_v1_capture(g_thumbs, wl_proxy_get_id(reinterpret_cast<wl_proxy *>(t->object())), n, z.width(), z.height()); wl_display_flush(display()); return true; }
bool flip3d(bool back, std::function<QList<Toplevel *>()> source, QWidget *desktop) {
    static Flip3D *f = nullptr; if (f && f->isVisible()) { f->step(back ? -1 : 1); return true; }
    if (!cfg().value("effects/flip3d", false).toBool() || !flip3dSupported() || !vulkan()) return false;
    auto l = source(); if (l.isEmpty()) return true; if (!f) f = new Flip3D; f->start(back, l, desktop); return true;
}

// rosway flip3d-test: pokazuje Flip 3D na chwilę w działającej sesji (z ROSWAY_TEST_HOLD_ALT) i kończy się sam
int flip3dTestMain() {
    auto tops = new Toplevels; auto desk = new QWidget; desk->resize(qApp->primaryScreen()->size() - QSize(0, 30)); desk->setStyleSheet("background:#203040");
    auto src = [tops] { QList<Toplevel *> l; for (auto t : tops->list) if (!t->child) l << t; std::stable_sort(l.begin(), l.end(), [](auto a, auto b) { return a->active > b->active; }); return l; };
    QTimer::singleShot(400, [=] { if (!flip3dSupported()) { puts("brak obslugi"); qApp->exit(1); return; } for (auto t : src()) fprintf(stderr, "okno %s%s\n", qPrintable(t->appId), t->minimized ? " (min)" : ""); flip3d(false, src, desk); });
    QTimer::singleShot(2000, [=] { flip3d(false, src, desk); }); QTimer::singleShot(3400, [] { QCoreApplication::exit(0); }); return qApp->exec();
}
