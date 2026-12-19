// Motywy paska zadań z RetroBar (https://github.com/dremin/RetroBar, Apache-2.0).
// tools/retrobar-import.py zamienia ich słowniki XAML na assets/retrobar/<motyw>/theme.json
// (pędzle, gradienty, obrazki, czcionki); tu pasek rysuje się z tych kluczy.
// Bez wybranego motywu (shell.conf [taskbar] skin) wszystko rysuje motyw ReactOS.
#pragma once
#include "ros.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>

class Skin {
public:
    static Skin &get() { static Skin s; return s; }
    static QString root() { return ros::dataDir() + "/retrobar"; }
    // lista motywów: {nazwa, katalog}
    static QList<QPair<QString, QString>> list() {
        QList<QPair<QString, QString>> r; QFile f(root() + "/index.json");
        if (f.open(QIODevice::ReadOnly)) for (auto v : QJsonDocument::fromJson(f.readAll()).array()) r << qMakePair(v.toObject()["name"].toString(), v.toObject()["dir"].toString());
        return r;
    }
    bool on() const { return !res.isEmpty(); }
    QString dir;
    void load(const QString &d) {
        if (d == dir) return; dir = d; res = {}; pix.clear();
        if (d.isEmpty()) return;
        QFile f(root() + "/" + d + "/theme.json");
        if (f.open(QIODevice::ReadOnly)) res = QJsonDocument::fromJson(f.readAll()).object()["resources"].toObject();
    }

    // ---- zasoby
    QJsonObject r(std::initializer_list<const char *> keys) const { for (auto k : keys) if (res.contains(k)) return res[k].toObject(); return {}; }
    bool has(std::initializer_list<const char *> keys) const { return !r(keys).isEmpty(); }
    static QColor col(const QString &s, double op = 1) { QColor c(s); c.setAlphaF(c.alphaF() * op); return c; }
    QColor color(std::initializer_list<const char *> keys, const QColor &def = {}) const {
        auto o = r(keys); if (o["type"] == "solid") return col(o["color"].toString(), o["opacity"].toDouble(1));
        if (o["type"] == "color") return col(o["value"].toString());
        if (o["type"] == "linear" || o["type"] == "radial") { auto st = o["stops"].toArray(); if (!st.isEmpty()) return col(st[st.size() / 2].toArray()[1].toString()); }
        return def;
    }
    QPixmap image(std::initializer_list<const char *> keys) const {
        auto o = r(keys); QString f = o["type"] == "bitmap" ? o["file"].toString() : o["type"] == "image" ? o["image"].toString() : QString();
        if (f.isEmpty()) return {};
        if (!pix.contains(f)) pix[f] = QPixmap(root() + "/" + dir + "/" + f);
        return pix[f];
    }
    // pędzel na prostokąt (gradienty w układzie względnym, jak w WPF)
    bool brush(std::initializer_list<const char *> keys, const QRectF &rc, QBrush &b) const {
        auto o = r(keys); QString t = o["type"].toString(); double op = o["opacity"].toDouble(1);
        if (t == "solid") { b = col(o["color"].toString(), op); return true; }
        if (t == "linear" || t == "radial") {
            QGradientStops st; for (auto s : o["stops"].toArray()) st << qMakePair(s.toArray()[0].toDouble(), col(s.toArray()[1].toString(), op));
            if (t == "linear") {
                auto s = o["start"].toArray(), e = o["end"].toArray();
                QLinearGradient g(rc.left() + s[0].toDouble() * rc.width(), rc.top() + s[1].toDouble() * rc.height(), rc.left() + e[0].toDouble() * rc.width(), rc.top() + e[1].toDouble() * rc.height());
                g.setStops(st); b = g;
            } else { QRadialGradient g(rc.center(), qMax(rc.width(), rc.height()) / 2); g.setStops(st); b = g; }
            return true;
        }
        if (t == "image") { QPixmap p = image(keys); if (p.isNull()) return false; b = QBrush(p.scaled(rc.size().toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)); b.setTransform(QTransform::fromTranslate(rc.left(), rc.top())); return true; }
        return false;
    }
    bool fill(QPainter *p, const QRectF &rc, std::initializer_list<const char *> keys, qreal radius = 0) const {
        QBrush b; if (!brush(keys, rc, b)) return false;
        if (radius > 0) { p->save(); p->setRenderHint(QPainter::Antialiasing); p->setPen(Qt::NoPen); p->setBrush(b); p->drawRoundedRect(rc, radius, radius); p->restore(); }
        else p->fillRect(rc, b);
        return true;
    }
    void line(QPainter *p, QLineF l, std::initializer_list<const char *> keys) const { QColor c = color(keys); if (!c.isValid() || !c.alpha()) return; p->setPen(c); p->drawLine(l); }
    QFont font(int pt = 8, bool bold = false) const {
        QFont f(r({"GlobalFontFamily"})["value"].toString("Tahoma")); f.setPointSize(pt); f.setBold(bold);
        if (!QFontInfo(f).exactMatch()) f.setFamilies({f.family(), "Tahoma", "Segoe UI", "DejaVu Sans"});
        return f;
    }
    // klasyczne 3D z palety motywu (ButtonFace/Highlight/Light/Shadow/DarkShadow)
    QColor face() const { return color({"ButtonFace"}, QColor(192, 192, 192)); }
    void bevel(QPainter *p, QRect rc, bool sunken) const {
        QColor hi = color({"ButtonHighlight"}, Qt::white), li = color({"ButtonLight"}, QColor(223, 223, 223)), sh = color({"ButtonShadow"}, QColor(128, 128, 128)), dk = color({"ButtonDarkShadow"}, Qt::black);
        QColor tl = sunken ? dk : hi, br = sunken ? hi : dk, tl2 = sunken ? sh : li, br2 = sunken ? li : sh;
        p->setPen(tl); p->drawLine(rc.topLeft(), rc.topRight() - QPoint(1, 0)); p->drawLine(rc.topLeft(), rc.bottomLeft() - QPoint(0, 1));
        p->setPen(br); p->drawLine(rc.bottomLeft(), rc.bottomRight()); p->drawLine(rc.topRight(), rc.bottomRight());
        rc.adjust(1, 1, -1, -1);
        p->setPen(tl2); p->drawLine(rc.topLeft(), rc.topRight() - QPoint(1, 0)); p->drawLine(rc.topLeft(), rc.bottomLeft() - QPoint(0, 1));
        p->setPen(br2); p->drawLine(rc.bottomLeft(), rc.bottomRight()); p->drawLine(rc.topRight(), rc.bottomRight());
    }
    bool modern() const { return has({"TaskButtonBackground"}); }

