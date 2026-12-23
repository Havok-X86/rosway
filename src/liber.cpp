// Wygląd w stylu LiberNT (https://github.com/LiberNT/LiberNT): palety i wymiary z media/themes/KDE (motywy „LiberNT” i „Earzu”,
// GPL-2.0-or-later, język projektowy: Earzu Chan); rysowane w kodzie. Logo LiberNT nie jest używane (znak zastrzeżony).
#include "ros.h"
#include <QFontDatabase>
#include <QHash>
namespace ros {
void Theme::loadLiber(int n) {
    m_name = n ? liberDarkName() : liberName(); m_scheme = 0; m_sec.clear(); m_img.clear(); const bool d = n == 1;
    auto &s = m_sec["sysmetrics"]; auto set = [&](const char *k, const char *light, const char *dk) { QColor c(d ? dk : light); s[k] = QString("%1 %2 %3").arg(c.red()).arg(c.green()).arg(c.blue()); };
    set("btnface", "#eef4fc", "#202020"); set("window", "#fdffff", "#2b2b2b"); set("menu", "#f4f8fe", "#1e1e20"); set("menubar", "#eef4fc", "#202020");   // Window, View, Tooltip
    set("menuhilight", "#e4e9f1", "#2d2d2d"); for (auto k : {"primary", "highlight", "hotlight"}) set(k, "#0071e0", "#4cc2ff"); for (auto k : {"onprimary", "highlighttext"}) set(k, "#ffffff", "#000000");
    for (auto k : {"windowtext", "btntext", "menutext", "infotext"}) set(k, "#171819", "#ffffff"); set("graytext", "#9da1a6", "#717171");
    set("btnshadow", "#d3dae4", "#3d3d3d"); set("btnhighlight", "#ffffff", "#323232"); set("light3d", "#f4f8fe", "#2b2b2b"); set("dkshadow3d", "#b4bcc8", "#555555"); set("windowframe", "#c9d0da", "#3d3d3d"); set("scrollbar", "#eef4fc", "#202020");
    for (auto k : {"activecaption", "gradientactivecaption", "inactivecaption", "gradientinactivecaption"}) set(k, "#f4f8fe", "#202020"); set("captiontext", "#171819", "#ffffff"); set("inactivecaptiontext", "#818488", "#9a9a9a");
    set("background", "#3a7bd5", "#0a2a66"); set("infobk", "#eef5fe", "#1d2127");
    const QString f = QFontDatabase::hasFamily("Selawik") ? "Selawik, 9" : QFontDatabase::hasFamily("Open Sans") ? "Open Sans, 9" : QFontDatabase::hasFamily("Noto Sans") ? "Noto Sans, 9" : "Source Sans Pro, 10";   // Segoe UI nie jest wolna
    for (auto k : {"msgboxfont", "menufont", "icontitlefont", "captionfont"}) s[k] = f;
    m_sec["combobox(disabled)"]["fillcolor"] = s["btnface"]; m_sec["edit"]["bordercolor"] = s["btnshadow"];
    for (auto k : {"taskband::toolbar", "traynotify::clock"}) { m_sec[k]["textcolor"] = d ? "255 255 255" : "23 24 25"; m_sec[k]["font"] = f; }
}

bool Theme::drawLiber(QPainter *p, const QRect &r, const QString &cls, int st) const {
    const QString c = cls.toLower(); const bool d = dark(); const QColor prim = sys("primary"); const int s4 = (st - 1) % 4 + 1;
    struct Save { QPainter *p; explicit Save(QPainter *q) : p(q) { p->save(); p->setRenderHint(QPainter::Antialiasing); p->setPen(Qt::NoPen); } ~Save() { p->restore(); } } keep(p);
    auto round = [&](QRectF q, QColor k, double rad = 4) { p->setPen(Qt::NoPen); p->setBrush(k); p->drawRoundedRect(q, rad, rad); };
    auto ring = [&](QRectF q, QColor k, double rad = 4, double w = 1) { p->setPen(QPen(k, w)); p->setBrush(Qt::NoBrush); p->drawRoundedRect(q.adjusted(w / 2, w / 2, -w / 2, -w / 2), rad, rad); };
    auto white = [](double a) { QColor k(Qt::white); k.setAlphaF(a); return k; };

    if (c == "button.pushbutton") {   // 1 zwykły, 2 najechany, 3 wciśnięty, 4 nieczynny, 5–7 domyślny
        if (st >= 5) { QColor k = prim; if (st > 5) k.setAlphaF(st == 6 ? .9 : .8); round(r, k); ring(r, white(.1)); return true; }
        static const double da[] = {.0588, .0824, .0392, .0392}, la[] = {.7227, .5, .3, .3};
        round(r, white((d ? da : la)[s4 - 1])); ring(r, ink(.0706)); if (st < 3) { p->setClipRect(QRect(r.x(), d ? r.y() : r.bottom(), r.width(), 1)); ring(r, ink(d ? .07 : .12)); } return true;
    }
    if (c == "toolbar.button") { if (st == 2 || st == 3 || st >= 5) round(r, ink(st == 3 ? (d ? .0392 : .0275) : st == 6 ? (d ? .1 : .08) : (d ? .0588 : .0431))); return true; }
    if (c == "button.checkbox") {
        const int g = (st - 1) / 4; const double z = qMin(16, qMin(r.width(), r.height())); QRectF q(r.x() + (r.width() - z) / 2., r.y() + (r.height() - z) / 2., z, z);
        if (!g) { round(q, ink(s4 == 2 ? .08 : s4 == 3 ? .12 : .03), 4); ring(q, ink(s4 == 4 ? .22 : .5446), 4); return true; }
        QColor k = s4 == 4 ? ink(.22) : prim; if (s4 == 2) k.setAlphaF(.9); if (s4 == 3) k.setAlphaF(.8); round(q, k, 4);
        p->setPen(QPen(s4 == 4 ? sys("btnface") : sys("onprimary"), z / 11, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p->setBrush(Qt::NoBrush); auto at = [&](double x, double y) { return q.topLeft() + QPointF(q.width() * x, q.height() * y); };
        if (g == 1) p->drawPolyline(QPolygonF({at(.26, .52), at(.43, .69), at(.75, .35)})); else p->drawLine(at(.28, .5), at(.72, .5));
        return true;
    }
    if (c == "button.radiobutton") {
        const double z = qMin(16, qMin(r.width(), r.height())); QRectF q(r.x() + (r.width() - z) / 2., r.y() + (r.height() - z) / 2., z, z);
        if (st <= 4) { p->setPen(QPen(ink(s4 == 4 ? .22 : .5446), 1)); p->setBrush(ink(s4 == 2 ? .08 : .03)); p->drawEllipse(q.adjusted(.5, .5, -.5, -.5)); return true; }
        p->setBrush(s4 == 4 ? ink(.22) : prim); p->drawEllipse(q); p->setBrush(sys("onprimary")); const double k = z * (s4 == 2 ? .3 : s4 == 3 ? .2 : .25); p->drawEllipse(q.center(), k, k); return true;
    }
    if (c == "button.groupbox") { ring(r, ink(d ? .08 : .1), 8); return true; }
    if (c == "tab.pane") { p->fillRect(r, sys("btnface")); p->fillRect(r.x(), r.y(), r.width(), 1, ink(.08)); return true; }
    if (c == "tab.tabitem") { if (st == 2) round(QRectF(r).adjusted(1, 2, -1, -4), ink(d ? .0588 : .0431)); if (st == 3) { double w = qMin(24., r.width() - 12.); round(QRectF(QRectF(r).center().x() - w / 2, r.bottom() - 3, w, 3), prim, 1.5); } return true; }
    if (c == "treeview.glyph" || c == "combobox.dropdownbutton" || c == "spin.up" || c == "spin.down") {   // strzałki Fluent: cienki „ptaszek”
        const bool spin = c.startsWith("spin"); if (spin && st > 1 && st < 4) round(QRectF(r).adjusted(1, 1, -1, -1), ink(st == 3 ? .04 : .07), 3);
        const int rot = c == "treeview.glyph" ? (st == 2 ? 0 : -90) : c == "spin.up" ? 180 : 0; const double w = spin ? 3 : 4;
        p->translate(QRectF(r).center()); p->rotate(rot); p->setBrush(Qt::NoBrush); p->setPen(QPen(ink(st == 4 && c != "treeview.glyph" ? .3 : .77), 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p->drawPolyline(QPolygonF({QPointF(-w, -w / 2), QPointF(0, w / 2), QPointF(w, -w / 2)})); return true;
    }
    if (c == "header.headeritem" || c == "header") { p->fillRect(r, sys("window")); if (c != "header") { if (st > 1) round(QRectF(r).adjusted(1, 1, -2, -2), ink(st == 3 ? .04 : .06)); p->fillRect(r.right(), r.y() + 6, 1, r.height() - 12, ink(.1)); } p->fillRect(r.x(), r.bottom(), r.width(), 1, ink(.08)); return true; }
    if (c == "status") { p->fillRect(r, sys("btnface")); p->fillRect(r.x(), r.y(), r.width(), 1, ink(.08)); return true; }
    if (c == "progress.bar") { round(QRectF(r.x(), QRectF(r).center().y() - .5, r.width(), 1), ink(.45), .5); return true; }
    if (c == "progress.chunk") { round(QRectF(r.x() - 2, QRectF(r).center().y() - 1.5, r.width() + 4, 3), prim, 1.5); return true; }
    if (c.startsWith("scrollbar.thumbbtn")) { const bool v = c.endsWith("vert"); const double w = s4 == 1 ? 3 : 6; QRectF q = v ? QRectF(QRectF(r).center().x() - w / 2, r.y() + 2, w, r.height() - 4) : QRectF(r.x() + 2, QRectF(r).center().y() - w / 2, r.width() - 4, w); round(q, ink(d ? (s4 == 1 ? .5469 : .7735) : (s4 == 1 ? .451 : .6211)), w / 2); return true; }
    if (c == "trackbar.track") { round(QRectF(r.x(), QRectF(r).center().y() - 2, r.width(), 4), ink(d ? .2 : .1412), 2); return true; }
    if (c == "trackbar.trackvert") { round(QRectF(QRectF(r).center().x() - 2, r.y(), 4, r.height()), ink(d ? .2 : .1412), 2); return true; }
    if (c.startsWith("trackbar.thumb")) { QPointF o = QRectF(r).center(); p->setPen(QPen(ink(.1), 1)); p->setBrush(d ? QColor(0x45, 0x45, 0x45) : QColor(Qt::white)); p->drawEllipse(o, 8, 8); p->setPen(Qt::NoPen); p->setBrush(st == 5 ? QColor(sys("graytext")) : prim); const double k = st == 2 ? 5.5 : st == 3 ? 4 : 4.8; p->drawEllipse(o, k, k); return true; }

    // pasek zadań, gdy rysuje go ktoś inny niż powłoka (podgląd w Właściwościach ekranu)
    if (c.startsWith("taskbar.background")) { liber::panel(p, r, d); return true; }
    if (c == "taskband::toolbar.button") { liber::task(p, r, d, st >= 5, st == 2 || st == 6, st == 3, 1); return true; }
    if (c == "start::button") { liber::start(p, r, d, st); return true; }
    if (c.startsWith("traynotify")) return true;
    if (c == "window.caption") { p->setClipRect(r); round(QRectF(r).adjusted(0, 0, 0, 14), sys(st == 1 ? "activecaption" : "inactivecaption"), 8); ring(QRectF(r).adjusted(0, 0, 0, 14), ink(d ? .12 : .1), 8); return true; }
    if (c == "window.frameleft") { p->fillRect(r.x(), r.y(), 1, r.height(), ink(.12)); return true; }
    if (c == "window.frameright") { p->fillRect(r.right(), r.y(), 1, r.height(), ink(.12)); return true; }
    if (c == "window.framebottom") { p->fillRect(r.x(), r.bottom(), r.width(), 1, ink(.12)); return true; }
    return drawMateria(p, r, cls, st);   // rebar, rowki pasków przewijania
}
}

// ---------------------------------------------------------------- pasek zadań (48 px, układ jak w LiberNT: ikony bez podpisów, zegar z datą, dzwonek)
namespace liber {
using namespace ros;
static QColor over(bool d, double a) { QColor c(d ? Qt::white : Qt::black); c.setAlphaF(a); return c; }
int bar() {
    const QString s = cfg().value("taskbar/skin").toString();
    return s == "@liber-dark" ? 1 : s == "@liber-light" ? 0 : s.isEmpty() && Theme::get().liber() ? int(Theme::get().dark()) : -1;
}
QColor text(bool d) { return d ? QColor(Qt::white) : QColor(23, 24, 25); }
void panel(QPainter *p, const QRect &r, bool d) { p->fillRect(r, d ? QColor(20, 20, 22, 158) : QColor(238, 244, 253, 190)); p->fillRect(r.x(), r.y(), r.width(), 1, d ? QColor(255, 255, 255, 26) : QColor(255, 255, 255, 128)); }
void cell(QPainter *p, const QRect &r, bool d, bool on, bool hover, bool down) {
    p->save(); p->setRenderHint(QPainter::Antialiasing); QRectF q = QRectF(r).adjusted(3, 4, -3, -4); p->setPen(Qt::NoPen);
    auto w = [](double a) { QColor c(Qt::white); c.setAlphaF(a); return c; };
    if (on || hover || down) { p->setBrush(w(d ? (on ? (hover ? .14 : .102) : down ? .04 : .0588) : on ? (hover ? .7 : .55) : down ? .25 : .4)); p->drawRoundedRect(q, 4, 4); }
    if (on) { p->setBrush(Qt::NoBrush); p->setPen(QPen(w(d ? .1 : .6), 1)); p->drawRoundedRect(q.adjusted(.5, .5, -.5, -.5), 4, 4); p->setPen(Qt::NoPen); }
    p->restore();
}
// Przycisk programu jak w Windows 10: prostokątne pole na całą grubość paska i kreska w kolorze akcentu przy krawędzi ekranu. Kreska uruchomionego programu
// jest krótsza od pola, a aktywnego i wskazanego pełna; przy kilku oknach pole ma z boku oddzielny, ciemniejszy brzeg. pos: krawędź paska jak w Taskbar.
void task(QPainter *p, const QRect &r, bool d, bool on, bool hover, bool down, int windows, int pos) {
    auto w = [&](double a) { QColor c(Qt::white); c.setAlphaF(a); return c; }; const bool side = pos > 1, many = windows > 1; QRect f = r, tail;
    if (many) { tail = side ? QRect(r.x(), r.bottom() - 3, r.width(), 4) : QRect(r.right() - 3, r.y(), 4, r.height()); f = side ? r.adjusted(0, 0, 0, -5) : r.adjusted(0, 0, -5, 0); }
    const double a = d ? (down ? .1 : on ? (hover ? .25 : .18) : hover ? .1 : 0) : (down ? .35 : on ? (hover ? .85 : .7) : hover ? .45 : 0);
    if (a > 0) { p->fillRect(f, w(a)); if (many) p->fillRect(tail, w(a * .6)); }
    if (windows < 1) return; const QColor k = d ? QColor(0x4c, 0xc2, 0xff) : QColor(0, 0x71, 0xe0); const int in = on || hover ? 0 : 4, T = 3;
    auto line = [&](QRect q, int from, int to) { q = side ? q.adjusted(0, from, 0, -to) : q.adjusted(from, 0, -to, 0); return pos == 1 ? QRect(q.x(), q.y(), q.width(), T) : pos == 2 ? QRect(q.x(), q.y(), T, q.height()) : pos == 3 ? QRect(q.right() - T + 1, q.y(), T, q.height()) : QRect(q.x(), q.bottom() - T + 1, q.width(), T); };
    p->fillRect(line(f, in, many ? 0 : in), k); if (many) { QColor z = k; z.setAlphaF(.6); p->fillRect(line(tail.translated(side ? 0 : -in, side ? -in : 0), 0, 0), z); }
}
static QPixmap mark(const QColor &k) {   // znak z przycisku Start w jednym kolorze: jasność obrazka jako przezroczystość
    static QHash<QRgb, QPixmap> have; QPixmap &im = have[k.rgb()]; if (!im.isNull()) return im; QImage g = bmp("shellreactos_flag").toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < g.height(); y++) for (int x = 0; x < g.width(); x++) g.setPixelColor(x, y, QColor(k.red(), k.green(), k.blue(), qBound(0, (qGray(g.pixel(x, y)) - 45) * 255 / 200, 255)));
    return im = QPixmap::fromImage(g);
}
void start(QPainter *p, const QRect &r, bool d, int st) {
    cell(p, r, d, false, st == 2, st == 3); const QPixmap im = mark(d ? QColor(0x4c, 0xc2, 0xff) : QColor(0, 0x71, 0xe0));
    const double h = qMin(24., r.height() * .6), w = h * im.width() / qMax(1, im.height());
    p->save(); p->setRenderHint(QPainter::SmoothPixmapTransform); p->drawPixmap(QRectF(QRectF(r).center().x() - w / 2, QRectF(r).center().y() - h / 2, w, h), im, QRectF(im.rect())); p->restore();
}
QIcon glyph(const QString &n, bool d) {   // symbol z assets/liber w kolorze tekstu
    QIcon r; for (int z : {16, 32}) { QPixmap m(dataDir() + QString("/liber/%1-%2.png").arg(n).arg(z)); if (m.isNull()) continue; QPainter p(&m); p.setCompositionMode(QPainter::CompositionMode_SourceIn); p.fillRect(m.rect(), text(d)); p.end(); r.addPixmap(m); }
    return r;
}
// szkło: wycinek tapety pod paskiem, rozmyty (promień ok. 20 px), nasycenie ×1,25 albo ×1,7, na to zabarwienie. Nie obejmuje okien, bo labwc nie rozmywa tła.
QPixmap glass(const QPixmap &wall, const QRect &strip, bool d, Qt::Edge top) {
    QPixmap out(strip.size() * wall.devicePixelRatio()); out.setDevicePixelRatio(wall.devicePixelRatio()); const double dpr = wall.devicePixelRatio(); const int M = 48;
    QRect a = strip.adjusted(-M, -M, M, M); QImage s((a.size() / 4).expandedTo({1, 1}), QImage::Format_RGB32); s.fill(d ? QColor(20, 20, 22) : QColor(238, 244, 253));
    { QPainter p(&s); p.setRenderHint(QPainter::SmoothPixmapTransform); QRect in = a & QRect(QPoint(0, 0), wall.size() / dpr);
      QImage src = wall.copy(QRect(in.topLeft() * dpr, in.size() * dpr)).toImage(); src.setDevicePixelRatio(1); QSize z(qMax(1, in.width() / 4), qMax(1, in.height() / 4)); src = src.scaled(z, Qt::IgnoreAspectRatio, Qt::SmoothTransformation); const QPoint o((in.x() - a.x()) / 4, (in.y() - a.y()) / 4);
      for (int y = 0; y < s.height(); y++) for (int x = 0; x < s.width(); x++) s.setPixel(x, y, src.pixel(qBound(0, x - o.x(), z.width() - 1), qBound(0, y - o.y(), z.height() - 1))); }   // brzegi powielone
    for (int pass = 0; pass < 6; pass++) {   // trzy rozmycia pudełkowe w każdym kierunku ≈ Gauss
        const bool h = pass % 2 == 0; const int n = h ? s.height() : s.width(), m = h ? s.width() : s.height(), R = 4; QImage t(s.size(), s.format());
        for (int i = 0; i < n; i++) { int c[3]{}; auto px = [&](int k) { k = qBound(0, k, m - 1); return h ? s.pixel(k, i) : s.pixel(i, k); };
            for (int k = -R; k <= R; k++) { QRgb v = px(k); c[0] += qRed(v); c[1] += qGreen(v); c[2] += qBlue(v); }
            for (int k = 0; k < m; k++) { QRgb v = qRgb(c[0] / (2 * R + 1), c[1] / (2 * R + 1), c[2] / (2 * R + 1)); if (h) t.setPixel(k, i, v); else t.setPixel(i, k, v); QRgb x = px(k + R + 1), y = px(k - R); c[0] += qRed(x) - qRed(y); c[1] += qGreen(x) - qGreen(y); c[2] += qBlue(x) - qBlue(y); } }
        s = t;
    }
    const double sat = d ? 1.25 : 1.7; for (int y = 0; y < s.height(); y++) for (int x = 0; x < s.width(); x++) { QRgb v = s.pixel(x, y); double l = .213 * qRed(v) + .715 * qGreen(v) + .072 * qBlue(v); auto f = [&](int c) { return qBound(0, qRound(l + (c - l) * sat), 255); }; s.setPixel(x, y, qRgb(f(qRed(v)), f(qGreen(v)), f(qBlue(v)))); }
    QPainter p(&out); p.setRenderHint(QPainter::SmoothPixmapTransform); p.drawImage(QRectF(-M, -M, a.width(), a.height()), s); const QRect r(QPoint(0, 0), strip.size());
    p.fillRect(r, d ? QColor(20, 20, 22, 158) : QColor(238, 244, 253, 190)); const QColor e = d ? QColor(255, 255, 255, 26) : QColor(255, 255, 255, 128);
    p.fillRect(top == Qt::TopEdge ? QRect(0, 0, r.width(), 1) : top == Qt::BottomEdge ? QRect(0, r.height() - 1, r.width(), 1) : top == Qt::LeftEdge ? QRect(0, 0, 1, r.height()) : QRect(r.width() - 1, 0, 1, r.height()), e); return out;
}
}
