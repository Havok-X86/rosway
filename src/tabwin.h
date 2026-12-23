// Okno z kartami w belce: ramka z motywu labwc, przyciski okna i pasek kart. Wspólne dla Eksploratora w układzie Files (files.h) i Terminala (terminal.cpp).
#pragma once
#include "motion.h"
#include <QAbstractButton>
#include <QPainterPath>
#include <QPixmapCache>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTabBar>
#include <QVBoxLayout>
#include <QWindow>
#include <qdrawutil.h>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandshellsurface_p.h>
#include <QtWaylandClient/private/qwaylandwindow_p.h>

namespace files {
using namespace ros; using namespace motion;
inline QColor ink(int a = 255) { QColor c = qApp->palette().color(QPalette::WindowText); c.setAlpha(a); return c; }
inline QColor accent() { return qApp->palette().color(QPalette::Highlight); }
inline QColor card() { return qApp->palette().color(QPalette::Base); }
inline int radius() { return Theme::get().flat() ? 8 : 0; }
inline QPixmap sign(const QString &n, const QColor &c, const QColor &back, int z = 16, double dim = 0) {   // ikony Files: warstwa podstawowa, akcent i znak na akcencie
    const double r = qApp->devicePixelRatio(); const int s = z * r > 16 ? 32 : 16; QPixmap m(s, s); m.fill(Qt::transparent); QPainter p(&m);
    for (auto [l, k] : {std::pair('b', c), std::pair('a', dim ? mix(accent(), c, dim) : c.alpha() < 200 ? c : accent()), std::pair('c', back)}) { QPixmap x(QString("%1/files/%2-%3-%4.png").arg(dataDir(), n, QChar(l)).arg(s)); if (x.isNull()) continue; QPainter q(&x); q.setCompositionMode(QPainter::CompositionMode_SourceIn); q.fillRect(x.rect(), k); q.end(); p.drawPixmap(0, 0, x); }
    p.end(); m = m.scaled(QSize(z, z) * r, Qt::KeepAspectRatio, Qt::SmoothTransformation); m.setDevicePixelRatio(r); return m;
}
inline void box(QPainter &p, const QRectF &r, const QColor &fill, double rad, const QColor &line = Qt::transparent) { p.setRenderHint(QPainter::Antialiasing); p.setPen(line.alpha() ? QPen(line, 1) : QPen(Qt::NoPen)); p.setBrush(fill); p.drawRoundedRect(line.alpha() ? r.adjusted(.5, .5, -.5, -.5) : r, rad, rad); }
inline void chevron(QPainter &p, QPointF c, double deg, const QColor &k) {   // 0: w prawo, 90: w dół, -90: w górę
    p.save(); p.setRenderHint(QPainter::Antialiasing); p.translate(c); p.rotate(deg); p.setPen(QPen(k, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush); p.drawPolyline(QPolygonF{{-2, -4}, {2, 0}, {-2, 4}}); p.restore();
}
struct Frame {   // ramka okna z motywu labwc (kolory, gradient, obrazki przycisków), żeby okno z kartami w belce wyglądało jak pozostałe
    QString dir; QHash<QString, QString> v; int radius = 0, border = 1; bool shadow = true, on = true; QPixmap halo; static constexpr int M = 44, Cut = 18;
    static Frame &get() { static Frame f; return f; }
    void load() {
        QString rc; if (QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); f.open(QIODevice::ReadOnly)) rc = f.readAll(); auto tag = [&](const char *t) { return QRegularExpression(QString("<%1>([^<]*)</%1>").arg(t)).match(rc).captured(1); };
        QString n = tag("name"); if (!n.startsWith("ReactOS-")) n = "ReactOS-" + Theme::labwcName(Theme::get().name(), Theme::get().scheme()); radius = tag("cornerRadius").toInt(); shadow = tag("dropShadows") != "no"; const QString d = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "themes/" + n + "/labwc", QStandardPaths::LocateDirectory); if (!d.isEmpty()) dir = d; v.clear();
        if (QFile f(dir + "/themerc"); f.open(QIODevice::ReadOnly)) for (auto &l : QString(f.readAll()).split('\n')) if (int i = l.indexOf(": "); i > 0) v[l.left(i)] = l.mid(i + 2).trimmed(); border = v.value("border.width", "1").toInt(); halo = {};
    }
    QString key(const char *k) const { return QString("window.%1.%2").arg(on ? "active" : "inactive", k); }
    QColor color(const char *k, const QColor &def) const { QColor c(v.value(key(k))); return c.isValid() ? c : def; }
    QColor title() const { return color("title.bg.color", qApp->palette().color(QPalette::Window)); } QColor text() const { return color("label.text.color", ink()); }
    QColor tab() const { const QColor a = title(), b = card(); return Theme::get().flat() && qAbs(a.lightness() - b.lightness()) > 3 ? b : qApp->palette().color(QPalette::Window) == a ? b : qApp->palette().color(QPalette::Window); }
    void paint(QPainter &p, const QRect &r, int h, bool full) {   // r: okno bez cienia, h: wysokość belki
        if (!full && shadow) {
            if (halo.isNull()) { const int c = M + Cut, n = 2 * c + 1; QImage m(n, n, QImage::Format_ARGB32_Premultiplied); auto f = [&](int i) { const double d = qMax(0, i <= c ? c - i : i - c) / 78.0; return std::exp(-d * d / .09); }; for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) m.setPixel(x, y, qRgba(0, 0, 0, qRound(96 * f(x) * f(y)))); halo = QPixmap::fromImage(m); }
            const int c = M + Cut; p.setOpacity(on ? 1 : .6); qDrawBorderPixmap(&p, r.adjusted(-M, -M, M, M), QMargins(c, c, c, c), halo); p.setOpacity(1);
        }
        const int b = full ? 0 : border, q = full ? 0 : radius; const QColor edge = color("border.color", ink(60)); auto shape = [](const QRectF &r, double q) { QPainterPath o; o.moveTo(r.bottomLeft()); o.lineTo(r.left(), r.top() + q); if (q > 0) o.arcTo(r.left(), r.top(), 2 * q, 2 * q, 180, -90); o.lineTo(r.right() - q, r.top()); if (q > 0) o.arcTo(r.right() - 2 * q, r.top(), 2 * q, 2 * q, 90, -90); o.lineTo(r.bottomRight()); o.closeSubpath(); return o; };
        p.setRenderHint(QPainter::Antialiasing); if (b) p.fillPath(shape(r, q), edge); const QRectF in = QRectF(r).adjusted(b, b, -b, -b); const QPainterPath body = shape(in, qMax(0, q - b)); p.fillPath(body, qApp->palette().color(QPalette::Window));
        QBrush t(title()); if (const QString g = v.value(key("title.bg")); g.contains("Gradient")) { QLinearGradient l(in.topLeft(), g.contains("Vertical", Qt::CaseInsensitive) ? QPointF(in.left(), in.top() + h) : in.topRight()); l.setColorAt(0, title()); l.setColorAt(1, color("title.bg.colorTo", title())); t = l; }
        p.setClipRect(QRectF(in.left(), in.top(), in.width(), h)); p.fillPath(body, t); p.setClipping(false);
    }
};
struct Cap : QAbstractButton {   // minimalizuj, maksymalizuj, zamknij – te same obrazki, których używa labwc
    QString ic; Live live{this}; Cap(const QString &i, const QString &tip) : ic(i) { setToolTip(tip); setAccessibleName(tip); setFocusPolicy(Qt::NoFocus); setAttribute(Qt::WA_Hover); fit(); }
    void fit() { auto &f = Frame::get(); setFixedSize(f.v.value("window.button.width", "26").toInt(), f.v.value("window.button.height", "26").toInt()); update(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::SmoothPixmapTransform); const QString n = ic == "max" && window()->isMaximized() ? "max_toggled" : ic; auto pic = [&](const QString &k) { const QString f = QString("%1/%2-%3.png").arg(Frame::get().dir, k, Frame::get().on ? "active" : "inactive"); QPixmap m; if (!QPixmapCache::find(f, &m)) { m.load(f); QPixmapCache::insert(f, m); } return m; };
        const double h = live("h", isDown() ? 1 : underMouse()); p.setOpacity(1 - h); p.drawPixmap(rect(), pic(n)); if (h > 0) { p.setOpacity(h); p.drawPixmap(rect(), pic(n + "_hover")); }
    }
};
struct Title : QWidget {   // pusta część belki: przeciąganie, dwuklik i menu okna
    QPoint at; bool down = false; std::function<void()> menu; QColor text() const { return Frame::get().text(); }
    void mousePressEvent(QMouseEvent *e) override { down = e->button() == Qt::LeftButton; at = e->pos(); if (e->button() == Qt::RightButton) menu(); }
    void mouseMoveEvent(QMouseEvent *e) override { if (down && (e->pos() - at).manhattanLength() > 4) { down = false; QProcess::startDetached("rosway", {"drag"}); window()->windowHandle()->startSystemMove(); } }
    void mouseReleaseEvent(QMouseEvent *) override { down = false; }
    void mouseDoubleClickEvent(QMouseEvent *e) override { down = false; if (e->button() == Qt::LeftButton) { if (window()->isMaximized()) window()->showNormal(); else window()->showMaximized(); } }
};
struct Btn : QAbstractButton {   // przycisk paska: ikona Files, ewentualnie napis i strzałka menu
    QString ic; bool arrow = false, cap = false; Live live{this}; Btn(const QString &i, const QString &tip, const QString &t = {}) : ic(i) { setText(t); setToolTip(tip); setAccessibleName(tip); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); }
    QSize sizeHint() const override { return {text().isEmpty() ? arrow ? 46 : 36 : 42 + fontMetrics().horizontalAdvance(text()) + (arrow ? 16 : 0), 32}; } QSize minimumSizeHint() const override { return sizeHint(); }
    void menu(QMenu *m) { arrow = true; updateGeometry(); connect(this, &QAbstractButton::clicked, this, [this, m] { m->popup(mapToGlobal(QPoint(0, height() + 2))); }); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const bool on = isEnabled(); const double h = live("h", !on ? 0 : isDown() ? .7 : isChecked() ? 1 : underMouse() ? .54 : 0), off = live("off", !on); const QColor tone = cap ? Frame::get().text() : ink(); if (h > 0) { QColor k = tone; k.setAlpha(qRound(26 * h)); box(p, rect(), k, 4); } if (hasFocus()) box(p, rect(), Qt::transparent, 4, ink(120));
        QColor c = tone; c.setAlpha(qRound(225 - 145 * off)); const int x = text().isEmpty() ? arrow ? 8 : (width() - 16) / 2 : 10; if (ic == "+" || ic == "x") { p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(c, 1.2)); const QPointF o(width() / 2.0, height() / 2.0); if (ic == "+") { p.drawLine(o - QPointF(5, 0), o + QPointF(5, 0)); p.drawLine(o - QPointF(0, 5), o + QPointF(0, 5)); } else { p.drawLine(o - QPointF(4, 4), o + QPointF(4, 4)); p.drawLine(o + QPointF(-4, 4), o + QPointF(4, -4)); } } else if (ic == "down") chevron(p, QRectF(rect()).center(), 90, c); else if (ic == "up" && !cap && width() == 30) chevron(p, QRectF(rect()).center(), -90, c); else p.drawPixmap(x, (height() - 16) / 2, sign(ic, c, palette().color(QPalette::Window), 16, cap && !Theme::get().flat() ? 1 : off));
        p.setPen(c); if (!text().isEmpty()) p.drawText(rect().adjusted(x + 24, 0, 0, 0), Qt::AlignVCenter, text()); if (arrow) chevron(p, QPointF(width() - 13, height() / 2.0), 90, ink(on ? 150 : 60));
    }
};
struct Card : QFrame {   // jaśniejsza płyta z zaokrąglonymi rogami
    Card() { setFrameShape(NoFrame); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); box(p, rect(), card(), radius(), ink(22)); }
};
struct Tabs : QTabBar {
    int room = 800;   // miejsce na belce
    QColor face, word;   // tło aktywnej karty i napis na niej; puste: z motywu
    std::function<void(QWidget *)> gone; int hot = -1; bool hotX = false; QSet<QWidget *> closing; Live live{this}; mutable Live wide{this, 60};
    QWidget *page(int i) const { return tabData(i).value<QWidget *>(); } static QString key(QWidget *w) { return QString::number(quintptr(w)); }
    double grown(int i) const { auto w = page(i); return w ? wide(key(w), !closing.contains(w)) : 0; }
    int alive() const { return count() - closing.size(); }
    void drop(QWidget *w) { closing << w; for (int i = 0; i < count(); i++) if (page(i) == w) grown(i); if (!animationsOn()) gone(w); }
    Tabs() {
        wide.tick = [this] { setElideMode(Qt::ElideRight); update(); for (auto w : QSet(closing)) if (!wide.v.contains(key(w)) || wide.v[key(w)].first < .03) QTimer::singleShot(0, this, [this, w] { if (closing.contains(w)) gone(w); }); };   // setElideMode przelicza szerokości
        setMovable(true); setExpanding(false); setDrawBase(false); setMouseTracking(true); setUsesScrollButtons(true); setElideMode(Qt::ElideRight); setFocusPolicy(Qt::NoFocus); setContextMenuPolicy(Qt::CustomContextMenu); }
    QSize minimumTabSizeHint(int i) const override { return {qMin(80, tabSizeHint(i).width()), 36}; }
    QSize tabSizeHint(int i) const override { return {qMax(1, qRound(qBound(90, room / qMax(1, alive()), 240) * grown(i))), 36}; }
    QRect cross(int i) const { QRect r = tabRect(i); return {r.right() - 28, r.top() + (r.height() - 20) / 2 + 1, 20, 20}; }
    void track(QPoint q) { int i = tabAt(q); bool x = i >= 0 && cross(i).contains(q); if (i != hot || x != hotX) { hot = i; hotX = x; update(); } }
    void mouseMoveEvent(QMouseEvent *e) override { track(e->pos()); QTabBar::mouseMoveEvent(e); } void leaveEvent(QEvent *e) override { track({-1, -1}); QTabBar::leaveEvent(e); }
    void mousePressEvent(QMouseEvent *e) override { int i = tabAt(e->pos()); if (i >= 0 && ((e->button() == Qt::LeftButton && cross(i).contains(e->pos())) || e->button() == Qt::MiddleButton)) { emit tabCloseRequested(i); return; } QTabBar::mousePressEvent(e); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); for (int i = 0; i < count(); i++) {
            QRect r = tabRect(i).adjusted(2, 4, -2, 0); if (r.width() < 14) continue; p.setOpacity(qMin(1.0, grown(i) * 1.5)); const bool cur = i == currentIndex(); const QString k = key(page(i)); const double on = live("c" + k, cur), ho = live("h" + k, i == hot && !cur); p.setClipRect(r); const QColor tt = Frame::get().text(); auto tone = [&](int a) { QColor c = mix(tt, word.isValid() ? word : ink(), on); c.setAlpha(a); return c; }; if (ho > 0) box(p, r.adjusted(0, 0, 0, -4), tone(qRound(20 * ho)), radius() / 2.0); if (on > 0) { QPainterPath h; const int q = radius(); h.addRoundedRect(r.adjusted(0, 0, 0, q), q, q); p.setRenderHint(QPainter::Antialiasing); QColor c = face.isValid() ? face : Frame::get().tab(); c.setAlphaF(on); p.fillPath(h, c); }
            tabIcon(i).paint(&p, r.x() + 10, r.center().y() - 7, 16, 16); const bool x = cur || i == hot; QFont f = font(); if (cur) f.setWeight(QFont::DemiBold); p.setFont(f); p.setPen(tone(qRound(185 + 50 * on))); p.drawText(QRect(r.x() + 34, r.y(), r.width() - (x ? 66 : 42), r.height()), Qt::AlignVCenter, QFontMetrics(f).elidedText(tabText(i), Qt::ElideRight, r.width() - (x ? 66 : 42)));
            if (x) { QRect c = cross(i); if (i == hot && hotX) box(p, c, tone(30), 4); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(tone(190), 1.1)); QPointF o = QRectF(c).center(); p.drawLine(o + QPointF(-4, -4), o + QPointF(4, 4)); p.drawLine(o + QPointF(-4, 4), o + QPointF(4, -4)); } p.setClipping(false);
        }
    }
};
struct TabWindow : QWidget {   // cień, krawędzie do zmiany rozmiaru i belka z kartami
    Tabs *tabs = new Tabs; QSize least{560, 380};
    QWidget *body = new QWidget; Title *bar = new Title; QVBoxLayout *outer = nullptr; QList<Cap *> caps; QHBoxLayout *capRow = nullptr; Btn *plus = nullptr;
    bool full() const { return windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen); }
    QtWaylandClient::QWaylandWindow *wl() const { return windowHandle() ? dynamic_cast<QtWaylandClient::QWaylandWindow *>(windowHandle()->handle()) : nullptr; }
    void frame() {   // po zmianie motywu, maksymalizacji albo rozmiaru
        auto &f = Frame::get(); const bool m = full(); const int b = m ? 0 : f.border, o = m ? 0 : Frame::M; outer->setContentsMargins(o + b, o + b, o + b, o + b); setMinimumSize(least + QSize(2 * o, 2 * o));
        if (auto w = wl()) w->setCustomMargins(QMargins(o, o, o, o)); if (windowHandle()) windowHandle()->setMask(m ? QRegion() : QRegion(rect().adjusted(o - 8, o - 8, 8 - o, 8 - o))); update();
    }
    void skin() { Frame::get().load(); capRow->setSpacing(Frame::get().v.value("window.button.spacing").toInt()); for (auto c : caps) c->fit(); frame(); bar->update(); tabs->update(); plus->update(); }
    Qt::Edges edges(QPoint p) const { if (full()) return {}; const QRect r = rect().adjusted(Frame::M, Frame::M, -Frame::M, -Frame::M); const int c = 14; Qt::Edges e; const bool l = p.x() < r.left() + 3, t = p.y() < r.top() + 3, x = p.x() > r.right() - 3, y = p.y() > r.bottom() - 3; if (!l && !t && !x && !y) return e; if (l || p.x() < r.left() + c) e |= Qt::LeftEdge; else if (x || p.x() > r.right() - c) e |= Qt::RightEdge; if (t || p.y() < r.top() + c) e |= Qt::TopEdge; else if (y || p.y() > r.bottom() - c) e |= Qt::BottomEdge; return e; }
    void mouseMoveEvent(QMouseEvent *e) override { const auto d = edges(e->pos()); const bool h = d & (Qt::LeftEdge | Qt::RightEdge), v = d & (Qt::TopEdge | Qt::BottomEdge); setCursor(!d ? Qt::ArrowCursor : h && v ? (bool(d & Qt::LeftEdge) == bool(d & Qt::TopEdge) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor) : h ? Qt::SizeHorCursor : Qt::SizeVerCursor); }
    void mousePressEvent(QMouseEvent *e) override { if (auto d = edges(e->pos()); d && e->button() == Qt::LeftButton) windowHandle()->startSystemResize(d); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); const bool m = full(); const int o = m ? 0 : Frame::M; Frame::get().on = isActiveWindow(); Frame::get().paint(p, rect().adjusted(o, o, -o, -o), bar->height(), m); }
    void changeEvent(QEvent *e) override { QWidget::changeEvent(e); if (!outer) return; if (e->type() == QEvent::WindowStateChange) { frame(); for (auto c : caps) c->update(); } else if (e->type() == QEvent::ActivationChange) { Frame::get().on = isActiveWindow(); update(); bar->update(); for (auto c : caps) c->update(); tabs->update(); plus->update(); } else if (e->type() == QEvent::StyleChange || e->type() == QEvent::PaletteChange) QTimer::singleShot(200, this, [this] { skin(); }); }
    QVBoxLayout *chrome(QSize size, const QString &tip, QWidget *after = nullptr) {   // after: widżet za przyciskiem nowej karty
        Frame::get().load(); setWindowFlag(Qt::FramelessWindowHint); setAttribute(Qt::WA_TranslucentBackground); setMouseTracking(true); outer = new QVBoxLayout(this); outer->setSpacing(0); outer->addWidget(body); body->setCursor(Qt::ArrowCursor); resize(size + QSize(2 * Frame::M, 2 * Frame::M)); winId(); auto v = new QVBoxLayout(body); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0); bar->setFixedHeight(40); auto th0 = new QHBoxLayout(bar); th0->setContentsMargins(6, 0, 6, 0); th0->setSpacing(4); th0->addWidget(tabs, 0, Qt::AlignBottom);
        bar->menu = [this] { if (auto w = wl(); w && w->shellSurface()) if (auto d = w->display()->lastInputDevice()) w->shellSurface()->showWindowMenu(d); }; auto add = new Btn("newtab", tip); th0->addWidget(add); plus = add; add->cap = true; th0->addStretch(); if (after) th0->insertWidget(th0->indexOf(add) + 1, after); auto ch = capRow = new QHBoxLayout; ch->setSpacing(Frame::get().v.value("window.button.spacing").toInt()); th0->addLayout(ch); for (auto &[i, t] : QList<std::pair<QString, QString>>{{"iconify", TR("Minimalizuj")}, {"max", TR("Maksymalizuj")}, {"close", TR("Zamknij")}}) { auto c = new Cap(i, t); caps << c; ch->addWidget(c); } v->addWidget(bar);
        connect(caps[0], &QAbstractButton::clicked, this, [this] { showMinimized(); }); connect(caps[1], &QAbstractButton::clicked, this, [this] { if (isMaximized()) showNormal(); else showMaximized(); }); connect(caps[2], &QAbstractButton::clicked, this, [this] { close(); }); frame();
        return v;
    }
};
}