    // ---- części paska
    void taskbar(QPainter *p, QRect rc) const {
        if (fill(p, rc, {"TaskbarBackground", "TaskbarWindowBackground", "Taskbar.Background"})) {
            line(p, QLineF(rc.left(), rc.top() + 0.5, rc.right() + 1, rc.top() + 0.5), {"TaskbarTopBorder", "TaskbarBorder"});
            line(p, QLineF(rc.left(), rc.top() + 1.5, rc.right() + 1, rc.top() + 1.5), {"TaskbarTopInnerBorder"});
            return;
        }
        p->fillRect(rc, face());
        p->setPen(color({"ButtonLight"}, QColor(223, 223, 223))); p->drawLine(rc.left(), rc.top(), rc.right(), rc.top());
        p->setPen(color({"ButtonHighlight"}, Qt::white)); p->drawLine(rc.left(), rc.top() + 1, rc.right(), rc.top() + 1);
    }
    QPixmap startImage() const { QPixmap i = image({"StartButtonImage"}); return i.isNull() ? image({"StartButtonImageLarge"}) : i; }
    // gotowy przycisk w obrazku (kula Visty 60×46, Longhorn 78×28 z logo) czy tylko tło (XP, Noir 99×33): proporcje jednego stanu
    bool orb() const { QPixmap i = startImage(); return !i.isNull() && i.width() * 3.0 / i.height() < 2.95; }
    QString startLabel() const { return modern() && !orb() ? "start" : "Start"; }
    int startWidth(int h) const {
        QPixmap i = startImage();
        if (!i.isNull() && orb()) return qRound(i.width() * h / (i.height() / 3.0)) + 4;
        QFontMetrics fm(font(modern() ? 11 : 8, true)); int iw = modern() ? 25 : 16;
        return 6 + iw + 4 + fm.horizontalAdvance(startLabel()) + (modern() ? 22 : 8);
    }
    void start(QPainter *p, QRect rc, int state) const {   // state: 1 zwykły, 2 wskazany, 3 wciśnięty
        QPixmap i = startImage(); int row = qBound(0, state - 1, 2);
        if (!i.isNull()) {
            int rh = i.height() / 3; QRect src(0, row * rh, i.width(), rh);
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            if (orb()) { int w = qRound(i.width() * rc.height() / double(rh)); p->drawPixmap(QRect(rc.left() + 2, rc.top(), w, rc.height()), i, src); return; }
            // tło XP: lewy i prawy (zaokrąglony) brzeg bez rozciągania, środek rozciągnięty
            int L = 8, R = 14; QRect d = rc;
            p->drawPixmap(QRect(d.left(), d.top(), L, d.height()), i, QRect(src.left(), src.top(), L, rh));
            p->drawPixmap(QRect(d.left() + L, d.top(), d.width() - L - R, d.height()), i, QRect(src.left() + L, src.top(), src.width() - L - R, rh));
            p->drawPixmap(QRect(d.right() - R + 1, d.top(), R, d.height()), i, QRect(src.right() - R + 1, src.top(), R, rh));
        } else {
            p->fillRect(rc, face()); bevel(p, rc.adjusted(2, 2, -1, -2), state == 3);
        }
        QPixmap ic = image({"StartIconImage"}); int iw = modern() ? 25 : 16, ih = modern() ? 20 : 16, off = state == 3 && i.isNull() ? 1 : 0;
        int x = rc.left() + (modern() ? 8 : 6) + off;
        if (!ic.isNull()) p->drawPixmap(QRect(x, rc.top() + (rc.height() - ih) / 2 + off, iw, ih), ic);
        QFont f = font(modern() ? 11 : 8, true); f.setItalic(modern()); p->setFont(f);
        QRect tr(x + iw + 4, rc.top() + off, rc.width(), rc.height());
        if (modern()) { p->setPen(QColor(0, 0, 0, 120)); p->drawText(tr.translated(1, 1), Qt::AlignVCenter | Qt::AlignLeft, startLabel()); }
        p->setPen(modern() ? color({"StartButton.Foreground"}, Qt::white) : color({"ButtonForeground"}, Qt::black));
        if (modern() && color({"StartButton.Foreground"}) == QColor(Qt::black)) p->setPen(Qt::white);
        p->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, startLabel());
    }
    // przycisk okna; zwraca kolor tekstu
    QColor taskButton(QPainter *p, QRect rc, bool active, bool hover, bool down) const {
        if (!modern()) {
            p->fillRect(rc, face());
            if (active) {   // klasyczny aktywny: wciśnięty i „szachownica”
                QBrush dither(color({"ButtonHighlight"}, Qt::white), Qt::Dense4Pattern); p->fillRect(rc.adjusted(2, 2, -2, -2), dither);
            }
            bevel(p, rc, active || down);
            return color({"ButtonForeground"}, Qt::black);
        }
        QRectF f = QRectF(rc).adjusted(0.5, 0.5, -0.5, -0.5);
        bool pr = active || down;
        if (pr && hover) { if (!fill(p, f, {"TaskButtonBackgroundPressedHover", "TaskButtonBackgroundActiveHover", "TaskButtonBackgroundPressed", "TaskButtonBackgroundActive"}, 3)) fill(p, f, {"TaskButtonBackground"}, 3); }
        else if (pr) { if (!fill(p, f, {"TaskButtonBackgroundPressed", "TaskButtonBackgroundActive"}, 3)) fill(p, f, {"TaskButtonBackgroundHover"}, 3); }
        else if (hover) fill(p, f, {"TaskButtonBackgroundHover", "TaskButtonBackground"}, 3);
        else fill(p, f, {"TaskButtonBackground"}, 3);
        p->save(); p->setRenderHint(QPainter::Antialiasing);
        auto pick = [&](const char *base, const char *hov, const char *prs, const char *prsHov) {
            return pr && hover ? color({prsHov, prs, base}) : pr ? color({prs, base}) : hover ? color({hov, base}) : color({base});
        };
        QColor outer = pick("TaskButtonOuterBorder", "TaskButtonOuterBorderHover", "TaskButtonOuterBorderActive", "TaskButtonOuterBorderActive");
        if (outer.isValid()) {   // Vista: obramowanie zewnętrzne i wewnętrzne
            p->setPen(outer); p->setBrush(Qt::NoBrush); p->drawRoundedRect(f, 3, 3);
            QColor inner = pick("TaskButtonInnerBorder", "TaskButtonInnerBorderHover", "TaskButtonInnerBorderActive", "TaskButtonInnerBorderActive");
            if (inner.isValid()) { p->setPen(inner); p->drawRoundedRect(f.adjusted(1, 1, -1, -1), 2, 2); }
        } else {                 // XP: krawędzie osobno
            QColor t = pick("TaskButtonTopBorder", "TaskButtonTopBorderHover", "TaskButtonTopBorderPressed", "TaskButtonTopBorderPressedHover");
            QColor l = pick("TaskButtonLeftBorder", "TaskButtonLeftBorderHover", "TaskButtonLeftBorderPressed", "TaskButtonLeftBorderPressed");
            QColor rr = pick("TaskButtonRightBorder", "TaskButtonRightBorderHover", "TaskButtonRightBorderPressed", "TaskButtonRightBorderPressed");
            QColor b = pick("TaskButtonBottomBorder", "TaskButtonBottomBorderHover", "TaskButtonBottomBorderPressed", "TaskButtonBottomBorderPressed");
            p->setRenderHint(QPainter::Antialiasing, false);
            if (t.isValid()) { p->setPen(t); p->drawLine(rc.left() + 2, rc.top(), rc.right() - 2, rc.top()); }
            if (l.isValid()) { p->setPen(l); p->drawLine(rc.left(), rc.top() + 2, rc.left(), rc.bottom() - 2); }
            if (rr.isValid()) { p->setPen(rr); p->drawLine(rc.right(), rc.top() + 2, rc.right(), rc.bottom() - 2); }
            if (b.isValid()) { p->setPen(b); p->drawLine(rc.left() + 2, rc.bottom(), rc.right() - 2, rc.bottom()); }
            QColor il = pick("TaskButtonInnerLeftBorder", "TaskButtonInnerLeftBorderHover", "TaskButtonInnerLeftBorderPressed", "TaskButtonInnerLeftBorderPressedHover");
            QColor ib = pick("TaskButtonInnerBottomBorder", "TaskButtonInnerBottomBorderHover", "TaskButtonInnerBottomBorderPressed", "TaskButtonInnerBottomBorderPressedHover");
            QColor ir = pick("TaskButtonInnerRightBorder", "TaskButtonInnerRightBorderHover", "TaskButtonInnerRightBorderPressed", "TaskButtonInnerRightBorderPressedHover");
            if (il.isValid()) { p->setPen(il); p->drawLine(rc.left() + 1, rc.top() + 1, rc.left() + 1, rc.bottom() - 1); }
            if (ib.isValid()) { p->setPen(ib); p->drawLine(rc.left() + 1, rc.bottom() - 1, rc.right() - 1, rc.bottom() - 1); }
            if (ir.isValid()) { p->setPen(ir); p->drawLine(rc.right() - 1, rc.top() + 1, rc.right() - 1, rc.bottom() - 1); }
        }
        p->restore();
        QColor fg = pr ? color({"ButtonActiveForeground", "TaskButtonActive.Foreground", "ButtonForeground"}, Qt::white) : color({"ButtonForeground", "TaskButton.Foreground"}, Qt::white);
        return fg;
    }
    void tray(QPainter *p, QRect rc) const {
        if (fill(p, rc, {"TrayBackground", "Tray.Background"})) {
            line(p, QLineF(rc.left() + 0.5, rc.top(), rc.left() + 0.5, rc.bottom() + 1), {"TrayLeftBorder1"});
            line(p, QLineF(rc.left() + 1.5, rc.top(), rc.left() + 1.5, rc.bottom() + 1), {"TrayLeftBorder2"});
            return;
        }
        if (modern()) return;   // Vista: zasobnik na tle paska
        QRect s = rc.adjusted(0, 3, -2, -3);
        p->setPen(color({"ButtonShadow"}, QColor(128, 128, 128))); p->drawLine(s.topLeft(), s.topRight()); p->drawLine(s.topLeft(), s.bottomLeft());
        p->setPen(color({"ButtonHighlight"}, Qt::white)); p->drawLine(s.bottomLeft(), s.bottomRight()); p->drawLine(s.topRight(), s.bottomRight());
    }
    QColor clock() const { return color({"ClockForeground", "Clock.Foreground"}, modern() ? Qt::white : Qt::black); }

private:
    QJsonObject res; mutable QHash<QString, QPixmap> pix;
};
