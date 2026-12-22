// Menu Start w stylu Windows 10: wąski pasek z kontem i zasilaniem, lista programów z literami, kafelki w grupach i wyszukiwanie po wpisaniu tekstu.
// Kafelki i licznik uruchomień są w ~/.local/share/rosway/start10.json (poza katalogiem ustawień, którego zmiana wczytuje powłokę od nowa).
// Dołącza to tylko shell.cpp: korzysta z entryId, findApps, typeKey, fold i przypinania do paska.
#pragma once
#include <QCollator>
#include <QSaveFile>
#include <pwd.h>
#include <vector>
#include "motion.h"

bool start10On() { return cfg().value("start/style").toString() == "win10"; }

namespace start10 {
using namespace motion;
constexpr int Rail = 48, ListW = 272, Unit = 48, Gap = 4, ColW = 6 * Unit + 5 * Gap, HeadH = 34, RowH = 36, Pad = 12;

// ---- kolory: jak pasek zadań, a przy motywach ReactOS ciemne (domyślny wygląd Windows 10)
bool dark() { return liber::bar() >= 0 ? liber::bar() == 1 : Theme::get().flat() ? Theme::get().dark() : true; }
QColor ink(double a) { QColor c(dark() ? Qt::white : Qt::black); c.setAlphaF(a); return c; }
QColor accent() { return dark() ? QColor(0x4c, 0xc2, 0xff) : QColor(0, 0x67, 0xc0); }
QFont px(int z, bool bold = false) { QFont f = qApp->font(); f.setPixelSize(z); if (bold) f.setWeight(QFont::DemiBold); return f; }
QPixmap mono(const QString &n, const QColor &c, int z = 16) {
    QPixmap m(QString("%1/liber/%2-32.png").arg(dataDir(), n)); if (m.isNull()) return m;
    { QPainter p(&m); p.setCompositionMode(QPainter::CompositionMode_SourceIn); p.fillRect(m.rect(), c); }
    const qreal r = qApp->devicePixelRatio(); m = m.scaled(QSize(z, z) * r, Qt::KeepAspectRatio, Qt::SmoothTransformation); m.setDevicePixelRatio(r); return m;
}
void put(QPainter &p, const QIcon &i, const QRect &r) {   // ikony ReactOS mają najwyżej 48 px: większe powstają przez powiększenie
    const qreal d = p.device()->devicePixelRatioF(); QPixmap m = i.pixmap(r.size(), d); if (m.isNull()) return; QSizeF s = m.deviceIndependentSize();
    if (qMax(s.width(), s.height()) < r.width()) { m = m.scaled(r.size() * d, Qt::KeepAspectRatio, Qt::SmoothTransformation); m.setDevicePixelRatio(d); s = m.deviceIndependentSize(); }
    p.drawPixmap(QPoint(r.x() + qRound((r.width() - s.width()) / 2), r.y() + qRound((r.height() - s.height()) / 2)), m);
}

// ---- dane: programy, kafelki, licznik uruchomień
enum Size { Small, Medium, Wide, Large };
struct Tile { QString id; int size = Medium; QRect at; QPointF from; bool shown = false; };
struct Group { QString name; std::vector<Tile> tiles; QRect head, area; };
struct Data {
    QHash<QString, AppEntry> apps; std::vector<Group> groups; QHash<QString, int> uses; mutable QHash<QString, QIcon> pics;
    static QString store() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/rosway/start10.json"; }
    QIcon pic(const QString &id) const { auto i = pics.constFind(id); return i != pics.constEnd() ? *i : pics[id] = entryIcon(apps.value(id).icon); }
    bool has(const QString &id) const { for (auto &g : groups) for (auto &t : g.tiles) if (t.id == id) return true; return false; }
    void load() {
        for (auto &e : appEntries()) apps[entryId(e)] = e;
        QFile f(store()); if (f.open(QIODevice::ReadOnly)) {
            const auto o = QJsonDocument::fromJson(f.readAll()).object(); for (const QJsonValue v : o["groups"].toArray()) {
                Group g; g.name = v[QLatin1String("name")].toString(); for (const QJsonValue t : v[QLatin1String("tiles")].toArray()) if (const QString id = t[QLatin1String("id")].toString(); !id.isEmpty()) g.tiles.push_back({id, qBound(0, t[QLatin1String("size")].toInt(Medium), 3)}); if (!g.tiles.empty()) groups.push_back(g); }
            const auto u = o["uses"].toObject(); for (auto i = u.begin(); i != u.end(); ++i) uses[i.key()] = i->toInt();
            if (o.contains("groups")) return;
        }
        // pierwszy raz: programy z paska zadań i narzędzia pulpitu
        auto fill = [&](const QString &name, const QStringList &ids, std::function<int(int)> size) { Group g; g.name = name; for (auto &i : ids) { auto e = findEntry(i); if (!e || has(entryId(*e))) continue; bool dup = false; for (auto &t : g.tiles) dup |= t.id == entryId(*e); if (!dup) g.tiles.push_back({entryId(*e), size(g.tiles.size())}); } if (!g.tiles.empty()) groups.push_back(g); };
        QStringList mine = quickItems(); mine.removeAll("@desktop"); mine << "explorer" << "@browser" << "org.gnome.Calendar"; fill(TR("Na co dzień"), mine.mid(0, 9), [](int i) { return i == 0 ? Wide : Medium; });
        fill(TR("Narzędzia"), {"control", "calc", "notepad", "taskmgr", "screenshot", "mspaint", "winmine", "sndvol32", "wupdmgr"}, [](int i) { return i == 0 ? Wide : i < 5 ? Medium : Small; });
    }
    void save() const {
        QJsonArray gs; for (auto &g : groups) { QJsonArray ts; for (auto &t : g.tiles) ts << QJsonObject{{"id", t.id}, {"size", t.size}}; if (!ts.isEmpty()) gs << QJsonObject{{"name", g.name}, {"tiles", ts}}; }
        QJsonObject u; for (auto i = uses.begin(); i != uses.end(); ++i) u[i.key()] = i.value();
        QDir().mkpath(QFileInfo(store()).path()); QSaveFile f(store()); if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject{{"groups", gs}, {"uses", u}}).toJson()); f.commit(); }
    }
    void prune() { groups.erase(std::remove_if(groups.begin(), groups.end(), [](const Group &g) { return g.tiles.empty(); }), groups.end()); }
    void add(const QString &id) { if (has(id)) return; if (groups.empty()) groups.push_back({}); groups.back().tiles.push_back({id}); save(); }
    void drop(const QString &id) { for (auto &g : groups) std::erase_if(g.tiles, [&](const Tile &t) { return t.id == id; }); prune(); save(); }
};
struct Host {   // to, czego części menu potrzebują od całości
    Data d; std::function<void(const QString &)> run; std::function<void(std::function<void()>)> leave; std::function<void(const QString &, QWidget *, QPoint)> menu; std::function<void()> changed;
};

