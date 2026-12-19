// Okna rozciągane i stałe, jak w ReactOS. Stały rozmiar mają wszystkie okna dialogowe z plików .rc, karty właściwości, Kalkulator,
// Saper, Tablica znaków i Regulacja głośności; rozciągać można te z WS_THICKFRAME: Menedżer zadań, Eksplorator, Notatnik, Paint
// i podgląd obrazów (oraz okna, których w ReactOS nie było).
// Dopasowanie stron z plików .rc do rozmiaru: układy ReactOS mają stałe współrzędne, więc przy powiększaniu
// współrzędne przechodzą przez rosnącą funkcję odcinkowo liniową. Rosną tylko odcinki zajęte przez listy, wykresy i podglądy
// (bez nich: cała szerokość pól), dzięki czemu elementy nigdy na siebie nie nachodzą, a przyciski zachowują rozmiar.
#include "ros.h"
namespace ros {
class Rescaler : public QObject {
    enum Kind { Grow, Tall, Wide, Button, Icon, VLine };
    struct Item { QPointer<QWidget> w; QRect r; Kind k; int dx = 0; };
    QWidget *h; QSize base; bool ready = false; QList<Item> it; QList<QPair<int, int>> gx, gy; int ins = -1; bool hasGrow = false;
    static Kind kind(QWidget *w) {
        QString p = w->property("rescale").toString();
        if (p == "grow" || qobject_cast<QAbstractItemView *>(w) || qobject_cast<QPlainTextEdit *>(w)) return Grow;
        if (p == "tall") return Tall;
        if (auto s = qobject_cast<QSlider *>(w)) return s->orientation() == Qt::Vertical ? Tall : Wide;
        if (qobject_cast<QPushButton *>(w) || qobject_cast<QToolButton *>(w)) return Button;
        if (auto l = qobject_cast<QLabel *>(w); l && !l->pixmap().isNull() && !l->hasScaledContents()) return Icon;
        if (auto f = qobject_cast<QFrame *>(w); f && f->frameShape() == QFrame::VLine) return VLine;
        return Wide;
    }
    static QList<QPair<int, int>> merge(QList<QPair<int, int>> l) {
        std::sort(l.begin(), l.end()); QList<QPair<int, int>> o;
        for (auto &p : l) if (!o.isEmpty() && p.first <= o.last().second) o.last().second = qMax(o.last().second, p.second); else o << p;
        return o;
    }
    static double map(const QList<QPair<int, int>> &g, int v, int extra) {
        double sum = 0, in = 0; for (auto &p : g) { sum += p.second - p.first; in += qBound(0, v - p.first, p.second - p.first); }
        return v + (sum > 0 ? extra * in / sum : 0);
    }
    void capture() {
        ready = true; QList<QPair<int, int>> ax, ay; int lo = base.width(), hi = 0;
        for (auto o : h->children()) if (auto w = qobject_cast<QWidget *>(o); w && !w->isWindow() && !qobject_cast<QSizeGrip *>(w)) {
            Item i{w, w->geometry(), kind(w)}; it << i; if (w->isHidden()) continue;
            if (i.k == Grow) { hasGrow = true; ax << qMakePair(i.r.left(), i.r.right() + 1); }
            if (i.k == Grow || i.k == Tall) ay << qMakePair(i.r.top(), i.r.bottom() + 1);
            if (i.k != VLine) { lo = qMin(lo, i.r.left()); hi = qMax(hi, i.r.right() + 1); }
        }
        gx = ax.isEmpty() ? QList<QPair<int, int>>{{qMax(0, lo), qMin(hi, base.width())}} : merge(ax); gy = merge(ay);
        // bez list: dodatkowa wysokość wchodzi nad dolny rząd przycisków
        if (gy.isEmpty()) { int top = -1, rest = 0; for (auto &i : it) if (i.k == Button && !i.w->isHidden()) top = qMax(top, i.r.top()); for (auto &i : it) if (!i.w->isHidden() && i.r.top() < top - 4) rest = qMax(rest, i.r.bottom()); if (top > 0 && h->isWindow() && rest < top) ins = top - 4; }
        // sąsiednie przyciski przesuwają się razem: do prawej, do lewej albo pośrodku
        QList<int> b; for (int i = 0; i < it.size(); i++) if (it[i].k == Button && !it[i].w->isHidden()) b << i;
        std::sort(b.begin(), b.end(), [&](int p, int q) { return it[p].r.left() < it[q].r.left(); }); QSet<int> used;
        for (int s : b) { if (used.contains(s)) continue; QList<int> c{s}; used << s; int r = it[s].r.right(); for (int j : b) if (!used.contains(j) && qAbs(it[j].r.top() - it[s].r.top()) < 6 && it[j].r.left() - r < 16) { c << j; used << j; r = it[j].r.right(); } groups << Group{c, it[s].r.left(), r + 1}; }
    }
    struct Group { QList<int> m; int l, r; }; QList<Group> groups;
    void apply() {
        if (h->layout()) return;
        if (!ready) { if (h->size().width() < base.width() || h->size().height() < base.height()) return; capture(); }
        int W = h->width(), H = h->height(), ox = 0, oy = 0;
        if (!hasGrow) { int w = qMin(W, base.width() * 8 / 5); ox = (W - w) / 2; W = w; if (gy.isEmpty()) { int v = qMin(H, base.height() * 8 / 5); oy = h->isWindow() ? (H - v) / 2 : 0; H = v; } }   // same pola: nie rozciągamy ich na cały szeroki ekran
        int ex = qMax(0, W - base.width()), ey = qMax(0, H - base.height());
        auto X = [&](int v) { return qRound(map(gx, v, ex)); }; auto Y = [&](int v) { return gy.isEmpty() ? v + (ins >= 0 && v >= ins ? ey : 0) : qRound(map(gy, v, ey)); };
        for (auto &g : groups) { double mid = (g.l + g.r) / 2.0 - base.width() / 2.0; int d = qAbs(mid) < base.width() * 0.04 ? ex / 2 : mid > 0 ? X(g.r) - g.r : X(g.l) - g.l; for (int i : g.m) it[i].dx = d; }
        for (auto &i : it) {
            if (!i.w) continue; QRect r = i.r; int x0 = X(r.left()), x1 = X(r.right() + 1), y0 = Y(r.top()), y1 = Y(r.bottom() + 1);
            bool box = qobject_cast<QGroupBox *>(i.w.data()); if (i.k != Grow && i.k != Tall && i.k != VLine && !box) { for (auto &p : gy) if (r.top() > p.first && r.top() < p.second) y0 = Y(p.first) + r.top() - p.first; y1 = y0 + r.height(); }   // obok listy: przy jej górnej krawędzi
            if (i.k == Wide && !box) for (auto &g : it) if (g.w && g.r != r && qobject_cast<QGroupBox *>(g.w.data()) && g.r.contains(r)) {   // wcięcia w ramkach grup zostają stałe
                if (r.left() - g.r.left() < 18) x0 = X(g.r.left()) + r.left() - g.r.left();
                if (g.r.right() - r.right() < 18) x1 = X(g.r.right() + 1) - (g.r.right() - r.right());
            }
            if (i.k == Button) { x0 = r.left() + i.dx; x1 = x0 + r.width(); } else if (i.k == Icon) x1 = x0 + r.width(); else if (i.k == Tall) { x0 = (x0 + x1 - r.width()) / 2; x1 = x0 + r.width(); } else if (i.k == VLine) { x0 = qMin(r.left(), base.width() - 2) + h->width() - base.width() - ox; x1 = x0 + r.width(); y1 = y0 + r.height() + H - base.height(); }
            if ((i.k == Grow || (i.k == Icon && r.width() > base.width() * 0.9)) && qAbs(r.left() + r.right() + 1 - base.width()) < base.width() * 0.08) { int s = (W - x0 - x1) / 2; x0 += s; x1 += s; }   // podgląd na środku karty zostaje na środku
            i.w->setGeometry(x0 + ox, y0 + oy, x1 - x0, y1 - y0);
        }
    }
public:
    Rescaler(QWidget *w, QSize b) : QObject(w), h(w), base(b) { w->installEventFilter(this); }
    bool eventFilter(QObject *, QEvent *e) override { if (e->type() == QEvent::Resize && (ready || h->testAttribute(Qt::WA_WState_Created))) apply(); else if (e->type() == QEvent::Show) apply(); return false; }
};
QWidget *rcPage(const char *module, const QString &id) { auto w = new QWidget; QSize s = dialogSize(module, id); fill(w, module, id); w->resize(s); w->setMinimumSize(s); new Rescaler(w, s); return w; }
// wywołuje f po każdej zmianie rozmiaru (podglądy rysowane do QPixmap)
void onResize(QWidget *w, std::function<void()> f) {
    struct F : QObject { std::function<void()> f; F(QWidget *p, std::function<void()> g) : QObject(p), f(g) {} bool eventFilter(QObject *, QEvent *e) override { if (e->type() == QEvent::Resize) f(); return false; } };
    w->installEventFilter(new F(w, f));
}
// okno o stałym rozmiarze nie daje się zmaksymalizować: kompozytor bez łatki RosWay potrafi je powiększyć (przycisk, dwuklik, przyciąganie do krawędzi)
void guardFixedWindows() {
    struct F : QObject { using QObject::QObject; bool eventFilter(QObject *o, QEvent *e) override {
        if ((e->type() != QEvent::WindowStateChange && e->type() != QEvent::Resize) || !o->isWidgetType()) return false;
        QPointer<QWidget> w = static_cast<QWidget *>(o); if (!w->isWindow() || w->minimumSize() != w->maximumSize()) return false;
        if (e->type() == QEvent::WindowStateChange) { if (w->isMaximized()) QTimer::singleShot(0, w, [w] { w->showNormal(); }); }
        else if (w->isVisible() && w->size() != w->maximumSize()) QTimer::singleShot(80, w, [w] { if (!w->isMaximized() && w->minimumSize() == w->maximumSize() && w->size() != w->maximumSize()) w->resize(w->maximumSize()); });   // przyciągnięte do krawędzi; maksymalizację cofa zmiana stanu
        return false; } };
    qApp->installEventFilter(new F(qApp));
}
}
