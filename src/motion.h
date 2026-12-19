// Wspólny ruch panelu bocznego i eksploratora w układzie Files. Wszystko wyłącza opcja „Animuj okna…” we Właściwościach ekranu.
#pragma once
#include <QAbstractScrollArea>
#include <QAnimationDriver>
#include <QApplication>
#include <QEasingCurve>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <cmath>
#include <functional>
#include "ros.h"

namespace motion {

inline QColor mix(const QColor &a, const QColor &b, double k) { return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * k, a.greenF() + (b.greenF() - a.greenF()) * k, a.blueF() + (b.blueF() - a.blueF()) * k, a.alphaF() + (b.alphaF() - a.alphaF()) * k); }

inline const QEasingCurve &metroCurve() { static const QEasingCurve c = [] { QEasingCurve e(QEasingCurve::BezierSpline); e.addCubicBezierSegment({.1, .9}, {.2, 1}, {1, 1}); return e; }(); return c; }
// Qt odlicza animacje co 16 ms, czyli najwyżej 60 klatek na sekundę; tu odstęp wynika z częstotliwości ekranu
struct Driver : QAnimationDriver {
    QTimer t; Driver() { t.setTimerType(Qt::PreciseTimer); connect(&t, &QTimer::timeout, this, [this] { advance(); }); }
    void start() override { double hz = 60; for (auto s : qApp->screens()) hz = qMax(hz, s->refreshRate()); QAnimationDriver::start(); t.start(qMax(4, int(1000 / hz))); }
    void stop() override { t.stop(); QAnimationDriver::stop(); }
};
struct Fade {   // wartość 0–1 płynnie dążąca do celu
    QWidget *w; QVariantAnimation a; double v = 0, goal = 0;
    Fade(QWidget *x, int ms) : w(x) { a.setDuration(ms); a.setEasingCurve(QEasingCurve::OutCubic); QObject::connect(&a, &QVariantAnimation::valueChanged, x, [this](const QVariant &n) { v = n.toDouble(); w->update(); }); }
    void to(double g) { if (g == goal) return; goal = g; a.stop(); if (!w->isVisible() || !animationsOn()) { v = g; w->update(); return; } a.setStartValue(v); a.setEndValue(g); a.start(); }
};
struct Fold : QWidget {   // płynne rozwijanie i zwijanie w pionie
    QWidget *in; double k, goal; QVariantAnimation a; std::function<void()> moved, done; int Top;
    Fold(QWidget *w, bool open, int top = 8, QWidget *parent = nullptr) : QWidget(parent), in(w), k(open), goal(open), Top(top) {
        w->setParent(this); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); a.setDuration(360); a.setEasingCurve(metroCurve()); apply();
        connect(&a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { k = v.toDouble(); apply(); if (moved) moved(); }); connect(&a, &QVariantAnimation::finished, this, [this] { end(); });
    }
    void end() { if (moved) QTimer::singleShot(40, this, [this] { moved(); }); if (done) done(); }
    int full() const { return Top + in->sizeHint().height(); }
    void apply() { const int h = qRound(full() * k); setFixedHeight(h); in->setGeometry(0, Top, width(), full() - Top); setVisible(h > 0); }
    void go(bool open) { a.stop(); goal = open; if (!animationsOn() || !parentWidget() || !parentWidget()->isVisible()) { k = open; apply(); end(); return; } a.setStartValue(k); a.setEndValue(open ? 1.0 : 0.0); a.start(); }
    void resizeEvent(QResizeEvent *) override { in->setGeometry(0, Top, width(), full() - Top); }
    bool event(QEvent *e) override { if ((e->type() == QEvent::LayoutRequest || e->type() == QEvent::FontChange || e->type() == QEvent::Show) && a.state() != QAbstractAnimation::Running) apply(); return QWidget::event(e); }
};
struct Glide : QObject {   // kółko myszy przewija płynnie, gładzik zostaje bez zmian
    QScrollBar *b; QVariantAnimation a; int goal = 0;
    Glide(QAbstractScrollArea *s) : QObject(s), b(s->verticalScrollBar()) { s->viewport()->installEventFilter(this); a.setDuration(260); a.setEasingCurve(QEasingCurve::OutCubic); connect(&a, &QVariantAnimation::valueChanged, b, [this](const QVariant &v) { b->setValue(v.toInt()); }); }
    bool eventFilter(QObject *, QEvent *e) override {
        if (e->type() != QEvent::Wheel || !animationsOn()) return false; auto w = static_cast<QWheelEvent *>(e); if (!w->pixelDelta().isNull() || !w->angleDelta().y() || b->maximum() <= 0) return false;
        if (a.state() != QAbstractAnimation::Running) goal = b->value(); goal = qBound(0, goal - w->angleDelta().y() * 90 / 120, b->maximum()); a.stop(); a.setStartValue(b->value()); a.setEndValue(goal); a.start(); e->accept(); return true;
    }
};

struct Live : QAbstractAnimation {   // płynne wartości do rysowania: w paintEvent pyta się o cel, a wynik sam do niego dochodzi
    QWidget *w; double tau; int last = 0; QHash<QString, std::pair<double, double>> v; std::function<void()> tick;
    explicit Live(QWidget *x, double ms = 45) : w(x), tau(ms) {}
    int duration() const override { return -1; }
    double operator()(const QString &k, double goal, double from = 0) {
        if (!animationsOn() || !w->isVisible()) { if (goal) v[k] = {goal, goal}; else v.remove(k); return goal; }
        auto i = v.find(k); if (i == v.end()) { if (goal == from) return goal; i = v.insert(k, {from, goal}); }
        i->second = goal; const double n = i->first; if (n != goal && state() != Running) { last = 0; start(); } return n;
    }
protected:
    void updateCurrentTime(int t) override {
        const int dt = t - last; last = t; if (dt <= 0) return; const double f = 1 - std::exp(-dt / tau); bool busy = false;
        for (auto i = v.begin(); i != v.end();) { auto &[n, g] = *i; if (n != g) { n += (g - n) * f; if (std::abs(g - n) < .008) n = g; else busy = true; } if (n == 0 && g == 0) i = v.erase(i); else ++i; }
        if (!busy) stop(); if (tick) tick(); else w->update();
    }
};
}