// przewijany obszar z cienkim suwakiem
QScrollArea *scroller(QWidget *in, QWidget *parent) {
    auto a = new QScrollArea(parent); a->setFrameShape(QFrame::NoFrame); a->setWidgetResizable(true); a->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); a->setFocusPolicy(Qt::NoFocus); a->setWidget(in); in->setAutoFillBackground(false); a->viewport()->setAutoFillBackground(false);
    auto rgba = [](double k) { const QColor c = ink(k); return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha()); };
    a->verticalScrollBar()->setStyleSheet(QString("QScrollBar:vertical{background:transparent;width:8px;margin:0;border:none} QScrollBar::handle:vertical{background:%1;min-height:32px;margin:0 2px;border:none} QScrollBar::handle:vertical:hover{background:%2;margin:0} QScrollBar::add-line,QScrollBar::sub-line{height:0;border:none} QScrollBar::add-page,QScrollBar::sub-page{background:transparent}").arg(rgba(.35), rgba(.55)));
    new Glide(a); return a;
}

// ---- kafelki
class Tiles : public QWidget {
    Host &h; QVariantAnimation move; double k = 1; QPointF cur{-1000, -1000}, grab; QPoint pressAt; QString down; QElapsedTimer shifted; QTimer edge; QLineEdit *name; int naming = -1; bool fresh = false;
public:
    QString drag, sel; int cols = 2;
    explicit Tiles(Host &x) : h(x), name(new QLineEdit(this)) {
        setMouseTracking(true); setAccessibleName(TR("Kafelki")); move.setDuration(260); move.setEasingCurve(metroCurve()); move.setStartValue(0.0); move.setEndValue(1.0); connect(&move, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { k = v.toDouble(); update(); });
        shifted.start(); edge.setInterval(16); connect(&edge, &QTimer::timeout, this, [this] { autoScroll(); }); name->hide(); name->setMaxLength(40); name->setAccessibleName(TR("Nazwa grupy")); name->installEventFilter(this); connect(name, &QLineEdit::editingFinished, this, [this] { endName(true); });
    }
    static QSize span(int s) { return s == Small ? QSize(1, 1) : s == Medium ? QSize(2, 2) : s == Wide ? QSize(4, 2) : QSize(4, 4); }
    Tile *tile(const QString &id) { for (auto &g : h.d.groups) for (auto &t : g.tiles) if (t.id == id && t.shown) return &t; return nullptr; }
    QRect rectOf(const QString &id) { auto t = tile(id); return t ? t->at : QRect(); }
    void arrange(bool anim) {   // grupy trafiają do najkrótszej kolumny, kafelki na pierwsze wolne miejsce
        for (auto &g : h.d.groups) for (auto &t : g.tiles) t.from = spot(t); QList<int> y(qMax(1, cols), 0);
        for (auto &g : h.d.groups) {
            bool any = false; for (auto &t : g.tiles) any |= t.shown = h.d.apps.contains(t.id); if (!any) { g.head = g.area = {}; continue; }
            const int c = std::min_element(y.begin(), y.end()) - y.begin(), x0 = Pad + c * (ColW + Pad), y0 = y[c] + HeadH; std::vector<std::array<bool, 6>> used; int bottom = 0;
            auto free = [&](int r, int x, QSize s) { if (x + s.width() > 6) return false; for (int i = r; i < r + s.height(); i++) for (int j = x; j < x + s.width(); j++) if (i < int(used.size()) && used[i][j]) return false; return true; };
            for (auto &t : g.tiles) if (t.shown) {
                const QSize s = span(t.size); const int step = t.size == Small ? 1 : 2; int r = 0, x = 0; for (;; r += step) { bool ok = false; for (x = 0; x < 6; x += step) if (free(r, x, s)) { ok = true; break; } if (ok) break; }
                while (int(used.size()) < r + s.height()) used.push_back({}); for (int i = r; i < r + s.height(); i++) for (int j = x; j < x + s.width(); j++) used[i][j] = true;
                t.at = QRect(x0 + x * (Unit + Gap), y0 + r * (Unit + Gap), s.width() * (Unit + Gap) - Gap, s.height() * (Unit + Gap) - Gap); bottom = qMax(bottom, r + s.height());
            }
            g.head = QRect(x0, y[c], ColW, HeadH); g.area = QRect(x0, y0, ColW, bottom * (Unit + Gap)); y[c] = y0 + g.area.height() + 6;
        }
        setMinimumHeight(*std::max_element(y.begin(), y.end()) + (drag.isEmpty() ? 8 : 90)); move.stop();
        for (auto &g : h.d.groups) for (auto &t : g.tiles) if (t.from.isNull()) t.from = t.at.topLeft();
        if (anim && animationsOn() && isVisible()) { k = 0; move.start(); } else k = 1; update();
    }
    // przeciąganie; begin z listy programów dokłada nowy kafelek
    void begin(const QString &id, QPointF at, QPointF hold) { cur = at; grab = hold; drag = id; down.clear(); sel.clear(); fresh = false; arrange(false); edge.start(); setCursor(Qt::ClosedHandCursor); }
    void beginNew(const QString &id, QPointF at) { h.d.groups.push_back({{}, {{id}}}); begin(id, at, {50, 50}); fresh = true; }
    void dragTo(QPointF p) {
        cur = p; update(); if (drag.isEmpty() || shifted.elapsed() < 130) return; auto t = tile(drag); if (!t || t->at.contains(p.toPoint())) return; auto &gs = h.d.groups; int sg = -1, si = -1, tg = -1, ti = -1;
        for (int g = 0; g < int(gs.size()); g++) for (int i = 0; i < int(gs[g].tiles.size()); i++) { auto &x = gs[g].tiles[i]; if (x.id == drag) { sg = g; si = i; } else if (x.shown && x.at.adjusted(-2, -2, 2, 2).contains(p.toPoint())) { tg = g; ti = i; } }
        if (sg < 0) return; const Tile me = gs[sg].tiles[si];
        if (tg < 0) {
            for (int g = 0; g < int(gs.size()); g++) if (gs[g].head.united(gs[g].area).adjusted(-Pad / 2, 0, Pad / 2, 0).contains(p.toPoint())) { tg = g; ti = gs[g].tiles.size(); }
            if (tg < 0) { if (gs[sg].tiles.size() == 1 && sg == int(gs.size()) - 1) return; gs[sg].tiles.erase(gs[sg].tiles.begin() + si); gs.push_back({{}, {me}}); h.d.prune(); shifted.start(); arrange(true); return; }   // puste miejsce: nowa grupa
            if (tg == sg && si == int(gs[sg].tiles.size()) - 1) return; if (tg == sg) ti--;
        }
        gs[sg].tiles.erase(gs[sg].tiles.begin() + si); gs[tg].tiles.insert(gs[tg].tiles.begin() + qBound(0, ti, int(gs[tg].tiles.size())), me); h.d.prune(); shifted.start(); arrange(true);
    }
    void finish(bool keep) {
        if (drag.isEmpty()) return; const QString id = drag; const bool nu = fresh; if (auto t = tile(id)) t->at.moveTopLeft((cur - grab).toPoint()); drag.clear(); fresh = false; edge.stop(); unsetCursor();
        if (nu && !keep) { for (auto &g : h.d.groups) std::erase_if(g.tiles, [&](const Tile &t) { return t.id == id; }); h.d.prune(); } k = 1; arrange(true); h.d.save();
    }
    void select(const QString &id) { sel = id; if (!id.isEmpty()) if (auto a = qobject_cast<QScrollArea *>(parentWidget() ? parentWidget()->parentWidget() : nullptr)) { const QRect r = rectOf(id); a->ensureVisible(r.center().x(), r.center().y(), 0, r.height() / 2 + HeadH); } update(); }
    QString first() { for (auto &g : h.d.groups) for (auto &t : g.tiles) if (t.shown) return t.id; return {}; }
    QString next(int key) {   // najbliższy kafelek w danym kierunku; pusty: koniec
        const QRect a = rectOf(sel); QString best; double score = 1e9; for (auto &g : h.d.groups) for (auto &t : g.tiles) {
            if (!t.shown || t.id == sel) continue; const QRect b = t.at; const bool hor = key == Qt::Key_Left || key == Qt::Key_Right; int d = key == Qt::Key_Left ? a.left() - b.right() : key == Qt::Key_Right ? b.left() - a.right() : key == Qt::Key_Up ? a.top() - b.bottom() : b.top() - a.bottom(); if (d < 0) continue;
            const int lo = hor ? qMax(a.top(), b.top()) - qMin(a.bottom(), b.bottom()) : qMax(a.left(), b.left()) - qMin(a.right(), b.right()), off = hor ? qAbs(a.center().y() - b.center().y()) : qAbs(a.center().x() - b.center().x()); const double s = d + qMax(0, lo) * 4 + off * .2; if (s < score) { score = s; best = t.id; } }
        return best;
    }
    void endName(bool keep) { if (naming < 0) return; const int g = naming; naming = -1; name->hide(); if (keep && g < int(h.d.groups.size())) { h.d.groups[g].name = name->text().trimmed(); h.d.save(); } if (window()) window()->setFocus(); update(); }
private:
    QPointF spot(const Tile &t) const { return t.at.isNull() ? QPointF() : k >= 1 ? QPointF(t.at.topLeft()) : t.from + (QPointF(t.at.topLeft()) - t.from) * k; }
    QString hit(QPoint p) { for (auto &g : h.d.groups) for (auto &t : g.tiles) if (t.shown && t.at.contains(p)) return t.id; return {}; }
    void autoScroll() { auto a = qobject_cast<QScrollArea *>(parentWidget()->parentWidget()); if (!a) return; const double y = cur.y() - a->verticalScrollBar()->value(); const int d = y < 36 ? -8 : y > a->viewport()->height() - 36 ? 8 : 0; if (!d) return; auto b = a->verticalScrollBar(); const int was = b->value(); b->setValue(was + d); if (b->value() != was) dragTo(cur + QPointF(0, b->value() - was)); }
    void face(QPainter &p, const Tile &t, QRectF r, bool lift) {
        const QPointF c = r.center(); const bool press = t.id == down && drag.isEmpty(); p.save(); if (press) { p.translate(c); p.scale(.97, .97); p.translate(-c); }
        if (lift) p.fillRect(r, dark() ? QColor(58, 58, 62, 240) : QColor(250, 250, 250, 240)); p.fillRect(r, ink(dark() ? .085 : .07));
        if (r.contains(cur) && !lift && drag.isEmpty()) p.fillRect(r, ink(.05));
        if (drag.isEmpty()) { QRadialGradient g(cur, 130); g.setColorAt(0, ink(.42)); g.setColorAt(1, ink(0)); p.setPen(QPen(QBrush(g), 1)); p.setBrush(Qt::NoBrush); p.drawRect(r.adjusted(.5, .5, -.5, -.5)); }   // krawędzie rozjaśnia kursor
        if (t.id == sel) { p.setPen(QPen(ink(.95), 2)); p.setBrush(Qt::NoBrush); p.drawRect(r.adjusted(1, 1, -1, -1)); }
        const int z = t.size == Small ? 24 : t.size == Large ? 72 : 36; const double lift2 = t.size == Small ? 0 : 6; put(p, h.d.pic(t.id), QRect(qRound(c.x() - z / 2.0), qRound(c.y() - z / 2.0 - lift2), z, z));
        if (t.size != Small) { p.setFont(px(12)); p.setPen(ink(.95)); p.drawText(r.adjusted(8, 0, -6, -6), Qt::AlignLeft | Qt::AlignBottom, p.fontMetrics().elidedText(h.d.apps.value(t.id).name, Qt::ElideRight, int(r.width()) - 14)); }
        p.restore();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::SmoothPixmapTransform); const Tile *held = nullptr;
        for (int i = 0; i < int(h.d.groups.size()); i++) { auto &g = h.d.groups[i]; if (g.head.isNull()) continue; const bool on = g.head.contains(cur.toPoint()) && drag.isEmpty(); if (i != naming && (on || !g.name.isEmpty())) { p.setFont(px(13, true)); p.setPen(ink(g.name.isEmpty() ? .55 : on ? 1 : .86)); p.drawText(g.head.adjusted(4, 0, 0, -2), Qt::AlignVCenter, p.fontMetrics().elidedText(g.name.isEmpty() ? TR("Nazwij grupę") : g.name, Qt::ElideRight, ColW - 8)); }
            for (auto &t : g.tiles) { if (!t.shown) continue; if (t.id == drag) { held = &t; p.setPen(QPen(ink(.35), 1, Qt::DashLine)); p.setBrush(Qt::NoBrush); p.drawRect(QRectF(t.at).adjusted(.5, .5, -.5, -.5)); continue; } face(p, t, QRectF(spot(t), t.at.size()), false); } }
        if (held) face(p, *held, QRectF(cur - grab, held->at.size()), true);
        if (h.d.groups.empty()) { p.setFont(px(13)); p.setPen(ink(.6)); p.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, TR("Przeciągnij tu programy z listy, aby je przypiąć.")); }
    }
    void leaveEvent(QEvent *) override { if (drag.isEmpty()) { cur = {-1000, -1000}; update(); } }
    bool eventFilter(QObject *o, QEvent *e) override {   // Enter i Esc kończą nazwę, a nie działają na całe menu
        if (o == name && e->type() == QEvent::KeyPress) if (const int k = static_cast<QKeyEvent *>(e)->key(); k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Escape) { endName(k != Qt::Key_Escape); return true; } return QWidget::eventFilter(o, e);
    }
    void mousePressEvent(QMouseEvent *e) override { if (naming >= 0) endName(true); if (e->button() != Qt::LeftButton) return; pressAt = e->position().toPoint(); down = hit(pressAt); sel.clear(); update(); }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!drag.isEmpty()) return dragTo(e->position()); cur = e->position(); if (!down.isEmpty() && (e->buttons() & Qt::LeftButton) && (cur.toPoint() - pressAt).manhattanLength() >= QApplication::startDragDistance()) { const QString id = down; begin(id, cur, QPointF(pressAt - rectOf(id).topLeft())); } update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton) return; if (!drag.isEmpty()) return finish(true); const QString id = down; down.clear(); update(); const QPoint p = e->position().toPoint(); if (!id.isEmpty()) { if (hit(p) == id) h.run(id); return; }
        for (int i = 0; i < int(h.d.groups.size()); i++) if (h.d.groups[i].head.contains(p) && h.d.groups[i].head.contains(pressAt)) { naming = i; name->setGeometry(h.d.groups[i].head.adjusted(0, 3, 0, -5)); name->setText(h.d.groups[i].name); name->setPlaceholderText(TR("Nazwij grupę")); name->show(); name->setFocus(); name->selectAll(); update(); return; }
    }
    void contextMenuEvent(QContextMenuEvent *e) override { if (!drag.isEmpty()) return; const QString id = hit(e->pos()); down.clear(); if (!id.isEmpty()) h.menu(id, this, e->pos()); }
};

