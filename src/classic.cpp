// Styl klasyczny: odpowiednik DrawEdge/DrawFrameControl z win32ss. Kolory pochodzą ze schematów
// ReactOS (hivedef.inf → classic.json), kontrolki rysujemy krawędziami 3D, bez map bitowych.
#include "ros.h"
namespace ros {
static const QJsonArray &schemes() {
    static QJsonArray a = [] { QFile f(dataDir() + "/classic.json"); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray(); }();
    return a;
}
QStringList Theme::schemeNames() { QStringList r; for (auto s : schemes()) r << s.toObject()["name"].toString(); return r; }

void Theme::loadClassic(int n) {
    // kolejność COLOR_* jak w dll/cpl/desk/theme.c
    static const char *keys[] = {"scrollbar", "background", "activecaption", "inactivecaption", "menu", "window", "windowframe", "menutext", "windowtext", "captiontext", "activeborder", "inactiveborder", "appworkspace", "highlight", "highlighttext", "btnface", "btnshadow", "graytext", "btntext", "inactivecaptiontext", "btnhighlight", "dkshadow3d", "light3d", "infotext", "infobk", "buttonalternateface", "hotlight", "gradientactivecaption", "gradientinactivecaption", "menuhilight", "menubar"};
    m_name = classicName(); m_scheme = qBound(0, n, qMax(0, int(schemes().size()) - 1)); m_sec.clear(); m_img.clear();
    auto &s = m_sec["sysmetrics"]; auto c = schemes().at(m_scheme).toObject()["colors"].toArray();
    for (int i = 0; i < int(std::size(keys)) && i < c.size(); i++) { QColor k(c[i].toString()); s[keys[i]] = QString("%1 %2 %3").arg(k.red()).arg(k.green()).arg(k.blue()); }
    for (auto f : {"msgboxfont", "menufont", "icontitlefont"}) s[f] = "Tahoma, 8";
    s["captionfont"] = "Tahoma, 8, bold";
    m_sec["combobox(disabled)"]["fillcolor"] = s["btnface"]; m_sec["edit"]["bordercolor"] = s["btnshadow"];
    for (auto k : {"taskband::toolbar", "traynotify::clock"}) { m_sec[k]["textcolor"] = s["btntext"]; m_sec[k]["font"] = "Tahoma, 8"; }
}

void Theme::edge(QPainter *p, QRect r, Edge e) const {
    auto ring = [&](const char *tl, const char *br) {
        if (r.width() < 2 || r.height() < 2) return;
        p->setPen(sys(tl)); p->drawLine(r.left(), r.top(), r.right() - 1, r.top()); p->drawLine(r.left(), r.top(), r.left(), r.bottom() - 1);
        p->setPen(sys(br)); p->drawLine(r.left(), r.bottom(), r.right(), r.bottom()); p->drawLine(r.right(), r.top(), r.right(), r.bottom());
        r.adjust(1, 1, -1, -1);
    };
    p->save();
    switch (e) {
    case Raised: ring("light3d", "dkshadow3d"); ring("btnhighlight", "btnshadow"); break;
    case Button: ring("btnhighlight", "dkshadow3d"); ring("light3d", "btnshadow"); break;
    case Sunken: ring("btnshadow", "btnhighlight"); ring("dkshadow3d", "light3d"); break;
    case Pressed: ring("dkshadow3d", "btnhighlight"); ring("btnshadow", "light3d"); break;
    case ThinRaised: ring("btnhighlight", "btnshadow"); break;
    case ThinSunken: ring("btnshadow", "btnhighlight"); break;
    case Etched: ring("btnshadow", "btnhighlight"); ring("btnhighlight", "btnshadow"); break;
    }
    p->restore();
}

static void glyph(QPainter *p, const Theme &t, QRect r, const char *ch, bool on, int px = 0) {
    QFont f("Marlett"); f.setPixelSize(px ? px : qBound(8, qMin(r.width(), r.height()) - 3, 12)); p->setFont(f);
    if (!on) { p->setPen(t.sys("btnhighlight")); p->drawText(r.translated(1, 1), Qt::AlignCenter, ch); }
    p->setPen(t.sys(on ? "btntext" : "graytext")); p->drawText(r, Qt::AlignCenter, ch);
}

bool Theme::drawClassic(QPainter *p, const QRect &r, const QString &cls, int st) const {
    const QString c = cls.toLower(); const QColor face = sys("btnface");
    struct Save { QPainter *p; explicit Save(QPainter *q) : p(q) { p->save(); } ~Save() { p->restore(); } } keep(p);
    auto dither = [&](QRect q) { p->fillRect(q, face); p->fillRect(q, QBrush(sys("btnhighlight"), Qt::Dense4Pattern)); };
    auto button = [&](bool down) { p->fillRect(r, face); edge(p, r, down ? Pressed : Button); };

    if (c == "button.pushbutton") {
        p->fillRect(r, face);
        if (st == 3) { p->setPen(sys("windowframe")); p->drawRect(r.adjusted(0, 0, -1, -1)); p->setPen(sys("btnshadow")); p->drawRect(r.adjusted(1, 1, -2, -2)); }
        else if (st == 5) { p->setPen(sys("windowframe")); p->drawRect(r.adjusted(0, 0, -1, -1)); edge(p, r.adjusted(1, 1, -1, -1), Button); }
        else edge(p, r, Button);
        return true;
    }
    if (c == "toolbar.button") { if (st == 2) edge(p, r, ThinRaised); else if (st == 3 || st >= 5) { if (st >= 5) dither(r); edge(p, r, ThinSunken); } return true; }
    if (c == "button.checkbox") {
        int s = (st - 1) % 4 + 1, g = (st - 1) / 4; QRect q(r.x() + (r.width() - 13) / 2, r.y() + (r.height() - 13) / 2, 13, 13);
        p->fillRect(q, s >= 3 ? face : sys("window")); if (g == 2) dither(q); edge(p, q, Sunken);
        if (g) { p->setPen(sys(s == 4 ? "graytext" : g == 2 ? "btnshadow" : "windowtext")); for (int i = 0; i < 7; i++) { int x = q.x() + 3 + i, y = q.y() + (i < 3 ? 5 + i : 9 - i); p->drawLine(x, y, x, y + 2); } }
        return true;
    }
    if (c == "button.radiobutton") {
        int s = (st - 1) % 4 + 1; QRect q(r.x() + (r.width() - 12) / 2, r.y() + (r.height() - 12) / 2, 11, 11);
        p->setPen(Qt::NoPen); p->setBrush(s >= 3 ? face : sys("window")); p->drawEllipse(q); p->setBrush(Qt::NoBrush);
        p->setPen(sys("btnshadow")); p->drawArc(q, 45 * 16, 180 * 16); p->setPen(sys("btnhighlight")); p->drawArc(q, 225 * 16, 180 * 16);
        q.adjust(1, 1, -1, -1); p->setPen(sys("dkshadow3d")); p->drawArc(q, 45 * 16, 180 * 16); p->setPen(sys("light3d")); p->drawArc(q, 225 * 16, 180 * 16);
        if (st > 4) { QColor k = sys(s == 4 ? "graytext" : "windowtext"); QPoint o = r.topLeft() + QPoint((r.width() - 12) / 2, (r.height() - 12) / 2); p->fillRect(QRect(o.x() + 4, o.y() + 5, 4, 2), k); p->fillRect(QRect(o.x() + 5, o.y() + 4, 2, 4), k); }
        return true;
    }
    if (c == "button.groupbox") { edge(p, r, Etched); return true; }
    if (c == "tab.pane") { p->fillRect(r, face); edge(p, r, Button); return true; }
    if (c == "tab.tabitem") {
        p->fillRect(r.adjusted(1, 1, -1, 0), face); int b = r.bottom();
        p->setPen(sys("btnhighlight")); p->drawLine(r.left(), r.top() + 2, r.left(), b); p->drawPoint(r.left() + 1, r.top() + 1); p->drawLine(r.left() + 2, r.top(), r.right() - 2, r.top());
        p->setPen(sys("dkshadow3d")); p->drawLine(r.right(), r.top() + 2, r.right(), b); p->drawPoint(r.right() - 1, r.top() + 1); p->setPen(sys("btnshadow")); p->drawLine(r.right() - 1, r.top() + 2, r.right() - 1, b);
        if (st != 3) { p->setPen(sys("btnhighlight")); p->drawLine(r.left(), b, r.right(), b); }
        return true;
    }
    if (c == "treeview.glyph") {
        QRect q(r.center().x() - 4, r.center().y() - 4, 9, 9); p->fillRect(q, sys("window")); p->setPen(sys("btnshadow")); p->drawRect(q.adjusted(0, 0, -1, -1));
        p->setPen(sys("windowtext")); p->drawLine(q.x() + 2, q.y() + 4, q.x() + 6, q.y() + 4); if (st == 1) p->drawLine(q.x() + 4, q.y() + 2, q.x() + 4, q.y() + 6); return true;
    }
    if (c == "header.headeritem") { p->fillRect(r, face); edge(p, r, st == 3 ? ThinSunken : Button); return true; }
    if (c == "header") { p->fillRect(r, face); edge(p, r, Button); return true; }
    if (c == "status" || c == "rebar") { p->fillRect(r, face); return true; }
    if (c == "progress.bar") { p->fillRect(r, face); edge(p, r, ThinSunken); return true; }
    if (c == "progress.chunk") { int w = qMax(4, r.height() * 2 / 3); for (int x = r.left(); x < r.right(); x += w + 2) p->fillRect(QRect(x, r.top(), qMin(w, r.right() - x + 1), r.height()), sys("highlight")); return true; }
    if (c == "scrollbar.arrowbtn") {
        static const char *g[] = {"5", "6", "3", "4"}; int s = (st - 1) % 4 + 1; bool dn = s == 3; p->fillRect(r, face);
        if (dn) { p->setPen(sys("btnshadow")); p->drawRect(r.adjusted(0, 0, -1, -1)); } else edge(p, r, Raised);
        glyph(p, *this, dn ? r.translated(1, 1) : r, g[qBound(0, (st - 1) / 4, 3)], s != 4); return true;
    }
    if (c.startsWith("scrollbar.lowertrack")) { QColor t = sys("scrollbar"); p->fillRect(r, t); if (t == face) dither(r); return true; }
    if (c.startsWith("scrollbar.thumbbtn")) { p->fillRect(r, face); edge(p, r, Raised); return true; }
    if (c.startsWith("scrollbar.gripper")) return true;
    if (c == "combobox.dropdownbutton") { p->fillRect(r, face); if (st == 3) { p->setPen(sys("btnshadow")); p->drawRect(r.adjusted(0, 0, -1, -1)); } else edge(p, r, Raised); glyph(p, *this, st == 3 ? r.translated(1, 1) : r, "6", st != 4); return true; }
    if (c == "spin.up" || c == "spin.down") { button(st == 3); glyph(p, *this, r, c == "spin.up" ? "5" : "6", st != 4, 8); return true; }
    if (c.startsWith("trackbar.track")) { p->fillRect(r, face); edge(p, r, Sunken); return true; }
    if (c.startsWith("trackbar.thumb")) { button(false); return true; }

    // pasek zadań
    if (c == "taskband::toolbar.button") { QRect q = r.adjusted(0, 1, 0, -2); bool in = st == 3 || st >= 5; if (in) dither(q); else p->fillRect(q, face); edge(p, q, in ? Pressed : Button); return true; }
    if (c == "taskbar.backgroundbottom") { p->fillRect(r, face); p->setPen(sys("light3d")); p->drawLine(r.topLeft(), r.topRight()); p->setPen(sys("btnhighlight")); p->drawLine(r.left(), r.top() + 1, r.right(), r.top() + 1); return true; }
    if (c == "taskbar.backgroundtop") { p->fillRect(r, face); p->fillRect(r.x(), r.bottom(), r.width(), 1, sys("dkshadow3d")); p->fillRect(r.x(), r.bottom() - 1, r.width(), 1, sys("btnshadow")); return true; }
    if (c == "taskbar.backgroundleft") { p->fillRect(r, face); p->fillRect(r.right(), r.y(), 1, r.height(), sys("dkshadow3d")); p->fillRect(r.right() - 1, r.y(), 1, r.height(), sys("btnshadow")); return true; }
    if (c == "taskbar.backgroundright") { p->fillRect(r, face); p->fillRect(r.x(), r.y(), 1, r.height(), sys("light3d")); p->fillRect(r.x() + 1, r.y(), 1, r.height(), sys("btnhighlight")); return true; }
    if (c == "start::button") {
        QRect q = r.adjusted(2, 4, -1, -3); bool in = st == 3; p->fillRect(q, face); edge(p, q, in ? Pressed : Button); QPixmap im = bmp("start"); int d = in ? 1 : 0;
        p->drawPixmap(q.x() + 3 + d, q.y() + (q.height() - im.height()) / 2 + d, im); p->setFont(startFont()); p->setPen(sys("btntext")); p->drawText(q.adjusted(im.width() + 5 + d, d, 0, d), Qt::AlignVCenter | Qt::AlignLeft, "Start"); return true;
    }
    if (c == "traynotifyvert::traynotify.background") { edge(p, r.adjusted(4, 1, -4, -2), ThinSunken); return true; }
    if (c == "traynotifyhoriz::traynotify.background") { edge(p, r.adjusted(0, 4, -2, -3), ThinSunken); return true; }

    // podgląd okna w Właściwościach ekranu
    if (c == "window.caption") {
        edge(p, {r.x(), r.y(), r.width(), r.height() + 40}, Raised); QRect q = r.adjusted(3, 3, -3, 0); bool on = st == 1; QLinearGradient g(q.topLeft(), q.topRight());
        g.setColorAt(0, sys(on ? "activecaption" : "inactivecaption")); g.setColorAt(1, sys(on ? "gradientactivecaption" : "gradientinactivecaption")); p->fillRect(r.adjusted(2, 2, -2, 0), face); p->fillRect(q, g); return true;
    }
    if (c == "window.frameleft") { p->fillRect(r, face); p->fillRect(QRect(r.x(), r.y(), 1, r.height()), sys("light3d")); p->fillRect(QRect(r.x() + 1, r.y(), 1, r.height()), sys("btnhighlight")); return true; }
    if (c == "window.frameright") { p->fillRect(r, face); p->fillRect(QRect(r.right(), r.y(), 1, r.height()), sys("dkshadow3d")); p->fillRect(QRect(r.right() - 1, r.y(), 1, r.height()), sys("btnshadow")); return true; }
    if (c == "window.framebottom") { p->fillRect(r.adjusted(2, 0, -2, 0), face); p->fillRect(QRect(r.x(), r.bottom(), r.width(), 1), sys("dkshadow3d")); p->fillRect(QRect(r.x() + 1, r.bottom() - 1, r.width() - 2, 1), sys("btnshadow")); return true; }
    return false;
}
QFont Theme::startFont() const { if (materia()) { QFont f = font("sysmetrics", "captionfont"); f.setPointSize(10); return f; } QFont f("Tahoma"); f.setPointSize(9); f.setBold(true); return f; }
}
