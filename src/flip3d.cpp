// Alt+Tab w stylu Flip 3D (Aero z Windows 7): żywe obrazy okien ustawione w perspektywie jedno za drugim.
// Obrazy okien, także zminimalizowanych, daje labwc z łatką RosWay (protokół rosway-thumbnails-v1). Bez niej zostaje Alt+Tab z ReactOS.
// Tab, strzałki i kółko przewijają stos, puszczenie Alt albo kliknięcie otwiera okno, Esc anuluje.
#include "toplevels.h"
#include "rosway-thumbnails-v1-client-protocol.h"
#include <LayerShellQt/Window>
#include <sys/mman.h>
#include <unistd.h>
#include <cmath>
#include <thread>
using namespace ros;
using LW = LayerShellQt::Window;

namespace {
rosway_thumbnails_v1 *g_thumbs = nullptr;
std::function<void(uint32_t, QImage)> g_got;

void onThumb(void *, rosway_thumbnails_v1 *, uint32_t serial, int32_t fd, uint32_t w, uint32_t h, uint32_t stride) {
    QImage im; size_t n = size_t(stride) * h;
    if (void *d = mmap(nullptr, n, PROT_READ, MAP_SHARED, fd, 0); d != MAP_FAILED) { im = QImage(static_cast<uchar *>(d), w, h, stride, QImage::Format_ARGB32_Premultiplied).copy(); munmap(d, n); }
    close(fd); if (g_got) g_got(serial, im);
}
void onFailed(void *, rosway_thumbnails_v1 *, uint32_t serial) { if (g_got) g_got(serial, QImage()); }
const rosway_thumbnails_v1_listener kThumbs = {onThumb, onFailed};
void onGlobal(void *, wl_registry *r, uint32_t name, const char *iface, uint32_t) {
    if (!strcmp(iface, rosway_thumbnails_v1_interface.name)) g_thumbs = static_cast<rosway_thumbnails_v1 *>(wl_registry_bind(r, name, &rosway_thumbnails_v1_interface, 1));
}
const wl_registry_listener kReg = {onGlobal, [](void *, wl_registry *, uint32_t) {}};
wl_display *display() { auto a = qApp->nativeInterface<QNativeInterface::QWaylandApplication>(); return a ? a->display() : nullptr; }

class Flip3D : public QWidget {
public:
    struct Win { QPointer<Toplevel> t; QImage img; bool asked = false, done = false; };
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
        auto &w = wins[i]; if (w.asked || !w.t) return; w.asked = true; QSize s = (desk->size() * desk->devicePixelRatioF() * 0.62).expandedTo(QSize(320, 200));
        rosway_thumbnails_v1_capture(g_thumbs, wl_proxy_get_id(reinterpret_cast<wl_proxy *>(w.t->object())), uint32_t(round << 12 | i), s.width(), s.height()); wl_display_flush(display());
    }
    void start(bool backward, const QList<Toplevel *> &l, QWidget *desktop) {
        desk = desktop; wins.clear(); for (auto t : l) wins << Win{t}; round = (round + 1) & 0xfffff;
        pos = open = 0; target = wins.size() > 1 ? (backward ? -1 : 1) : 0; closing = go = focused = ready = false; hits.clear();
        g_got = [this](uint32_t s, QImage im) { int i = s & 0xfff; if (int(s >> 12) != round || i >= wins.size()) return; auto &w = wins[i]; w.asked = false; w.done = true; if (!im.isNull()) w.img = im; if (!ready && std::all_of(wins.begin(), wins.end(), [](const Win &x) { return x.done; })) begin(); update(); };
        for (int i = 0; i < wins.size(); i++) ask(i);
        back = desk->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied); { QPainter p(&back); p.fillRect(back.rect(), QColor(0, 0, 0, 90)); p.end(); back.setDevicePixelRatio(1); }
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
        int f = front(); QPointer<Toplevel> t = go && f >= 0 ? wins[f].t : nullptr; hide(); round = (round + 1) & 0xfffff; wins.clear(); back = QImage(); hits.clear();
        if (t) t->raise();
    }
    // czworokąt okna na głębokości d (0 = najbliżej); obrót wokół osi pionowej, prawa krawędź bliżej patrzącego
    QPolygonF quad(double d, QSizeF s, double o) const {
        double W = width(), H = height(), f = 1.5 * W, a = 0.62 * o, n = qMax<int>(wins.size() - 1, 1), k = n > 7 ? 7 / n : 1;   // dużo okien: gęściej
        double z = d * k, cx = o * (0.17 * W - z * 0.125 * W), cy = o * (0.10 * H - z * 0.085 * H), cz = o * z * 0.17 * W; QPolygonF q;
        for (auto c : {QPointF(-.5, -.5), QPointF(.5, -.5), QPointF(.5, .5), QPointF(-.5, .5)}) {
            double u = c.x() * s.width(), v = c.y() * s.height(), m = f / (f + cz - u * std::sin(a)); q << QPointF(W / 2 + (cx + u * std::cos(a)) * m, H / 2 + (cy + v) * m);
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
            auto &win = wins[it.i]; if (!win.t) continue; const QImage &im = win.img.isNull() ? none : win.img;
            double al = it.alpha; if (closing) al *= it.i == front() ? 1 : o; else if (it.i != 0) al *= o;
            QPolygonF q = quad(it.d, QSizeF(im.size()) / dpr, o); hits.prepend({it.i, q}); draws << Draw{q, &im, al};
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
        if (int f = front(); f >= 0 && wins[f].t) {   // ikona i tytuł wybranego okna
            QFont ft = font(); ft.setPixelSize(17); w.setFont(ft); w.setOpacity(o); QString s = w.fontMetrics().elidedText(wins[f].t->title, Qt::ElideRight, width() / 2); int tw = w.fontMetrics().horizontalAdvance(s) + 32, x = (width() - tw) / 2, y = height() - 44;
            w.setRenderHint(QPainter::Antialiasing); w.setPen(Qt::NoPen); w.setBrush(QColor(0, 0, 0, 130)); w.drawRoundedRect(x - 12, y - 6, tw + 24, 36, 5, 5);
            wins[f].t->icon().paint(&w, QRect(x, y, 24, 24)); w.setPen(Qt::white); w.drawText(QRect(x + 32, y, tw, 24), Qt::AlignVCenter | Qt::AlignLeft, s);
        }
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
bool flip3d(bool back, std::function<QList<Toplevel *>()> source, QWidget *desktop) {
    static Flip3D *f = nullptr; if (f && f->isVisible()) { f->step(back ? -1 : 1); return true; }
    if (!cfg().value("effects/flip3d", false).toBool() || !flip3dSupported()) return false;
    auto l = source(); if (l.isEmpty()) return true; if (!f) f = new Flip3D; f->start(back, l, desktop); return true;
}