// ---- lista programów z literami; kliknięcie litery pokazuje siatkę liter
class Apps : public QWidget {
    struct Row { int y, h; QString id, head; bool letter; };
    Host &h; QList<Row> rows; int hot = -1, down = -1; QPoint pressAt; bool out = false;
public:
    int sel = -1; Tiles *tiles = nullptr; std::function<void()> letters;
    explicit Apps(Host &x) : h(x) { setMouseTracking(true); setAccessibleName(TR("Lista programów")); build(); }
    static QString letterOf(const QString &n) { const QChar c = n.isEmpty() ? QChar('&') : n[0].toUpper(); return c.isLetter() ? QString(c) : c.isDigit() ? "#" : "&"; }
    static QCollator order() { QCollator c(english() ? QLocale(QLocale::English) : QLocale(QLocale::Polish)); c.setNumericMode(true); c.setCaseSensitivity(Qt::CaseInsensitive); return c; }
    void build() {
        rows.clear(); sel = hot = -1; int y = 4; auto add = [&](const QString &id, const QString &head, bool letter) { rows << Row{y, RowH, id, head, letter}; y += RowH; };
        // ostatnio dodane: pliki z ostatniego tygodnia, o ile nie jest to hurtowa instalacja całego systemu
        QList<std::pair<QDateTime, QString>> nu; const auto week = QDateTime::currentDateTime().addDays(-7); for (auto i = h.d.apps.cbegin(); i != h.d.apps.cend(); ++i) { const QFileInfo f(QFileInfo(i->file).canonicalFilePath()); auto t = f.birthTime(); if (!t.isValid()) t = f.metadataChangeTime(); if (t > week) nu << std::pair(t, i.key()); }
        if (!nu.isEmpty() && nu.size() <= 12) { std::sort(nu.begin(), nu.end(), [](auto &a, auto &b) { return a.first > b.first; }); add({}, TR("Ostatnio dodane"), false); for (auto &n : nu.mid(0, 3)) add(n.second, {}, false); }
        QList<std::pair<int, QString>> top; for (auto i = h.d.uses.cbegin(); i != h.d.uses.cend(); ++i) if (i.value() > 1 && h.d.apps.contains(i.key())) top << std::pair(i.value(), i.key());
        if (!top.isEmpty()) { std::sort(top.begin(), top.end(), [](auto &a, auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; }); add({}, TR("Najczęściej używane"), false); for (auto &n : top.mid(0, 6)) add(n.second, {}, false); }
        const QCollator c = order(); QStringList ids = h.d.apps.keys(); auto rank = [&](const QString &i) { const QString l = letterOf(h.d.apps[i].name); return l == "&" ? 0 : l == "#" ? 1 : 2; };
        std::sort(ids.begin(), ids.end(), [&](auto &a, auto &b) { const int x = rank(a), z = rank(b); if (x != z) return x < z; const int l = c.compare(letterOf(h.d.apps[a].name), letterOf(h.d.apps[b].name)); if (l) return l < 0; const int n = c.compare(h.d.apps[a].name, h.d.apps[b].name); return n ? n < 0 : a < b; });
        QString last; for (auto &i : ids) { const QString l = letterOf(h.d.apps[i].name); if (l != last) add({}, last = l, true); add(i, {}, false); } setMinimumHeight(y + 8); update();
    }
    QStringList present() const { QStringList l; for (auto &r : rows) if (r.letter) l << r.head; return l; }
    QScrollArea *area() const { return qobject_cast<QScrollArea *>(parentWidget()->parentWidget()); }
    void jump(const QString &l) { for (auto &r : rows) if (r.letter && r.head == l) area()->verticalScrollBar()->setValue(r.y - 4); }
    void step(int d) {   // strzałki, z pominięciem nagłówków
        int i = sel; if (i < 0) { const int top = area()->verticalScrollBar()->value(); for (i = 0; i < rows.size() - 1 && rows[i].y < top; i++) {} i -= d > 0 ? 1 : 0; } int left = qAbs(d); const int s = d > 0 ? 1 : -1; int good = sel;
        while (left > 0) { i += s; if (i < 0 || i >= rows.size()) break; if (!rows[i].id.isEmpty()) { good = i; left--; } } select(good);
    }
    void select(int i) { sel = i; if (i >= 0) { area()->ensureVisible(0, rows[i].y + RowH / 2, 0, RowH + 10); if (i == 1) area()->verticalScrollBar()->setValue(0); } update(); }
    QString selected() const { return sel >= 0 && sel < rows.size() ? rows[sel].id : QString(); }
    QRect rowRect(int i) const { return i >= 0 && i < rows.size() ? QRect(0, rows[i].y, width(), rows[i].h) : QRect(); }
private:
    int hit(QPoint p) const { for (int i = 0; i < rows.size(); i++) if (rowRect(i).contains(p)) return i; return -1; }
    void paintEvent(QPaintEvent *e) override {
        QPainter p(this); p.setRenderHint(QPainter::SmoothPixmapTransform); const bool quiet = tiles && !tiles->drag.isEmpty();
        for (int i = 0; i < rows.size(); i++) {
            const QRect r = rowRect(i); if (!r.intersects(e->rect())) continue; auto &w = rows[i]; const bool act = !w.id.isEmpty() || w.letter;
            if (i == hot && act && !quiet) p.fillRect(r, ink(i == down ? .16 : .09)); if (i == sel) { p.setPen(QPen(ink(.95), 2)); p.setBrush(Qt::NoBrush); p.drawRect(r.adjusted(1, 1, -1, -1)); }
            if (w.id.isEmpty()) { p.setFont(px(w.letter ? 14 : 12, w.letter)); p.setPen(ink(.92)); p.drawText(r.adjusted(12, 0, 0, 0), Qt::AlignVCenter, w.head); continue; }
            put(p, h.d.pic(w.id), QRect(8, r.y() + 6, 24, 24)); p.setFont(px(13)); p.setPen(ink(.95)); p.drawText(r.adjusted(44, 0, -8, 0), Qt::AlignVCenter, p.fontMetrics().elidedText(h.d.apps.value(w.id).name, Qt::ElideRight, r.width() - 52));
        }
    }
    void leaveEvent(QEvent *) override { hot = -1; update(); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() != Qt::LeftButton) return; pressAt = e->position().toPoint(); down = hot = hit(pressAt); sel = -1; out = false; update(); }
    void mouseMoveEvent(QMouseEvent *e) override {
        const QPoint p = e->position().toPoint(); if (out) return tiles->dragTo(tiles->mapFrom(window(), mapTo(window(), p))); hot = hit(p); update();
        if (down >= 0 && tiles && (e->buttons() & Qt::LeftButton) && (p - pressAt).manhattanLength() >= 2 * QApplication::startDragDistance()) { const QString id = rows[down].id; down = -1; if (id.isEmpty() || h.d.has(id)) return; out = true; tiles->beginNew(id, tiles->mapFrom(window(), mapTo(window(), p))); }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton) return; const QPoint p = e->position().toPoint(); if (out) { out = false; auto v = tiles->parentWidget(); tiles->finish(v->rect().contains(v->mapFrom(window(), mapTo(window(), p)))); h.changed(); return; }
        const int i = down; down = -1; update(); if (i < 0 || hit(p) != i) return; if (rows[i].letter) letters(); else if (!rows[i].id.isEmpty()) h.run(rows[i].id);
    }
    void contextMenuEvent(QContextMenuEvent *e) override { const int i = hit(e->pos()); down = -1; if (i >= 0 && !rows[i].id.isEmpty() && !out) h.menu(rows[i].id, this, e->pos()); }
};
class Letters : public QWidget {   // skok do litery
    QStringList all, have; int hot = -1; static constexpr int Z = 56;
public:
    std::function<void(QString)> pick;
    explicit Letters(QWidget *p) : QWidget(p) { setMouseTracking(true); hide(); setAccessibleName(TR("Skok do litery")); }
    void open(const QStringList &h) { have = h; all = QStringList{"&", "#"}; QStringList a; for (char c = 'A'; c <= 'Z'; c++) a << QString(QChar(c)); for (auto &x : h) if (!a.contains(x) && !all.contains(x)) a << x; const QCollator c = Apps::order(); std::sort(a.begin(), a.end(), [&](auto &x, auto &y) { return c.compare(x, y) < 0; }); all += a; hot = -1; show(); raise(); }
private:
    int zy() const { return qMin(Z, (height() - 16) / qMax(1, int((all.size() + 3) / 4))); }
    QRect cell(int i) const { return QRect((width() - 4 * Z) / 2 + (i % 4) * Z, 8 + i / 4 * zy(), Z, zy()); }
    int hit(QPoint p) const { for (int i = 0; i < all.size(); i++) if (cell(i).contains(p)) return i; return -1; }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.setFont(px(19)); for (int i = 0; i < all.size(); i++) { const bool on = have.contains(all[i]); if (i == hot && on) p.fillRect(cell(i).adjusted(2, 2, -2, -2), ink(.12)); p.setPen(ink(on ? .95 : .28)); p.drawText(cell(i), Qt::AlignCenter, all[i]); } }
    void mouseMoveEvent(QMouseEvent *e) override { hot = hit(e->position().toPoint()); update(); }
    void mouseReleaseEvent(QMouseEvent *e) override { const int i = hit(e->position().toPoint()); if (i >= 0 && !have.contains(all[i])) return; pick(i < 0 ? QString() : all[i]); }
};

