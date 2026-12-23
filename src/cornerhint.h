// Róg ekranu i przycisk, który się w nim pokazuje: prawy otwiera panel boczny (sidepanel.cpp), lewy podgląd pulpitów (desks.cpp).
#pragma once
#include <LayerShellQt/Window>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QWindow>
#include "motion.h"
#include "toplevels.h"

namespace edge {
using LW = LayerShellQt::Window;
const int kCorner = 2, kHint = 56, kBelow = 48;

inline LW *layer(QWidget *w, QScreen *s, LW::Layer l, const char *scope, LW::Anchors a) {
    w->setAttribute(Qt::WA_TranslucentBackground); w->setWindowFlag(Qt::FramelessWindowHint); w->winId(); w->windowHandle()->setScreen(s);
    auto x = LW::get(w->windowHandle()); x->setLayer(l); x->setScope(scope); x->setAnchors(a); return x;
}
// kolory z motywu RosWay
inline QColor back() { auto &t = ros::Theme::get(); return t.flat() ? t.palette().color(QPalette::Window) : t.palette().color(QPalette::Highlight); }
inline QColor fore() { auto &t = ros::Theme::get(); return t.flat() ? t.palette().color(QPalette::WindowText) : t.palette().color(QPalette::HighlightedText); }

struct Hint : QWidget {
    motion::Fade seen{this, 180}, hot{this, 160}; QTimer hide_; QScreen *scr; bool left; LW *ls; std::function<void()> closed, open;
    Hint(QScreen *s, bool l) : scr(s), left(l) {
        setFixedSize(kHint, kHint); ls = layer(this, s, LW::LayerTop, left ? "desks-hint" : "side-panel-hint", LW::Anchors(LW::AnchorTop | (left ? LW::AnchorLeft : LW::AnchorRight)));
        ls->setExclusiveZone(-1); ls->setKeyboardInteractivity(LW::KeyboardInteractivityNone); ls->setMargins({0, kBelow, 0, 0});   // pod belką tytułu, żeby nie zasłaniać przycisków zmaksymalizowanego okna
        hide_.setSingleShot(true); hide_.setInterval(1300); connect(&hide_, &QTimer::timeout, this, [this] { gone(); });
        connect(&seen.a, &QVariantAnimation::finished, this, [this] { if (seen.goal == 0) shut(); });
    }
    void shut() { hide(); if (closed) closed(); }
    void pop() {
        if (left) { const QRect b = barRegion(scr).boundingRect(); const bool side = b.height() > b.width() && b.x() == 0, top = b.width() > b.height() && b.y() == 0; ls->setMargins({side ? b.width() : 0, qMax(kBelow, top ? b.height() : 0), 0, 0}); }   // obok przycisku Start, nie na nim
        hide_.start(); show(); seen.to(1);
    }
    void gone() { seen.to(0); if (!animationsOn()) shut(); }
    void enterEvent(QEnterEvent *) override { hide_.stop(); seen.to(1); hot.to(1); }
    void leaveEvent(QEvent *) override { hide_.start(); hot.to(0); }
    void activate() { hide_.stop(); seen.to(0); hot.to(0); shut(); if (open) open(); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) activate(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setOpacity(seen.v); p.translate((left ? -1 : 1) * kHint * .4 * (1 - seen.v), 0); const QColor bg = motion::mix(back(), fore(), .16 * hot.v); p.fillRect(rect(), bg); QColor rim = fore(); rim.setAlpha(70); p.setPen(rim); p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(fore(), left ? 2 : 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); const QPointF m = QRectF(rect()).center();
        if (!left) { p.drawPolyline(QPolygonF{m + QPointF(4, -9), m + QPointF(-5, 0), m + QPointF(4, 9)}); return; }
        p.drawRect(QRectF(m.x() - 7, m.y() - 10, 19, 13)); p.setBrush(bg); p.drawRect(QRectF(m.x() - 12, m.y() - 4, 19, 13));   // dwa pulpity, jeden za drugim
    }
};

// warstwa Top: pod oknami na pełnym ekranie (gry, filmy), więc róg tam nie przeszkadza
struct Corner : QWidget {
    Hint hint; QTimer dwell; QElapsedTimer armed; std::function<bool()> busy, ignore;   // po dotknięciu rogu powierzchnia znika, więc kliknięcie trafia w okno pod nią; wraca, gdy zniknie przycisk
    Corner(QScreen *s, bool left, std::function<void()> open, std::function<bool()> busy_, std::function<bool()> ignore_ = {}) : hint(s, left), busy(busy_), ignore(ignore_) {
        hint.open = open; hint.closed = [this] { arm(); }; setFixedSize(kCorner, kCorner); auto l = layer(this, s, LW::LayerTop, left ? "desks-corner" : "side-panel-corner", LW::Anchors(LW::AnchorTop | (left ? LW::AnchorLeft : LW::AnchorRight)));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        dwell.setSingleShot(true); dwell.setInterval(120); connect(&dwell, &QTimer::timeout, this, [this] { if (busy()) arm(); else hint.pop(); }); show();
    }
    void arm() { armed.start(); show(); }
    void enterEvent(QEnterEvent *) override {
        if (ignore && ignore()) return;
        const bool still = armed.isValid() && armed.elapsed() < 250; hide();   // wskaźnik cały czas stoi w rogu: bez ponownego pokazywania
        if (still) QTimer::singleShot(1500, this, [this] { arm(); }); else dwell.start();
    }
};
}
