// Panel boczny na wzór paska funkcji (charms) z Windows 8: wskaźnik w prawym górnym rogu pokazuje kwadrat, kliknięcie kwadratu wysuwa panel.
// Panel jest na razie pusty; treść dojdzie jako zwykłe widżety w SidePanel::body.
#include <QVariantAnimation>
#include "ros.h"
#include <LayerShellQt/Window>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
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

// zajmuje cały ekran, więc kliknięcie obok panelu go zamyka
struct SidePanel : QWidget {
    QWidget *body; QVariantAnimation anim; double open = 0; bool closing = false;
    SidePanel(QScreen *s) {
        setAttribute(Qt::WA_DeleteOnClose); resize(s->size());
        auto l = layer(this, s, LW::LayerOverlay, "side-panel", LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
        body = new QWidget(this); body->setPalette(QPalette(fore(), back())); body->setGeometry(width(), 0, kWidth, height());
        anim.setDuration(220); anim.setEasingCurve(QEasingCurve::OutCubic);
        connect(&anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { move_(v.toDouble()); });
        connect(&anim, &QVariantAnimation::finished, this, [this] { if (closing) close(); });
        show(); slide(1);
    }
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