// ---- pasek z lewej: przycisk rozwijania, konto, foldery, ustawienia, zasilanie
class Side : public QWidget {
    struct Item { QString id, name; }; QList<Item> items; int hot = -1; QTimer wait; Fade wide{this, 200}; QPixmap face; QString who;
public:
    int sel = -1; static constexpr int Open = 256; std::function<void(QString, QRect)> act;
    explicit Side(QWidget *p) : QWidget(p) {
        setMouseTracking(true); setAccessibleName(TR("Konto i zasilanie")); QString login; if (auto *u = getpwuid(getuid())) { login = QString::fromLocal8Bit(u->pw_name); who = QString::fromLocal8Bit(u->pw_gecos).section(',', 0, 0); } if (who.isEmpty()) who = login;
        for (auto &f : {QDir::homePath() + "/.face", "/var/lib/AccountsService/icons/" + login}) { QImageReader r(f); r.setDecideFormatFromContent(true); r.setAutoTransform(true); if (const QImage i = r.read(); !i.isNull()) { face = QPixmap::fromImage(i.scaled(72, 72, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)); break; } }
        items = {{"menu", TR("START")}, {"user", who}, {"docs", TR("Dokumenty")}, {"pics", TR("Obrazy")}, {"control", TR("Ustawienia")}, {"power", TR("Zasilanie")}};
        wait.setSingleShot(true); wait.setInterval(700); connect(&wait, &QTimer::timeout, this, [this] { if (hot > 0) expand(true); }); connect(&wide.a, &QVariantAnimation::valueChanged, this, [this] { fit(); });
    }
    void fit() { resize(Rail + qRound((Open - Rail) * wide.v), height()); }
    void expand(bool on) { wait.stop(); QToolTip::hideText(); wide.to(on); if (!animationsOn()) fit(); }
    bool expanded() const { return wide.goal > 0; } int count() const { return items.size(); } void trigger(int i) { if (i == 0) expand(!expanded()); else act(items[i].id, cell(i)); }
    QRect cell(int i) const { return QRect(0, i == 0 ? 0 : height() - (items.size() - i) * 48, width(), 48); }
private:
    int hit(QPoint p) const { for (int i = 0; i < items.size(); i++) if (cell(i).contains(p)) return i; return -1; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform); if (wide.v > 0) { p.fillRect(rect(), dark() ? QColor(43, 43, 46, qRound(255 * qMin(1.0, wide.v * 3))) : QColor(230, 230, 232, qRound(255 * qMin(1.0, wide.v * 3)))); }
        for (int i = 0; i < items.size(); i++) {
            const QRect r = cell(i); if (i == hot) p.fillRect(r, ink(.1)); if (i == sel) { p.setPen(QPen(ink(.95), 2)); p.setBrush(Qt::NoBrush); p.drawRect(r.adjusted(1, 1, -1, -1)); } const QPointF c(24, r.center().y() + .5); const QString &id = items[i].id; p.setPen(QPen(ink(.95), 1.2)); p.setBrush(Qt::NoBrush);
            if (id == "menu") for (int k = -1; k < 2; k++) p.drawLine(QPointF(c.x() - 8, c.y() + k * 5), QPointF(c.x() + 8, c.y() + k * 5));
            else if (id == "user") {
                const QRectF o(c.x() - 12, c.y() - 12, 24, 24); if (!face.isNull()) { QPainterPath q; q.addEllipse(o); p.save(); p.setClipPath(q); p.drawPixmap(o, face, QRectF((face.width() - 72) / 2.0, (face.height() - 72) / 2.0, 72, 72)); p.restore(); }
                else { p.setPen(Qt::NoPen); p.setBrush(accent()); p.drawEllipse(o); p.setPen(dark() ? Qt::black : Qt::white); p.setFont(px(12, true)); p.drawText(o, Qt::AlignCenter, who.left(1).toUpper()); }
            } else if (id == "docs") { QPainterPath q; q.moveTo(c + QPointF(-6, -8)); q.lineTo(c + QPointF(2, -8)); q.lineTo(c + QPointF(6, -4)); q.lineTo(c + QPointF(6, 8)); q.lineTo(c + QPointF(-6, 8)); q.closeSubpath(); p.drawPath(q); p.drawPolyline(QPolygonF({c + QPointF(2, -8), c + QPointF(2, -4), c + QPointF(6, -4)})); }
            else p.drawPixmap(QPointF(c.x() - 9, c.y() - 9), mono(id == "pics" ? "rw_image" : id == "control" ? "rw_settings" : "rw_power", ink(.95), 18));
            if (wide.v > .3) { p.setOpacity((wide.v - .3) / .7); p.setPen(ink(.95)); p.setFont(px(13, i == 0)); p.drawText(QRect(56, r.y(), Open - 64, r.height()), Qt::AlignVCenter, p.fontMetrics().elidedText(items[i].name, Qt::ElideRight, Open - 68)); p.setOpacity(1); }
        }
    }
    bool event(QEvent *e) override { if (e->type() == QEvent::ToolTip) { const int i = hit(static_cast<QHelpEvent *>(e)->pos()); if (i > 0 && !expanded()) QToolTip::showText(static_cast<QHelpEvent *>(e)->globalPos(), items[i].name, this); return true; } return QWidget::event(e); }
    void leaveEvent(QEvent *) override { hot = -1; if (!QApplication::activePopupWidget() || QApplication::activePopupWidget() == window()) expand(false); update(); }
    void mousePressEvent(QMouseEvent *) override { wait.stop(); }
    void mouseMoveEvent(QMouseEvent *e) override { const int i = hit(e->position().toPoint()); if (i != hot) { hot = i; if (i > 0 && !expanded()) wait.start(); else wait.stop(); update(); } }
    void mouseReleaseEvent(QMouseEvent *e) override { const int i = hit(e->position().toPoint()); if (e->button() == Qt::LeftButton && i >= 0) trigger(i); }
};

