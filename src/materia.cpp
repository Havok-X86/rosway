// Motyw Materia: Material Design według motywu GTK Materia (https://github.com/nana-4/materia-theme, GPL-2.0).
// Kolory i przezroczystości z src/_theme-color.scss, promienie z src/_theme.scss; kontrolki rysowane w kodzie, bez map bitowych.
#include "ros.h"
#include <QFontDatabase>
namespace ros {
void Theme::loadMateria(int n) {
    m_name = n ? materiaDarkName() : materiaName(); m_scheme = 0; m_sec.clear(); m_img.clear(); const bool d = n == 1;
    auto &s = m_sec["sysmetrics"]; auto set = [&](const char *k, const char *light, const char *dk) { QColor c(d ? dk : light); s[k] = QString("%1 %2 %3").arg(c.red()).arg(c.green()).arg(c.blue()); };
    set("btnface", "#f9f9f9", "#121212"); set("window", "#ffffff", "#1e1e1e"); set("menu", "#ffffff", "#2e2e2e"); set("menubar", "#f9f9f9", "#121212");   // $surface-z0, z1, z8
    set("menuhilight", "#ebebeb", "#3f3f3f"); set("primary", "#1967d2", "#8ab4f8"); set("onprimary", "#ffffff", "#121212"); set("highlight", "#1967d2", "#8ab4f8"); set("highlighttext", "#ffffff", "#121212"); set("hotlight", "#1967d2", "#8ab4f8");
    for (auto k : {"windowtext", "btntext", "menutext", "infotext"}) set(k, "#202020", "#e0e0e0"); set("graytext", "#9a9a9a", "#6c6c6c");
    set("btnshadow", "#dcdcdc", "#383838"); set("btnhighlight", "#ffffff", "#2e2e2e"); set("light3d", "#f2f2f2", "#272727"); set("dkshadow3d", "#b8b8b8", "#4f4f4f"); set("windowframe", "#b8b8b8", "#4f4f4f"); set("scrollbar", "#f9f9f9", "#121212");
    set("activecaption", "#424242", "#272727"); set("gradientactivecaption", "#424242", "#272727"); set("inactivecaption", "#303030", "#1e1e1e"); set("gradientinactivecaption", "#303030", "#1e1e1e"); set("captiontext", "#ffffff", "#e0e0e0"); set("inactivecaptiontext", "#b0b0b0", "#9a9a9a");
    set("background", "#1967d2", "#202124"); set("infobk", "#616161", "#616161"); set("infotext", "#ffffff", "#ffffff");
    const QString f = QFontDatabase::hasFamily("Roboto") ? "Roboto, 9" : "Source Sans Pro, 10";
    for (auto k : {"msgboxfont", "menufont", "icontitlefont"}) s[k] = f; s["captionfont"] = f + ", bold";
    m_sec["combobox(disabled)"]["fillcolor"] = s["btnface"]; m_sec["edit"]["bordercolor"] = s["btnshadow"];
    for (auto k : {"taskband::toolbar", "traynotify::clock"}) { m_sec[k]["textcolor"] = "255 255 255"; m_sec[k]["font"] = f; }
}

bool Theme::drawMateria(QPainter *p, const QRect &r, const QString &cls, int st) const {
    const QString c = cls.toLower(); const QColor prim = sys("primary"), face = sys("btnface"); const int s4 = (st - 1) % 4 + 1;
    struct Save { QPainter *p; explicit Save(QPainter *q) : p(q) { p->save(); p->setRenderHint(QPainter::Antialiasing); p->setPen(Qt::NoPen); } ~Save() { p->restore(); } } keep(p);
    auto round = [&](QRectF q, QColor k, double rad = 4) { p->setPen(Qt::NoPen); p->setBrush(k); p->drawRoundedRect(q, rad, rad); };
    auto ring = [&](QRectF q, QColor k, double rad = 4, double w = 1) { p->setPen(QPen(k, w)); p->setBrush(Qt::NoBrush); p->drawRoundedRect(q.adjusted(w / 2, w / 2, -w / 2, -w / 2), rad, rad); };
    auto white = [](double a) { QColor k(Qt::white); k.setAlphaF(a); return k; };
    auto tri = [&](QPointF o, int dir, QColor k) {   // 0 góra, 1 dół, 2 lewo, 3 prawo
        static const int rot[] = {180, 0, 90, -90}; p->save(); p->translate(o); p->rotate(rot[dir & 3]); p->setPen(Qt::NoPen); p->setBrush(k); p->drawPolygon(QPolygonF({QPointF(-4, -2), QPointF(4, -2), QPointF(0, 2)})); p->restore();
    };

    if (c == "button.pushbutton") {   // 1 zwykły, 2 najechany, 3 wciśnięty, 4 nieczynny, 5 domyślny, 6 i 7 domyślny najechany i wciśnięty
        QRectF q = QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5);
        if (st >= 5) { round(q, prim); if (st > 5) { QColor k = sys("onprimary"); k.setAlphaF(st == 6 ? .12 : .2); round(q, k); } }
        else round(q, ink(st == 1 ? .08 : st == 2 ? .14 : st == 3 ? .2 : .04));
        return true;
    }
    if (c == "toolbar.button") { if (st == 2 || st == 3 || st >= 5) round(r, ink(st == 2 ? .08 : st == 6 ? .18 : .12)); return true; }
    if (c == "button.checkbox") {
        int g = (st - 1) / 4; double z = qMin(16, qMin(r.width(), r.height())); QRectF q(r.x() + (r.width() - z) / 2, r.y() + (r.height() - z) / 2, z, z); q.adjust(1, 1, -1, -1);
        if (s4 == 2 || s4 == 3) round(q.adjusted(-1, -1, 1, 1), ink(.08), 3);
        if (!g) { ring(q, ink(s4 == 4 ? .26 : .6), 2, 2); return true; }
        round(q, s4 == 4 ? ink(.26) : prim, 2); QPen k(s4 == 4 ? face : sys("onprimary"), z / 8); p->setPen(k); p->setBrush(Qt::NoBrush); auto at = [&](double x, double y) { return q.topLeft() + QPointF(q.width() * x, q.height() * y); };
        if (g == 1) p->drawPolyline(QPolygonF({at(.2, .52), at(.42, .74), at(.82, .3)})); else p->drawLine(at(.22, .5), at(.78, .5));
        return true;
    }
    if (c == "button.radiobutton") {
        double z = qMin(16, qMin(r.width(), r.height())); QRectF q(r.x() + (r.width() - z) / 2, r.y() + (r.height() - z) / 2, z, z); bool on = st > 4; QColor k = s4 == 4 ? ink(.26) : on ? prim : ink(.6);
        if (s4 == 2 || s4 == 3) { p->setBrush(ink(.08)); p->drawEllipse(q); }
        p->setPen(QPen(k, 2)); p->setBrush(Qt::NoBrush); p->drawEllipse(q.adjusted(2, 2, -2, -2)); if (on) { p->setPen(Qt::NoPen); p->setBrush(k); p->drawEllipse(q.center(), z * .22, z * .22); }
        return true;
    }
    if (c == "button.groupbox") { ring(r, ink(.12)); return true; }
    if (c == "tab.pane") { p->fillRect(r, face); p->fillRect(r.x(), r.y(), r.width(), 1, ink(.12)); return true; }
    if (c == "tab.tabitem") { if (st == 2) round(QRectF(r).adjusted(1, 1, -1, 3), ink(.08)); if (st == 3) p->fillRect(QRect(r.left(), r.bottom() - 2, r.width(), 2), prim); return true; }
    if (c == "treeview.glyph") { tri(QRectF(r).center(), st == 2 ? 1 : 3, ink(.6)); return true; }
    if (c == "header.headeritem") { p->fillRect(r, sys("window")); if (st > 1) p->fillRect(r, ink(st == 3 ? .12 : .08)); p->fillRect(r.x(), r.bottom(), r.width(), 1, ink(.12)); p->fillRect(r.right(), r.y() + 5, 1, r.height() - 10, ink(.12)); return true; }
    if (c == "header") { p->fillRect(r, sys("window")); p->fillRect(r.x(), r.bottom(), r.width(), 1, ink(.12)); return true; }
    if (c == "status") { p->fillRect(r, face); p->fillRect(r.x(), r.y(), r.width(), 1, ink(.12)); return true; }
    if (c == "rebar") { p->fillRect(r, face); return true; }
    if (c == "progress.bar") { QColor k = prim; k.setAlphaF(.24); round(QRectF(r.x(), QRectF(r).center().y() - 2, r.width(), 4), k, 2); return true; }
    if (c == "progress.chunk") { round(QRectF(r.x() - 2, QRectF(r).center().y() - 2, r.width() + 4, 4), prim, 2); return true; }
    if (c.startsWith("scrollbar.lowertrack") || c == "scrollbar.arrowbtn") { p->fillRect(r, face); return true; }
    if (c.startsWith("scrollbar.thumbbtn")) { bool v = c.endsWith("vert"); double w = s4 == 1 ? 6 : 8; QRectF q = v ? QRectF(QRectF(r).center().x() - w / 2, r.y() + 2, w, r.height() - 4) : QRectF(r.x() + 2, QRectF(r).center().y() - w / 2, r.width() - 4, w); round(q, ink(s4 == 1 ? .38 : s4 == 2 ? .48 : .6), w / 2); return true; }
    if (c.startsWith("scrollbar.gripper")) return true;
    if (c == "combobox.dropdownbutton") { tri(QRectF(r).center(), 1, ink(st == 4 ? .26 : .6)); return true; }
    if (c == "spin.up" || c == "spin.down") { if (st > 1) round(QRectF(r).adjusted(1, 1, -1, -1), ink(st == 3 ? .2 : .08), 3); tri(QRectF(r).center(), c == "spin.up" ? 0 : 1, ink(st == 4 ? .26 : .6)); return true; }
    if (c == "trackbar.track") { QColor k = prim; k.setAlphaF(.24); round(QRectF(r.x(), QRectF(r).center().y() - 1, r.width(), 2), k, 1); return true; }
    if (c == "trackbar.trackvert") { QColor k = prim; k.setAlphaF(.24); round(QRectF(QRectF(r).center().x() - 1, r.y(), 2, r.height()), k, 1); return true; }
    if (c.startsWith("trackbar.thumb")) { QPointF o = QRectF(r).center(); if (st == 2 || st == 3) { QColor k = prim; k.setAlphaF(.16); p->setBrush(k); p->drawEllipse(o, 10, 10); } p->setBrush(st == 5 ? QColor(sys("graytext")) : prim); p->drawEllipse(o, 6, 6); return true; }

