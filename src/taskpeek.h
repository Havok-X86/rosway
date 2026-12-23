// Podgląd okien nad paskiem zadań, jak w Windows 10: po najechaniu na przycisk miniatury wszystkich jego okien, z tytułem i krzyżykiem.
// Klik przełącza do okna, środkowy przycisk zamyka. Obrazy daje labwc z łatką AtomDE (rosway-thumbnails-v1); bez niej widać ikony.
#pragma once
#include "motion.h"
#include "toplevels.h"

class TaskPeek : public QWidget {
    struct Win { QPointer<Toplevel> t; QPixmap pic; bool asked = false; };
    enum { Pad = 8, Title = 28, Wide = 224, Tall = 166, Row = 34 };
    QList<Win> wins; QPointer<QWidget> btn, next; int center = 0, pos = 0, hot = -1, round = 0, turn = 0; bool hotX = false, list = false, down = false, leaving = false; QRectF box, from, to; QTimer open, away, live; QVariantAnimation fade, slide; double k = 0;
    QList<Toplevel *> nextWins; int nextAt = 0; LayerShellQt::Window *ls = nullptr;
    static QColor ink(int a) { QColor c = qApp->palette().color(QPalette::WindowText); c.setAlpha(a); return c; }
    static double rad() { return Theme::get().flat() ? 8 : 0; }
    static int gap() { return Theme::get().flat() ? 6 : 0; }
    bool upright() const { return pos > 1; }   // pasek przy lewej albo prawej krawędzi: okna jedno pod drugim
    QSize panel() const { const int n = wins.size(); if (list) return {300, 2 * 4 + n * Row}; return upright() ? QSize(tile().width() + 8, n * tile().height() + 8) : QSize(n * tile().width() + 8, tile().height() + 8); }
    QSize tile() const { const int n = qMax(1, int(wins.size())); return upright() ? QSize(Wide, Tall) : QSize(qMin(int(Wide), (width() - 24) / n), Tall); }
    QRectF cell(int i) const { const QPointF o = box.topLeft() + QPointF(4, 4); if (list) return {o.x(), o.y() + i * Row, box.width() - 8, Row}; const QSize t = tile(); return QRectF(o + (upright() ? QPointF(0, i * t.height()) : QPointF(i * t.width(), 0)), t); }
    static QRectF cross(const QRectF &c, bool l) { return {c.right() - 30, c.top() + (l ? 3 : 0), 28, 28}; }
    void place(bool jump) {   // miejsce nad środkiem przycisku, w granicach ekranu
        list = upright() ? wins.size() * Tall + 24 > height() : (width() - 24) / qMax(1, int(wins.size())) < 130; const QSizeF s = panel(); const int g = gap(); QRectF r(QPointF(), s);
        if (upright()) { r.moveTop(qBound(4., center - s.height() / 2, qMax(4., height() - s.height() - 4))); r.moveLeft(pos == 2 ? g : width() - s.width() - g); } else { r.moveLeft(qBound(4., center - s.width() / 2, qMax(4., width() - s.width() - 4))); r.moveTop(pos == 1 ? g : height() - s.height() - g); }
        r = QRectF(r.toRect()); if (r == to && !jump) return; to = r; slide.stop(); if (jump || !animationsOn()) box = to; else { from = box; slide.setStartValue(0.); slide.setEndValue(1.); slide.start(); }
        if (windowHandle()) windowHandle()->setMask(QRegion(to.toRect().adjusted(-g, -g, g, g))); update();
    }
    void ask() {   // obrazy odświeżają się po kolei; zasłonięte i zminimalizowane też
        if (list || wins.isEmpty() || !isVisible()) return; turn = (turn + 1) % wins.size(); shoot(turn);
    }
    void shoot(int i) { auto &w = wins[i]; if (w.asked || !w.t) return; const double d = devicePixelRatioF(); w.asked = thumbAsk(w.t, 0x80000000u | uint32_t(round & 0x7ffff) << 12 | uint32_t(i & 0xfff), (area() * d * 4).toSize()); }   // większy obraz, wygładzany dopiero tutaj: kompozytor zmniejsza zbyt ostro
    QSizeF area() const { return QSizeF(tile().width() - 2 * Pad, Tall - Title - Pad); }
    void got(uint32_t s, const QImage &im) { const int i = s & 0xfff; if (int(s >> 12 & 0x7ffff) != (round & 0x7ffff) || i >= wins.size()) return; wins[i].asked = false; if (im.isNull()) return; const QSize z = (area() * devicePixelRatioF()).toSize(); wins[i].pic = QPixmap::fromImage(im.width() > z.width() || im.height() > z.height() ? im.scaled(z, Qt::KeepAspectRatio, Qt::SmoothTransformation) : im); wins[i].pic.setDevicePixelRatio(devicePixelRatioF()); update(cell(i).toAlignedRect()); }
    void load(const QList<Toplevel *> &l) { round++; QList<Win> n; for (auto t : l) { Win w{t}; for (auto &o : wins) if (o.t == t) w.pic = o.pic; n << w; } wins = n; hot = -1; hotX = false; if (!list) for (int i = 0; i < wins.size(); i++) shoot(i); }
    void begin() {
        if (!next || nextWins.isEmpty()) return; const bool was = isVisible() && !leaving; btn = next; center = nextAt; away.stop();
        if (!isVisible()) { box = to = {}; k = 0; if (auto s = btn->window()->screen()) { setScreen(s); resize(s->size()); } wins.clear(); for (auto t : nextWins) wins << Win{t}; show(); }
        leaving = false; load(nextWins); place(!was); live.start(); fade.stop(); if (!animationsOn()) { k = 1; update(); return; } fade.setDuration(140); fade.setStartValue(k); fade.setEndValue(1.); fade.start();
    }
    void point(const QPointF &p) { int h = -1; for (int i = 0; i < wins.size(); i++) if (cell(i).contains(p)) h = i; const bool x = h >= 0 && cross(cell(h), list).contains(p); if (h != hot || x != hotX) { hot = h; hotX = x; update(); } }
public:
    static bool on() { return cfg().value("taskbar/preview", true).toBool(); }
    TaskPeek() {
        setAttribute(Qt::WA_TranslucentBackground); setWindowTitle(TR("Podgląd okien")); setMouseTracking(true); winId(); ls = LayerShellQt::Window::get(windowHandle()); using L = LayerShellQt::Window; ls->setLayer(L::LayerTop); ls->setScope("taskpeek"); ls->setAnchors(L::Anchors(L::AnchorTop | L::AnchorBottom | L::AnchorLeft | L::AnchorRight)); ls->setExclusiveZone(0); ls->setKeyboardInteractivity(L::KeyboardInteractivityNone); windowHandle()->setMask(QRegion(0, 0, 1, 1));
        open.setSingleShot(true); away.setSingleShot(true); away.setInterval(260); live.setInterval(120); slide.setDuration(160); slide.setEasingCurve(QEasingCurve::OutCubic); fade.setEasingCurve(QEasingCurve::OutCubic);
        connect(&open, &QTimer::timeout, this, [this] { begin(); }); connect(&away, &QTimer::timeout, this, [this] { shut(); }); connect(&live, &QTimer::timeout, this, [this] { ask(); });
        connect(&fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { k = v.toDouble(); update(); }); connect(&fade, &QVariantAnimation::finished, this, [this] { if (leaving) gone(); });
        connect(&slide, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { const double t = v.toDouble(); auto m = [t](double a, double b) { return a + (b - a) * t; }; box = {m(from.x(), to.x()), m(from.y(), to.y()), m(from.width(), to.width()), m(from.height(), to.height())}; update(); });
        thumbPeek([this](uint32_t s, QImage im) { got(s, im); });
    }
    ~TaskPeek() override { thumbPeek({}); }
    bool shows(const QWidget *b) const { return isVisible() && !leaving && btn == b; }
    // wskaźnik nad przyciskiem; at: jego środek wzdłuż paska
    void enter(QWidget *b, const QList<Toplevel *> &l, int at, int edge, bool now = false) { if (!on() || l.isEmpty()) return leave(); next = b; nextWins = l; nextAt = at; pos = edge; away.stop(); if (now) { open.stop(); begin(); } else open.start(isVisible() && !leaving ? 60 : 400); }
    void leave() { open.stop(); if (isVisible() && !leaving) away.start(); }
    void shut() { open.stop(); away.stop(); if (!isVisible() || leaving) return; leaving = true; live.stop(); windowHandle()->setMask(QRegion(0, 0, 1, 1)); if (!animationsOn()) return gone(); fade.stop(); fade.setDuration(100); fade.setStartValue(k); fade.setEndValue(0.); fade.start(); }
    void gone() { leaving = false; hide(); wins.clear(); btn = nullptr; round++; }
    void sync(const QWidget *b, const QList<Toplevel *> &l) {   // okna przycisku się zmieniły
        if (next == b) nextWins = l; if (btn != b || !isVisible()) return; if (l.isEmpty()) return shut(); bool same = l.size() == wins.size(); for (int i = 0; same && i < l.size(); i++) same = wins[i].t == l[i]; if (!same) { load(l); place(false); } update();
    }
    void drop(const QWidget *b) { if (next == b) { open.stop(); next = nullptr; } if (btn == b) shut(); }
protected:
    void resizeEvent(QResizeEvent *) override { if (isVisible() && !wins.isEmpty()) place(true); }   // wysokość bez paska podaje dopiero kompozytor
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform); p.setOpacity(k); const double d = (1 - k) * 10; p.translate(pos == 2 ? -d : pos == 3 ? d : 0, pos == 0 ? d : pos == 1 ? -d : 0);
        p.setPen(QPen(ink(50), 1)); p.setBrush(palette().color(QPalette::Window)); p.drawRoundedRect(box.adjusted(.5, .5, -.5, -.5), rad(), rad()); p.setClipRect(box);
        for (int i = 0; i < wins.size(); i++) {
            auto &w = wins[i]; if (!w.t) continue; const QRectF c = cell(i); if (i == hot || w.t->active) { p.setPen(Qt::NoPen); p.setBrush(ink(i == hot ? 30 : 14)); p.drawRoundedRect(c, rad() / 2, rad() / 2); }
            const int h = list ? Row : Title; w.t->icon().paint(&p, QRect(int(c.x()) + Pad, int(c.y()) + (h - 16) / 2, 16, 16)); const bool x = i == hot; const QRectF t(c.x() + Pad + 22, c.y(), c.width() - Pad - 22 - (x ? 32 : 6), h); p.setPen(ink(235)); p.drawText(t, Qt::AlignVCenter | Qt::TextSingleLine, p.fontMetrics().elidedText(w.t->title.simplified(), Qt::ElideRight, int(t.width())));
            if (x) { const QRectF q = cross(c, list); if (hotX) { p.setPen(Qt::NoPen); p.setBrush(QColor(0xe8, 0x11, 0x23)); p.drawRoundedRect(q, rad() / 2, rad() / 2); } p.setPen(QPen(hotX ? QColor(Qt::white) : ink(220), 1.2)); const QPointF o = q.center(); p.drawLine(o + QPointF(-4, -4), o + QPointF(4, 4)); p.drawLine(o + QPointF(-4, 4), o + QPointF(4, -4)); }
            if (list) continue; const QRectF a(c.x() + Pad, c.y() + Title, c.width() - 2 * Pad, c.height() - Title - Pad);
            if (w.pic.isNull()) { w.t->icon().paint(&p, QRect(int(a.center().x()) - 24, int(a.center().y()) - 24, 48, 48)); continue; }
            QSizeF s = w.pic.deviceIndependentSize(); if (s.width() > a.width() || s.height() > a.height()) s.scale(a.size(), Qt::KeepAspectRatio); p.drawPixmap(QRectF(a.center() - QPointF(s.width(), s.height()) / 2, s), w.pic, w.pic.rect());
        }
    }
    void enterEvent(QEnterEvent *e) override { away.stop(); open.stop(); point(e->position()); }
    void leaveEvent(QEvent *) override { hot = -1; hotX = down = false; update(); leave(); }
    void mouseMoveEvent(QMouseEvent *e) override { away.stop(); point(e->position()); }
    void mousePressEvent(QMouseEvent *e) override { point(e->position()); down = hot >= 0; }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const int was = hot; const bool x = hotX; point(e->position()); if (!down || hot < 0 || hot != was) { down = false; return; } down = false; Toplevel *t = wins[hot].t; if (!t) return;
        if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && x && hotX)) t->close(); else if (e->button() == Qt::LeftButton && !x) { t->raise(); shut(); }
    }
};