// ---- wyniki wyszukiwania: lista z lewej, szczegóły najlepszego albo zaznaczonego z prawej
class Found : public QWidget {
    struct Hit { QString id, name, kind; QIcon pic; std::function<void()> go; QRect at; }; struct Act { QString text; std::function<void()> go; QRect at; };
    Host &h; QList<Hit> hits; QList<std::pair<QString, int>> heads; QList<Act> acts; QPoint cur{-1, -1}; QString q; int rightX() const { return qMin(340, width() * 45 / 100); }
public:
    int sel = 0; Found(Host &x, QWidget *p) : QWidget(p), h(x) { setMouseTracking(true); hide(); setAccessibleName(TR("Wyniki wyszukiwania")); }
    void search(const QString &text) {
        q = text.trimmed(); hits.clear(); sel = 0; const QString f = fold(q); for (auto e : findApps(q).mid(0, 8)) { const QString id = entryId(*e); hits << Hit{id, e->name, TR("Aplikacja"), h.d.pic(id), [this, id] { h.run(id); }, {}}; }
        int n = 0; if (!f.isEmpty()) for (auto &c : controlItems()) if (c.why.isEmpty() && fold(c.name).contains(f) && n++ < 5) hits << Hit{{}, c.name, TR("Ustawienia"), c.icon, [this, cmd = c.cmd] { h.leave([cmd] { launch(cmd); }); }, {}};
        if (const QString cmd = q.section(' ', 0, 0); !cmd.isEmpty() && !cmd.contains('/') && !QStandardPaths::findExecutable(cmd).isEmpty()) hits << Hit{{}, q, TR("Uruchom polecenie"), icon("shell25"), [this, t = q] { h.leave([t] { launch(t); }); }, {}};
        lay();
    }
    void step(int d) { if (hits.isEmpty()) return; sel = qBound(0, sel + d, int(hits.size()) - 1); lay(); } void go() { if (sel < hits.size()) { auto f = hits[sel].go; f(); } } void refresh() { lay(); }
private:
    void lay() {
        heads.clear(); acts.clear(); int y = 8; const int w = rightX() - 16; QString last; for (int i = 0; i < hits.size(); i++) { const QString k = i == 0 ? TR("Najlepsze dopasowanie") : hits[i].kind == TR("Aplikacja") ? TR("Aplikacje") : hits[i].kind; if (k != last) { heads << std::pair(last = k, y); y += 30; } const int z = i ? 40 : 64; hits[i].at = QRect(8, y, w, z); y += z; }
        if (sel < hits.size()) {
            const Hit &t = hits[sel]; QList<Act> a{{TR("Otwórz"), t.go, {}}}; if (const QString id = t.id; !id.isEmpty()) {
                a << Act{h.d.has(id) ? TR("Odepnij od menu Start") : TR("Przypnij do menu Start"), [this, id] { if (h.d.has(id)) h.d.drop(id); else h.d.add(id); h.changed(); lay(); }, {}};
                a << Act{pinned(id) ? TR("Odepnij z paska zadań") : TR("Przypnij do paska zadań"), [this, id] { if (pinned(id)) unpin(id); else pin(id); lay(); }, {}}; }
            int ay = 8 + 190; for (auto &x : a) { x.at = QRect(rightX() + 12, ay, width() - rightX() - 24, 38); ay += 38; } acts = a;
        }
        update();
    }
    void resizeEvent(QResizeEvent *) override { lay(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::SmoothPixmapTransform); if (hits.isEmpty()) { p.setFont(px(14)); p.setPen(ink(.7)); p.drawText(rect().adjusted(20, 24, -20, 0), Qt::AlignTop | Qt::AlignHCenter | Qt::TextWordWrap, TR("Brak wyników dla „%1”").arg(q)); return; }
        p.setFont(px(12, true)); p.setPen(ink(.8)); for (auto &[t, y] : heads) p.drawText(QRect(16, y, rightX() - 24, 28), Qt::AlignVCenter, t);
        for (int i = 0; i < hits.size(); i++) { auto &t = hits[i]; const int z = i ? 24 : 40; if (i == sel) p.fillRect(t.at, ink(.13)); else if (t.at.contains(cur)) p.fillRect(t.at, ink(.07)); put(p, t.pic, QRect(t.at.x() + 10, t.at.center().y() - z / 2 + 1, z, z)); const int x = t.at.x() + z + 22; const QRect r(x, t.at.y(), t.at.right() - x - 4, t.at.height());
            p.setFont(px(i ? 13 : 15)); p.setPen(ink(.96)); const QString s = p.fontMetrics().elidedText(t.name, Qt::ElideRight, r.width()); if (i) p.drawText(r, Qt::AlignVCenter, s); else { p.drawText(r.adjusted(0, 12, 0, 0), Qt::AlignTop, s); p.setFont(px(12)); p.setPen(ink(.62)); p.drawText(r.adjusted(0, 0, 0, -11), Qt::AlignBottom, t.kind); } }
        const QRect r(rightX(), 8, width() - rightX() - 8, height() - 16); p.fillRect(r, ink(.05)); const Hit &t = hits[sel]; put(p, t.pic, QRect(r.center().x() - 32, r.y() + 24, 64, 64)); p.setFont(px(18)); p.setPen(ink(.96)); p.drawText(QRect(r.x() + 12, r.y() + 102, r.width() - 24, 28), Qt::AlignCenter, p.fontMetrics().elidedText(t.name, Qt::ElideRight, r.width() - 24)); p.setFont(px(12)); p.setPen(ink(.62)); p.drawText(QRect(r.x(), r.y() + 130, r.width(), 20), Qt::AlignCenter, t.kind);
        p.fillRect(r.x() + 12, r.y() + 172, r.width() - 24, 1, ink(.14)); for (auto &a : acts) { if (a.at.contains(cur)) p.fillRect(a.at, ink(.1)); p.setFont(px(13)); p.setPen(ink(.95)); p.drawText(a.at.adjusted(14, 0, -8, 0), Qt::AlignVCenter, p.fontMetrics().elidedText(a.text, Qt::ElideRight, a.at.width() - 22)); }
    }
    void leaveEvent(QEvent *) override { cur = {-1, -1}; update(); }
    void mouseMoveEvent(QMouseEvent *e) override { cur = e->position().toPoint(); update(); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton) return; const QPoint p = e->position().toPoint(); for (auto &a : acts) if (a.at.contains(p)) { auto f = a.go; f(); return; } for (auto &t : hits) if (t.at.contains(p)) { auto f = t.go; f(); return; }
    }
    void contextMenuEvent(QContextMenuEvent *e) override { for (int i = 0; i < hits.size(); i++) if (hits[i].at.contains(e->pos()) && !hits[i].id.isEmpty()) { sel = i; lay(); h.menu(hits[i].id, this, e->pos()); return; } }
};