    // pasek zadań: $panel #212121, aktywne okno z linią od strony ekranu
    const QColor panel(0x21, 0x21, 0x21), line(0x8a, 0xb4, 0xf8);
    if (c.startsWith("taskbar.background")) { p->fillRect(r, panel); return true; }
    if (c == "taskband::toolbar.button") { bool on = st == 3 || st >= 5; QRectF q = QRectF(r).adjusted(1, 1, -1, -1); if (st > 1) round(q, white(st == 2 ? .08 : st == 6 ? .2 : .14)); if (on) round(QRectF(q.x() + 4, q.bottom() - 2, q.width() - 8, 2), line, 1); return true; }
    if (c == "start::button") {
        QRectF q = QRectF(r).adjusted(2, 2, -1, -2); if (st > 1) round(q, white(st == 2 ? .08 : .14)); QPixmap im = bmp("start"); p->drawPixmap(int(q.x()) + 9, r.y() + (r.height() - im.height()) / 2, im);
        p->setFont(startFont()); p->setPen(Qt::white); p->drawText(r.adjusted(im.width() + 16, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, "Start"); return true;
    }
    if (c.startsWith("traynotify")) return true;

    // podgląd okna w Właściwościach ekranu
    if (c == "window.caption") { p->setClipRect(r); round(QRectF(r).adjusted(0, 0, 0, 8), sys(st == 1 ? "activecaption" : "inactivecaption")); return true; }
    if (c == "window.frameleft") { p->fillRect(r.x(), r.y(), 1, r.height(), ink(.2)); return true; }
    if (c == "window.frameright") { p->fillRect(r.right(), r.y(), 1, r.height(), ink(.2)); return true; }
    if (c == "window.framebottom") { p->fillRect(r.x(), r.bottom(), r.width(), 1, ink(.2)); return true; }
    return false;
}
}