// ---- całe menu
class Menu : public QWidget {
    Host h; QWidget *body; Apps *apps; Tiles *tiles; QScrollArea *la, *ta; Letters *letters; Side *side; Found *found; QLineEdit *find; QPixmap back; QVariantAnimation rise; int zone = 0, from; bool gone = false;   // zone: 0 lista, 1 kafelki, 2 pasek z lewej
public:
    std::function<void()> closed; std::function<void(QMenu *)> subs;
    // edge: krawędź z paskiem zadań (0 dół, 1 góra, 2 lewo, 3 prawo), avail: miejsce obok paska
    Menu(QWidget *bar, const QPixmap &wall, int edge, QSize avail, QPoint origin) : QWidget(bar, Qt::Popup | Qt::FramelessWindowHint), from(edge) {
        setAttribute(Qt::WA_TranslucentBackground); setAttribute(Qt::WA_DeleteOnClose); setWindowTitle("Start"); setAccessibleName(TR("Menu Start")); setFocusPolicy(Qt::StrongFocus);
        h.d.load(); h.run = [this](const QString &id) { if (!h.d.apps.contains(id)) return; h.d.uses[id]++; h.d.save(); leave([e = h.d.apps[id]] { runEntry(e); }); }; h.leave = [this](std::function<void()> f) { leave(f); };
        h.menu = [this](const QString &id, QWidget *w, QPoint p) { context(id, w->mapTo(this, p)); }; h.changed = [this] { tiles->arrange(true); fitTiles(); };
        body = new QWidget(this); body->setAttribute(Qt::WA_NoSystemBackground); body->installEventFilter(this); tiles = new Tiles(h); apps = new Apps(h); apps->tiles = tiles; la = scroller(apps, body); ta = scroller(tiles, body);
        const int room = (avail.width() - Rail - ListW - Pad - 8) / (ColW + Pad); tiles->cols = qBound(1, qMin(room, int(h.d.groups.size())), avail.width() > 2200 ? 3 : 2); const int tw = room < 1 ? 0 : tiles->cols * (ColW + Pad) + Pad + 8;
        setFixedSize(qMin(avail.width(), Rail + ListW + tw), qMin(avail.height(), qMax(560, avail.height() * 68 / 100))); body->resize(size()); la->setGeometry(Rail, 8, ListW, height() - 16); ta->setGeometry(Rail + ListW, 4, width() - Rail - ListW, height() - 8); ta->setVisible(tw > 0);
        letters = new Letters(body); letters->setGeometry(la->geometry()); letters->pick = [this](const QString &l) { letters->hide(); la->show(); if (!l.isEmpty()) apps->jump(l); }; apps->letters = [this] { la->hide(); letters->open(apps->present()); };
        found = new Found(h, body); found->setGeometry(Rail, 0, width() - Rail, height() - 48); find = new QLineEdit(body); find->hide(); find->setFrame(false); find->setFont(px(15)); find->setGeometry(Rail + 44, height() - 44, width() - Rail - 52, 40); find->setAccessibleName(TR("Szukaj")); find->setContextMenuPolicy(Qt::NoContextMenu); find->installEventFilter(this);
        { QPalette p = find->palette(); p.setColor(QPalette::Base, Qt::transparent); p.setColor(QPalette::Text, ink(.96)); p.setColor(QPalette::Highlight, accent()); p.setColor(QPalette::HighlightedText, dark() ? Qt::black : Qt::white); find->setPalette(p); find->setStyleSheet(QString("QLineEdit{background:transparent;border:none;color:%1}").arg(dark() ? "white" : "black")); }
        connect(find, &QLineEdit::textChanged, this, [this](const QString &t) { const bool on = !t.trimmed().isEmpty(); if (on) found->search(t); showFound(on); });
        side = new Side(body); side->resize(Rail, height()); side->raise(); side->act = [this](const QString &id, QRect r) { chosen(id, r); };
        if (!wall.isNull()) back = liber::glass(wall, QRect(origin.x() < 0 ? qRound(wall.width() / wall.devicePixelRatio()) - width() + origin.x() + 1 : origin.x(), origin.y() < 0 ? qRound(wall.height() / wall.devicePixelRatio()) - height() + origin.y() + 1 : origin.y(), width(), height()), dark(), edge == 1 ? Qt::BottomEdge : Qt::TopEdge);
        tiles->arrange(false); rise.setDuration(280); rise.setEasingCurve(metroCurve()); rise.setStartValue(0.0); rise.setEndValue(1.0); connect(&rise, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { slide(v.toDouble()); }); if (animationsOn()) { slide(0); rise.start(); }
    }
    ~Menu() override { if (closed) closed(); }
    QSize sizeHint() const override { return size(); }
    void leave(std::function<void()> f = {}) { if (gone) return; gone = true; QTimer::singleShot(0, qApp, [t = QPointer<Menu>(this), f] { if (t) t->close(); if (f) f(); }); }
private:
    void slide(double k) { const int d = qRound(90 * (1 - k)); body->move(from == 2 ? -d : from == 3 ? d : 0, from == 1 ? -d : from == 0 ? d : 0); }
    void fitTiles() { apps->update(); if (found->isVisible()) found->refresh(); }
    void showFound(bool on) { if (on == found->isVisible()) return; if (on) letters->hide(); found->setVisible(on); la->setVisible(!on); ta->setVisible(!on && ta->width() > ColW); find->setVisible(on); if (on) { found->raise(); find->raise(); side->raise(); find->setFocus(); } else { find->clear(); setFocus(); } body->update(); }
    void place(QMenu *m, QRect at, bool above) {   // położenie względem tego okna, bo Wayland nie zna pozycji na ekranie
        m->setAttribute(Qt::WA_DeleteOnClose); if (subs) subs(m); m->ensurePolished(); m->winId(); auto w = m->windowHandle(); w->setTransientParent(windowHandle()); w->setProperty("_q_waylandPopupAnchorRect", at); w->setProperty("_q_waylandPopupAnchor", QVariant::fromValue(Qt::Edges(above ? Qt::TopEdge | Qt::LeftEdge : Qt::BottomEdge | Qt::RightEdge))); w->setProperty("_q_waylandPopupGravity", QVariant::fromValue(Qt::Edges(above ? Qt::TopEdge | Qt::RightEdge : Qt::BottomEdge | Qt::RightEdge)));
        m->popup(mapToGlobal(above ? at.topLeft() : at.bottomRight()));
    }
    void context(const QString &id, QPoint p) {
        if (!h.d.apps.contains(id)) return; auto m = new QMenu(this); m->setDefaultAction(m->addAction(TR("&Otwórz"), this, [this, id] { h.run(id); })); m->addSeparator();
        if (h.d.has(id)) {
            m->addAction(TR("Odepnij od menu Start"), this, [this, id] { h.d.drop(id); h.changed(); }); auto s = m->addMenu(TR("Zmień rozmiar")); auto g = new QActionGroup(s); int size = Medium; for (auto &x : h.d.groups) for (auto &t : x.tiles) if (t.id == id) size = t.size; const QStringList n{TR("Mały"), TR("Średni"), TR("Szeroki"), TR("Duży")};
            for (int i = 0; i < 4; i++) { auto a = s->addAction(n[i], this, [this, id, i] { for (auto &x : h.d.groups) for (auto &t : x.tiles) if (t.id == id) t.size = i; h.d.save(); h.changed(); }); a->setCheckable(true); a->setChecked(i == size); g->addAction(a); }
        } else m->addAction(TR("Przypnij do menu Start"), this, [this, id] { h.d.add(id); h.changed(); });
        if (pinned(id)) m->addAction(TR("Odepnij z paska zadań"), this, [this, id] { unpin(id); fitTiles(); }); else m->addAction(TR("Przypnij do paska zadań"), this, [this, id] { pin(id); fitTiles(); });
        const bool on = startsUp(h.d.apps[id]); auto a = m->addAction(TR("&Uruchamiaj po zalogowaniu"), this, [this, id, on] { setStartsUp(h.d.apps[id], !on); }); a->setCheckable(true); a->setChecked(on);
        m->addSeparator(); m->addAction(TR("Otwórz lokalizację pliku"), this, [this, id] { leave([d = QFileInfo(h.d.apps[id].file).path()] { openPath(d); }); }); place(m, QRect(p, QSize(1, 1)), false);
    }
    void chosen(const QString &id, QRect r) {
        auto dir = [](QStandardPaths::StandardLocation l) { return QStandardPaths::writableLocation(l); };
        if (id == "docs") return leave([d = dir(QStandardPaths::DocumentsLocation)] { openPath(d); }); if (id == "pics") return leave([d = dir(QStandardPaths::PicturesLocation)] { openPath(d); }); if (id == "control") return leave([] { launch("control"); });
        auto m = new QMenu(this); auto add = [&](const QString &t, const QStringList &c) { m->addAction(t, this, [this, c] { leave([c] { QProcess::startDetached(c[0], c.mid(1)); }); }); };
        if (id == "user") { m->addAction(TR("Zablokuj"), this, [this] { leave([] { launch("rosway lock"); }); }); add(TR("Wyloguj"), {"labwc", "--exit"}); } else { add(TR("Uśpij"), {"systemctl", "suspend"}); add(TR("Zamknij system"), {"systemctl", "poweroff"}); add(TR("Uruchom ponownie"), {"systemctl", "reboot"}); }
        connect(m, &QObject::destroyed, side, [this] { side->expand(false); }); place(m, r.translated(side->pos() + body->pos()), true);
    }
    void go(int z) { zone = z; if (z != 0) apps->select(-1); if (z != 1) tiles->select({}); side->sel = z == 2 ? side->count() - 1 : -1; if (z == 0 && apps->sel < 0) apps->step(1); if (z == 1) tiles->select(tiles->first()); side->update(); }
    void keyPressEvent(QKeyEvent *e) override {
        const int k = e->key(); if (!tiles->drag.isEmpty()) { if (k == Qt::Key_Escape) tiles->finish(false); return; }
        if (k == Qt::Key_Escape) { if (letters->isVisible()) letters->pick({}); else leave(); return; }
        if (typeKey(e, false)) { showFound(true); find->setText(e->text()); return; }
        if (k == Qt::Key_Tab || k == Qt::Key_Backtab) { const bool t = ta->isVisible() && !tiles->first().isEmpty(); const bool none = zone == 0 && apps->sel < 0; int z = none ? 0 : (zone + (k == Qt::Key_Tab ? 1 : 2)) % 3; if (z == 1 && !t) z = k == Qt::Key_Tab ? 2 : 0; return go(z); }
        const bool enter = k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space, ctx = k == Qt::Key_Menu || (k == Qt::Key_F10 && (e->modifiers() & Qt::ShiftModifier));
        if (zone == 0) {
            if (k == Qt::Key_Down) apps->step(1); else if (k == Qt::Key_Up) apps->step(-1); else if (k == Qt::Key_PageDown) apps->step(10); else if (k == Qt::Key_PageUp) apps->step(-10); else if (k == Qt::Key_End) apps->step(100000); else if (k == Qt::Key_Home) apps->step(-100000);
            else if (k == Qt::Key_Right && ta->isVisible() && !tiles->first().isEmpty()) go(1); else if (k == Qt::Key_Left) go(2); else if (const QString id = apps->selected(); !id.isEmpty()) { if (enter) h.run(id); else if (ctx) context(id, apps->mapTo(this, apps->rowRect(apps->sel).center())); }
        } else if (zone == 1) {
            if (k >= Qt::Key_Left && k <= Qt::Key_Down) { const QString n = tiles->next(k); if (!n.isEmpty()) tiles->select(n); else if (k == Qt::Key_Left) go(0); } else if (enter && !tiles->sel.isEmpty()) h.run(tiles->sel); else if (ctx && !tiles->sel.isEmpty()) context(tiles->sel, tiles->mapTo(this, tiles->rectOf(tiles->sel).center()));
        } else { if (k == Qt::Key_Up || k == Qt::Key_Down) { side->sel = qBound(0, side->sel + (k == Qt::Key_Up ? -1 : 1), side->count() - 1); side->update(); } else if (k == Qt::Key_Right) go(0); else if (enter) side->trigger(side->sel); }
    }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (o == body && e->type() == QEvent::Paint) {   // tło jest częścią wsuwanej zawartości
            QPainter p(body); if (back.isNull()) p.fillRect(body->rect(), dark() ? QColor(31, 31, 33) : QColor(240, 240, 242)); else p.drawPixmap(0, 0, back); p.fillRect(body->rect(), dark() ? QColor(24, 24, 27, 120) : QColor(244, 244, 247, 110));
            if (found->isVisible()) { const QRect r(Rail, height() - 48, width() - Rail, 48); p.fillRect(r, ink(.07)); p.fillRect(r.x(), r.y(), r.width(), 1, accent()); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(ink(.9), 1.4)); p.setBrush(Qt::NoBrush); const QPointF c(r.x() + 21, r.center().y() - 1); p.drawEllipse(c, 6, 6); p.drawLine(c + QPointF(4.3, 4.3), c + QPointF(9, 9)); } return true;
        }
        if (o == find && e->type() == QEvent::KeyPress) { auto k = static_cast<QKeyEvent *>(e); switch (k->key()) { case Qt::Key_Escape: showFound(false); return true; case Qt::Key_Down: case Qt::Key_Tab: found->step(1); return true; case Qt::Key_Up: case Qt::Key_Backtab: found->step(-1); return true; case Qt::Key_Return: case Qt::Key_Enter: found->go(); return true; default: return false; } }
        return QWidget::eventFilter(o, e);
    }
    bool event(QEvent *e) override { if (e->type() == QEvent::KeyPress) if (auto k = static_cast<QKeyEvent *>(e); k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab) { keyPressEvent(k); return true; } return QWidget::event(e); }
};
}
