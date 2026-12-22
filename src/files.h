// Eksplorator w układzie programu Files (github.com/files-community/Files, MIT): karty, pasek boczny, ścieżka z okruszków, pasek poleceń i strona główna.
// Sam Files jest programem dla Windows (C#, WinUI 3); tu odtwarzamy jego układ i ikony, a pracę na plikach, dyskach i koszu wykonuje Explorer z explorer.cpp.
#pragma once

namespace files {
using namespace motion;
QColor ink(int a = 255) { QColor c = qApp->palette().color(QPalette::WindowText); c.setAlpha(a); return c; }
QColor accent() { return qApp->palette().color(QPalette::Highlight); }
QColor card() { return qApp->palette().color(QPalette::Base); }
int radius() { return Theme::get().flat() ? 8 : 0; }
QPixmap sign(const QString &n, const QColor &c, const QColor &back, int z = 16, double dim = 0) {   // ikony Files: warstwa podstawowa, akcent i znak na akcencie
    const double r = qApp->devicePixelRatio(); const int s = z * r > 16 ? 32 : 16; QPixmap m(s, s); m.fill(Qt::transparent); QPainter p(&m);
    for (auto [l, k] : {std::pair('b', c), std::pair('a', dim ? mix(accent(), c, dim) : c.alpha() < 200 ? c : accent()), std::pair('c', back)}) { QPixmap x(QString("%1/files/%2-%3-%4.png").arg(dataDir(), n, QChar(l)).arg(s)); if (x.isNull()) continue; QPainter q(&x); q.setCompositionMode(QPainter::CompositionMode_SourceIn); q.fillRect(x.rect(), k); q.end(); p.drawPixmap(0, 0, x); }
    p.end(); m = m.scaled(QSize(z, z) * r, Qt::KeepAspectRatio, Qt::SmoothTransformation); m.setDevicePixelRatio(r); return m;
}
void box(QPainter &p, const QRectF &r, const QColor &fill, double rad, const QColor &line = Qt::transparent) { p.setRenderHint(QPainter::Antialiasing); p.setPen(line.alpha() ? QPen(line, 1) : QPen(Qt::NoPen)); p.setBrush(fill); p.drawRoundedRect(line.alpha() ? r.adjusted(.5, .5, -.5, -.5) : r, rad, rad); }
void chevron(QPainter &p, QPointF c, double deg, const QColor &k) {   // 0: w prawo, 90: w dół, -90: w górę
    p.save(); p.setRenderHint(QPainter::Antialiasing); p.translate(c); p.rotate(deg); p.setPen(QPen(k, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush); p.drawPolyline(QPolygonF{{-2, -4}, {2, 0}, {-2, 4}}); p.restore();
}
QString special(const QString &p) { return p == "home:" ? TR("Strona główna") : p == "control:" ? S("IDS_CONTROLPANEL") : p == "trash:" ? S("IDS_RECYCLEBIN_FOLDER_NAME") : QString(); }
QIcon iconOf(const QString &p) {
    auto is = [&](QStandardPaths::StandardLocation l) { return p == QStandardPaths::writableLocation(l) && p != QDir::homePath(); };
    return icon(p == "home:" ? "shell16" : p == "control:" ? "shell137" : p == "trash:" ? "shell32" : p == "/" ? "shell9" : is(QStandardPaths::DesktopLocation) ? "shell35" : is(QStandardPaths::DocumentsLocation) ? "shell235" : is(QStandardPaths::MusicLocation) ? "shell225" : is(QStandardPaths::PicturesLocation) ? "shell226" : is(QStandardPaths::MoviesLocation) ? "shell224" : "shell4");
}
QString titleOf(const QString &p) { QString s = special(p); return !s.isEmpty() ? s : p == "/" ? TR("System plików") : p == QDir::homePath() ? TR("Katalog domowy") : QFileInfo(p).fileName(); }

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
        QColor c = tone; c.setAlpha(qRound(225 - 145 * off)); const int x = text().isEmpty() ? arrow ? 8 : (width() - 16) / 2 : 10; p.drawPixmap(x, (height() - 16) / 2, sign(ic, c, palette().color(QPalette::Window), 16, cap && !Theme::get().flat() ? 1 : off));
        p.setPen(c); if (!text().isEmpty()) p.drawText(rect().adjusted(x + 24, 0, 0, 0), Qt::AlignVCenter, text()); if (arrow) chevron(p, QPointF(width() - 13, height() / 2.0), 90, ink(on ? 150 : 60));
    }
};
struct Card : QFrame {   // jaśniejsza płyta z zaokrąglonymi rogami
    Card() { setFrameShape(NoFrame); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); box(p, rect(), card(), radius(), ink(22)); }
};
struct Tabs : QTabBar {
    int room = 800;   // miejsce na belce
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
            QRect r = tabRect(i).adjusted(2, 4, -2, 0); if (r.width() < 14) continue; p.setOpacity(qMin(1.0, grown(i) * 1.5)); const bool cur = i == currentIndex(); const QString k = key(page(i)); const double on = live("c" + k, cur), ho = live("h" + k, i == hot && !cur); p.setClipRect(r); const QColor tt = Frame::get().text(); auto tone = [&](int a) { QColor c = mix(tt, ink(), on); c.setAlpha(a); return c; }; if (ho > 0) box(p, r.adjusted(0, 0, 0, -4), tone(qRound(20 * ho)), radius() / 2.0); if (on > 0) { QPainterPath h; const int q = radius(); h.addRoundedRect(r.adjusted(0, 0, 0, q), q, q); p.setRenderHint(QPainter::Antialiasing); QColor c = Frame::get().tab(); c.setAlphaF(on); p.fillPath(h, c); }
            tabIcon(i).paint(&p, r.x() + 10, r.center().y() - 7, 16, 16); const bool x = cur || i == hot; QFont f = font(); if (cur) f.setWeight(QFont::DemiBold); p.setFont(f); p.setPen(tone(qRound(185 + 50 * on))); p.drawText(QRect(r.x() + 34, r.y(), r.width() - (x ? 66 : 42), r.height()), Qt::AlignVCenter, QFontMetrics(f).elidedText(tabText(i), Qt::ElideRight, r.width() - (x ? 66 : 42)));
            if (x) { QRect c = cross(i); if (i == hot && hotX) box(p, c, tone(30), 4); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(tone(190), 1.1)); QPointF o = QRectF(c).center(); p.drawLine(o + QPointF(-4, -4), o + QPointF(4, 4)); p.drawLine(o + QPointF(-4, 4), o + QPointF(4, -4)); } p.setClipping(false);
        }
    }
};
struct Crumbs : QWidget {   // ścieżka z okruszków; klik obok niej włącza wpisywanie
    QString path; QList<std::pair<QRect, QString>> hit; int hot = -1; Live live{this}; std::function<void(QString)> go; std::function<void()> edit; Crumbs() { setMouseTracking(true); }
    QList<std::pair<QString, QString>> parts() const {
        QList<std::pair<QString, QString>> l; if (path == "home:") return l; if (path.endsWith(':')) return {{special(path), path}}; QString p = path, home = QDir::homePath();
        while (true) { if (p == home) { l.prepend({TR("Katalog domowy"), p}); break; } if (p == "/") { l.prepend({TR("System plików"), p}); break; } l.prepend({QFileInfo(p).fileName(), p}); p = QFileInfo(p).path(); } return l;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); hit.clear(); auto l = parts(); const int H = height(); auto fm = fontMetrics(); QRect h(0, 2, 34, H - 4); box(p, h, ink(qRound(14 * live("home:", hot == 0))), 4); iconOf("home:").paint(&p, 9, (H - 16) / 2, 16, 16); hit << std::pair(h, QString("home:"));
        int from = 0, w = 34; auto need = [&](int a) { int s = 34; for (int i = a; i < l.size(); i++) s += 16 + qMin(220, fm.horizontalAdvance(l[i].first)) + 14; return s; }; while (from < l.size() - 1 && need(from) > width() - 30) from++;
        if (from) { p.setPen(ink(150)); p.drawText(QRect(w, 0, 18, H), Qt::AlignCenter, "…"); w += 18; }
        if (l.isEmpty()) { p.setPen(ink(225)); chevron(p, {w + 7.0, H / 2.0}, 0, ink(130)); p.drawText(QRect(w + 20, 0, width(), H), Qt::AlignVCenter, special("home:")); }
        for (int i = from; i < l.size(); i++) { chevron(p, {w + 7.0, H / 2.0}, 0, ink(130)); w += 16; QString t = fm.elidedText(l[i].first, Qt::ElideMiddle, 220); QRect r(w, 2, fm.horizontalAdvance(t) + 14, H - 4); box(p, r, ink(qRound(14 * live(l[i].second, hot == hit.size()))), 4); p.setPen(ink(i == l.size() - 1 ? 235 : 180)); p.drawText(r, Qt::AlignCenter, t); hit << std::pair(r, l[i].second); w = r.right() + 1; }
    }
    int at(QPoint q) const { for (int i = 0; i < hit.size(); i++) if (hit[i].first.contains(q)) return i; return -1; }
    void mouseMoveEvent(QMouseEvent *e) override { int i = at(e->pos()); if (i != hot) { hot = i; update(); } } void leaveEvent(QEvent *) override { hot = -1; update(); }
    void mouseReleaseEvent(QMouseEvent *e) override { if (e->button() != Qt::LeftButton) return; int i = at(e->pos()); if (i >= 0) go(hit[i].second); else edit(); }
};
struct Pill : QWidget { std::function<bool()> focus; Live live{this, 60}; void paintEvent(QPaintEvent *) override { QPainter p(this); box(p, rect(), card(), Theme::get().flat() ? height() / 2.0 : 0, mix(ink(22), accent(), live("f", focus && focus()))); } };

struct Thumbs : QObject {   // miniatury obrazów, wczytywane w tle dopiero przy rysowaniu
    QHash<QString, QPixmap> have; QSet<QString> asked; QThreadPool pool; std::function<void()> ready; Thumbs() { pool.setMaxThreadCount(3); } ~Thumbs() { pool.clear(); pool.waitForDone(); }
    QPixmap get(const QFileInfo &f, int z) {
        static const QSet<QString> ext{"png", "jpg", "jpeg", "webp", "gif", "bmp", "svg"}; if (!ext.contains(f.suffix().toLower()) || f.size() > (40 << 20)) return {}; const QString k = f.filePath() + '|' + QString::number(f.lastModified().toSecsSinceEpoch()) + '|' + QString::number(z); if (auto i = have.constFind(k); i != have.cend()) return *i; if (asked.contains(k)) return {};
        if (have.size() > 600) { have.clear(); asked.clear(); } asked << k; pool.start([this, k, p = f.filePath(), z, r = qApp->devicePixelRatio()] { QImageReader x(p); x.setAutoTransform(true); QSize s = x.size(); if (s.isValid() && (s.width() > z * r || s.height() > z * r)) x.setScaledSize(s.scaled(QSize(z, z) * r, Qt::KeepAspectRatio)); QImage im = x.read(); if (im.isNull()) return; if (im.width() > z * r || im.height() > z * r) im = im.scaled(QSize(z, z) * r, Qt::KeepAspectRatio, Qt::SmoothTransformation); im.setDevicePixelRatio(r); QMetaObject::invokeMethod(this, [this, k, im] { have[k] = QPixmap::fromImage(im); if (ready) ready(); }, Qt::QueuedConnection); }); return {};
    }
};
struct Grid : QStyledItemDelegate {   // kafelek pliku: miniatura albo ikona, nazwa, zaznaczenie z ramką w kolorze akcentu
    Explorer *e; Thumbs *th; mutable Live live; mutable QHash<std::pair<qint64, int>, QPixmap> pics; Grid(Explorer *x, Thumbs *t) : QStyledItemDelegate(x), e(x), th(t), live(x->lv->viewport()) {}
    bool big() const { return e->lv->viewMode() == QListView::IconMode; }
    void paint(QPainter *p, const QStyleOptionViewItem &o0, const QModelIndex &i) const override {
        QStyleOptionViewItem o = o0; initStyleOption(&o, i); const bool sel = o.state & QStyle::State_Selected, hov = o.state & QStyle::State_MouseOver, dim = o.text.startsWith('.'); const QString key = e->md->filePath(i); const double s1 = live("s" + key, sel), h1 = live("h" + key, hov); p->save(); QRect r = o.rect.adjusted(2, 2, -2, -2); if (s1 + h1 > 0) { QColor a = accent(); a.setAlphaF(s1); box(*p, r, ink(qRound(qMax(20 * s1, 10 * h1))), radius() / 2.0, a); } p->setRenderHint(QPainter::SmoothPixmapTransform); p->setOpacity(dim ? .55 : 1);
        if (big()) { const int z = e->lv->iconSize().width(); QRect a(r.x() + (r.width() - z) / 2, r.y() + 8, z, z); QPixmap t = th->get(e->md->fileInfo(i), z); const double seen = t.isNull() ? 0 : live("t" + key, 1), full = p->opacity();
            if (seen < 1) { if (!pics.contains({o.icon.cacheKey(), z})) { if (pics.size() > 200) pics.clear(); const double d = qApp->devicePixelRatio(); const int k = z >= 96 ? 72 : z * 3 / 4; QPixmap q = o.icon.pixmap(QSize(96, 96), 1.0); const double f = qMin(1.0 * k / q.width(), 2.0); q = q.scaled(q.size() * f * d, Qt::KeepAspectRatio, Qt::SmoothTransformation); q.setDevicePixelRatio(d); pics[{o.icon.cacheKey(), z}] = q; }
                const QPixmap q = pics[{o.icon.cacheKey(), z}]; const QSizeF c = q.deviceIndependentSize(); p->setOpacity(full * (1 - seen)); p->drawPixmap(QPointF(a.x() + (z - c.width()) / 2, a.y() + (z - c.height()) / 2), q); }
            if (seen > 0) { const QSizeF c = t.deviceIndependentSize(); p->setOpacity(full * seen); p->drawPixmap(QPointF(a.x() + (z - c.width()) / 2, a.y() + (z - c.height()) / 2), t); } p->setOpacity(full);
            p->setPen(ink(235)); QTextLayout tl(o.text, o.font); QTextOption to(Qt::AlignHCenter); to.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere); tl.setTextOption(to); tl.beginLayout(); const int w = r.width() - 8; double y = a.bottom() + 6; for (int n = 0; n < 2; n++) { auto l = tl.createLine(); if (!l.isValid()) break; l.setLineWidth(w); QString s = n == 1 ? o.fontMetrics.elidedText(o.text.mid(l.textStart()), Qt::ElideRight, w) : o.text.mid(l.textStart(), l.textLength()); p->drawText(QRectF(r.x() + 4, y, w, l.height()), Qt::AlignHCenter | Qt::TextSingleLine, s); y += l.height(); } tl.endLayout(); }
        else { o.icon.paint(p, r.x() + 6, r.y() + (r.height() - 16) / 2, 16, 16); p->setPen(ink(235)); p->drawText(r.adjusted(30, 0, -4, 0), Qt::AlignVCenter, o.fontMetrics.elidedText(o.text, Qt::ElideMiddle, r.width() - 34)); }
        p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return e->lv->gridSize(); }
    void updateEditorGeometry(QWidget *w, const QStyleOptionViewItem &o, const QModelIndex &) const override { QRect r = o.rect; const int h = w->sizeHint().height(); w->setGeometry(big() ? QRect(r.x() + 2, r.y() + e->lv->iconSize().height() + 12, r.width() - 4, h) : QRect(r.x() + 28, r.y() + (r.height() - h) / 2, r.width() - 30, h)); }
};
struct Rows : QStyledItemDelegate { using QStyledItemDelegate::QStyledItemDelegate; QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &i) const override { QSize s = QStyledItemDelegate::sizeHint(o, i); return {s.width(), 32}; } };

struct Item : QAbstractButton {   // pozycja paska bocznego
    Live live{this, 55}; QIcon pic; QString path; bool cur = false, pin = false, gear = false; std::function<void(QPoint)> more; std::function<void()> middle; Item(const QIcon &i, const QString &t, const QString &p) : pic(i), path(p) { setText(t); setToolTip(p.endsWith(':') || p.startsWith("disk:") ? t : p); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); setFixedHeight(32); }
    QSize sizeHint() const override { return {200, 32}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); QRect r = rect().adjusted(0, 2, 0, -2); const double c = live("c", cur), h = live("h", underMouse() && !cur); if (h > 0) box(p, r, ink(qRound(14 * h)), 4); if (c > 0) { p.setOpacity(c); box(p, r, card(), 4, ink(22)); p.setOpacity(1); } if (hasFocus()) box(p, r, Qt::transparent, 4, ink(120)); if (c > 0) box(p, QRectF(1, height() / 2.0 - 8 * c, 3, 16 * c), accent(), 1.5);
        if (gear) p.drawPixmap(14, 8, sign("settings", ink(220), palette().color(QPalette::Window))); else pic.paint(&p, 14, 8, 16, 16); p.setPen(ink(230)); const int w = width() - 40 - (pin ? 26 : 8); p.drawText(QRect(40, 0, w, height()), Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideRight, w)); if (pin) p.drawPixmap(width() - 24, 10, sign("pin", ink(130), Qt::transparent, 12));
    }
    void contextMenuEvent(QContextMenuEvent *e) override { if (more) more(e->globalPos()); } void mouseReleaseEvent(QMouseEvent *e) override { if (e->button() == Qt::MiddleButton && middle) middle(); QAbstractButton::mouseReleaseEvent(e); }
};
struct Head : QAbstractButton { Live live{this, 60}; bool open = true; Head(const QString &t) { setText(t); setFixedHeight(32); setFocusPolicy(Qt::NoFocus); setAttribute(Qt::WA_Hover); } QSize sizeHint() const override { return {200, 32}; }
    void paintEvent(QPaintEvent *) override { QPainter p(this); QFont f = font(); f.setWeight(QFont::DemiBold); p.setFont(f); p.setPen(ink(150)); p.drawText(rect().adjusted(14, 4, -30, 0), Qt::AlignVCenter, text()); chevron(p, {width() - 18.0, height() / 2.0 + 2}, 90 - 180 * live("o", open), ink(qRound(130 + 90 * live("h", underMouse())))); } };
struct Big : QAbstractButton {   // karta strony głównej: folder albo dysk z paskiem zajętości
    Live live{this, 55}; QIcon pic; QString sub; double used = -1; std::function<void(QPoint)> more; Big(const QIcon &i, const QString &t, const QString &s, double u = -1) : pic(i), sub(s), used(u) { setText(t); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); setFixedSize(u > -2 ? 240 : 200, u > -2 ? 76 : 56); setAccessibleName(t); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const double h = live("h", underMouse()), d = live("d", isDown()); if (d > 0) { p.setRenderHint(QPainter::SmoothPixmapTransform); p.translate(width() / 2.0, height() / 2.0); p.scale(1 - .025 * d, 1 - .025 * d); p.translate(-width() / 2.0, -height() / 2.0); } box(p, rect(), ink(qRound(6 + 6 * h + 8 * d)), radius() / 2.0, hasFocus() ? ink(150) : ink(20)); const int z = 32; pic.paint(&p, 14, (height() - z) / 2, z, z); const int x = 58, w = width() - x - 12; QFont f = font(); f.setWeight(QFont::DemiBold); QFontMetrics fm(f); const int lh = fm.height(), tot = lh + (sub.isEmpty() ? 0 : lh) + (used >= 0 ? 10 : 0); int y = (height() - tot) / 2;
        p.setFont(f); p.setPen(ink(235)); p.drawText(QRect(x, y, w, lh), Qt::AlignVCenter, fm.elidedText(text(), Qt::ElideRight, w)); y += lh; if (used >= 0) { box(p, QRectF(x, y + 4, w, 4), ink(34), 2); box(p, QRectF(x, y + 4, qMax(4.0, w * qMin(1.0, used)), 4), used > .9 ? QColor(0xd1, 0x34, 0x38) : accent(), 2); y += 10; } if (!sub.isEmpty()) { p.setFont(font()); p.setPen(ink(150)); p.drawText(QRect(x, y, w, lh), Qt::AlignVCenter, fontMetrics().elidedText(sub, Qt::ElideRight, w)); }
    }
    void contextMenuEvent(QContextMenuEvent *e) override { if (more) more(e->globalPos()); }
};
struct Flow : QWidget {   // karty zawijane do szerokości okna
    QList<QWidget *> w; void add(QWidget *x) { x->setParent(this); w << x; } int lay(int W, bool set) const { int x = 0, y = 0, h = 0; for (auto c : w) { if (x && x + c->width() > W) { x = 0; y += h + 8; h = 0; } if (set) c->move(x, y); x += c->width() + 8; h = qMax(h, c->height()); } return y + h; }
    void resizeEvent(QResizeEvent *) override { setFixedHeight(qMax(1, lay(width(), true))); } void showEvent(QShowEvent *) override { setFixedHeight(qMax(1, lay(width(), true))); }
};
QList<QFileInfo> recent(int n) {   // ostatnio używane pliki z listy wspólnej dla programów GTK i Qt
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/recently-used.xbel"); if (!f.open(QIODevice::ReadOnly)) return {}; QXmlStreamReader x(&f); QMap<QString, QString> t;
    while (!x.atEnd()) if (x.readNext() == QXmlStreamReader::StartElement && x.name() == u"bookmark") { auto a = x.attributes(); const QUrl u(a.value("href").toString(), QUrl::StrictMode); if (u.isLocalFile()) t[qMax(a.value("modified").toString(), a.value("visited").toString()) + u.toLocalFile()] = u.toLocalFile(); }
    QList<QFileInfo> l; auto v = t.values(); for (int i = v.size() - 1; i >= 0 && l.size() < n; i--) { QFileInfo q(v[i]); if (q.isFile() && !l.contains(q)) l << q; } return l;
}

struct Shift : QWidget {   // przejście między folderami, kartami i układami: stary obraz gaśnie, nowy wjeżdża; pod spodem działa już prawdziwa treść
    QPixmap was, now; QRect area; QPoint from; bool skip = false, wait = true; double t = 0; QVariantAnimation a;
    Shift(QWidget *over, QPoint d) : QWidget(over), from(d) { setAttribute(Qt::WA_TransparentForMouseEvents); setGeometry(over->rect()); over->installEventFilter(this); a.setDuration(300); a.setStartValue(0.0); a.setEndValue(300.0); connect(&a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { t = v.toDouble(); update(); }); connect(&a, &QVariantAnimation::finished, this, [this] { hide(); deleteLater(); }); }
    bool eventFilter(QObject *, QEvent *e) override { if (e->type() == QEvent::Resize && !skip) { a.stop(); hide(); deleteLater(); } return false; }
    void paintEvent(QPaintEvent *) override {
        if (skip) return; QPainter p(this); p.drawPixmap(0, 0, was); if (wait) return; const double in = qMin(1.0, t / 150), out = qMax(0.0, 1 - t / 90), k = 1 - metroCurve().valueForProgress(t / 300);
        p.setOpacity(in); p.drawPixmap(0, 0, now); p.setOpacity(1); p.setClipRect(area); p.fillRect(area, card()); if (out > 0) { p.setOpacity(out); p.drawPixmap(0, 0, was); } p.setOpacity(in); p.drawPixmap(QPointF(from) * k, now);
    }
};
struct Drawer : QWidget {   // okienko informacji wysuwane z prawej
    QWidget *in; QVariantAnimation a; static constexpr int Gap = 6; int full() const { return Gap + in->width(); }
    Drawer(QWidget *w) : in(w) { w->setParent(this); w->hide(); setFixedWidth(0); a.setDuration(280); a.setEasingCurve(metroCurve()); connect(&a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { setFixedWidth(v.toInt()); }); connect(&a, &QVariantAnimation::finished, this, [this] { if (!width()) in->hide(); }); }
    void go(bool open) { a.stop(); if (open) in->show(); if (!animationsOn() || !isVisible()) { setFixedWidth(open ? full() : 0); in->setVisible(open); return; } a.setStartValue(width()); a.setEndValue(open ? full() : 0); a.start(); }
    void resizeEvent(QResizeEvent *) override { in->setGeometry(Gap, 0, in->width(), height()); }
};

class Window : public QWidget {
    Tabs *tabs = new Tabs; QStackedWidget *pages = new QStackedWidget, *omni = new QStackedWidget; Crumbs *crumbs = new Crumbs; QLineEdit *line = new QLineEdit; Pill *pill = new Pill; Btn *bBack, *bFwd, *bUp, *bRe, *bNew, *bCut, *bCopy, *bPaste, *bRen, *bDel, *bProp, *bRest, *bEmpty, *bSel, *bSort, *bView, *bPane; QWidget *cmd; QVBoxLayout *side; QLabel *count = new QLabel, *picked = new QLabel;
    Card *pane = new Card; QLabel *pPic = new QLabel, *pName = new QLabel, *pInfo = new QLabel; QTreeWidget *found = nullptr; Disks *dk = new Disks(this); Thumbs th; bool searching = false; std::shared_ptr<std::atomic<bool>> halt; QList<Item *> items;
    QWidget *right = new QWidget; Drawer *drawer = nullptr; QPointer<Shift> shift; int way = 0;
    void veil(QPoint d) {   // zapamiętuje obraz sprzed zmiany; kolejne zmiany przed startem dołączają do tego samego przejścia
        if (!animationsOn() || !right->isVisible() || (shift && shift->wait)) return; QPixmap f = right->grab(); if (shift) { shift->hide(); shift->deleteLater(); } auto s = new Shift(right, d); shift = s; s->was = f; s->show(); s->raise(); QTimer::singleShot(140, s, [this, s] { play(s); });
    }
    void play(Shift *s) { if (!s || s != shift || !s->wait) return; if (auto e = cur(); e && !e->details && !found && !e->virt() && e->md->rowCount(e->lv->rootIndex()) < 3000) e->lv->doItemsLayout(); s->skip = true; s->now = right->grab(); s->skip = false; s->area = QRect(pages->mapTo(right, QPoint()), pages->size()); s->wait = false; s->raise(); s->a.start(); }
    void settle() { if (!shift || !shift->wait) return; auto e = cur(); if (found || !e || e->virt() || e->md->rowCount(e->tv->rootIndex()) > 0) QTimer::singleShot(0, shift, [this, s = shift.data()] { play(s); }); }   // pusty folder czeka na wczytanie, najwyżej 140 ms
public:
    Explorer *cur() const { return qobject_cast<Explorer *>(page(tabs->currentIndex())); }   // karta, także gdy na wierzchu są wyniki wyszukiwania
    QWidget *page(int i) const { return tabs->tabData(i).value<QWidget *>(); }
    static QStringList pins() { QStringList d; for (auto l : {QStandardPaths::DesktopLocation, QStandardPaths::DownloadLocation, QStandardPaths::DocumentsLocation, QStandardPaths::PicturesLocation, QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) { QString p = QStandardPaths::writableLocation(l); if (p != QDir::homePath() && QFileInfo(p).isDir() && !d.contains(p)) d << p; } d << "trash:"; QStringList l = cfg().value("files/pins", d).toStringList(); l.removeAll(QString()); return l; }
    void setPins(const QStringList &l) { cfg().setValue("files/pins", l); cfg().sync(); fillSide(); for (int i = 0; i < tabs->count(); i++) if (auto e = qobject_cast<Explorer *>(page(i)); e && e->cur == "home:") home(e); }

    void open(const QString &p, bool show = true) {
        auto e = new Explorer(true); const int i = tabs->addTab(QIcon(), ""); tabs->setTabData(i, QVariant::fromValue<QWidget *>(e)); pages->addWidget(e); e->home->setProperty("e", QVariant::fromValue<QWidget *>(e)); auto gr = new Grid(e, &th); e->lv->setItemDelegate(gr); for (QAbstractItemView *v : {(QAbstractItemView *)e->lv, (QAbstractItemView *)e->tv, (QAbstractItemView *)e->cp}) { v->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); new Glide(v); } new Glide(e->home); e->tv->setItemDelegate(new Rows(e->tv)); e->lv->setMouseTracking(true); e->tv->setAlternatingRowColors(false);
        for (QAbstractScrollArea *v : {(QAbstractScrollArea *)e->lv, (QAbstractScrollArea *)e->tv, (QAbstractScrollArea *)e->cp}) v->setFrameShape(QFrame::NoFrame);
        e->leaving = [this, e, gr](const QString &p) { gr->live.v.clear(); if (e != cur()) return; const bool in = p.startsWith(e->cur == "/" ? e->cur : e->cur + '/'), out = e->cur.startsWith(p == "/" ? p : p + '/'); veil(way ? QPoint(40 * way, 0) : in ? QPoint(40, 0) : out ? QPoint(-40, 0) : QPoint(0, 28)); };
        connect(e->md, &QFileSystemModel::directoryLoaded, this, [this, e](const QString &p) { if (e == cur() && shift && shift->wait && p == e->real(e->cur)) QTimer::singleShot(25, shift, [this, s = shift.data()] { play(s); }); });   // model sortuje chwilę po wczytaniu
        e->moved = [this, e] { if (e->cur == "home:") home(e); sync(e); if (e == cur()) settle(); }; e->stat = [this, e] { if (e == cur()) status(); };
        e->extra = [this, e](QMenu *m, const QStringList &s) { if (s.size() != 1 || !QFileInfo(s[0]).isDir() || e->cur == "trash:") return; auto at = m->actions().value(1); auto a = new QAction(QIcon(sign("newtab", ink(), card())), TR("Otwórz w nowej &karcie"), m); connect(a, &QAction::triggered, this, [this, s] { open(s[0]); }); m->insertAction(at, a); const bool has = pins().contains(s[0]); auto b = new QAction(QIcon(sign(has ? "unpin" : "favpin", ink(), card())), has ? TR("O&depnij z paska bocznego") : TR("Przy&pnij do paska bocznego"), m); connect(b, &QAction::triggered, this, [this, s, has] { auto l = pins(); if (has) l.removeAll(s[0]); else l << s[0]; setPins(l); }); m->insertAction(at, b); };
        e->go(p); if (e->cur.isEmpty()) e->go("home:"); if (show) { tabs->setCurrentIndex(i); turn(i); }
    }
    void shut(int i) { if (i < 0 || i >= tabs->count()) return; auto w = page(i); if (tabs->closing.contains(w)) return; if (tabs->alive() == 1) { close(); return; } if (i == tabs->currentIndex()) { int j = i; for (int d : {1, -1}) if (j == i) { for (int k = i + d; k >= 0 && k < tabs->count(); k += d) if (!tabs->closing.contains(page(k))) { j = k; break; } } tabs->setCurrentIndex(j); } tabs->drop(w); }
    void gone(QWidget *w) { tabs->closing.remove(w); tabs->wide.v.remove(Tabs::key(w)); for (int i = 0; i < tabs->count(); i++) if (page(i) == w) { tabs->removeTab(i); break; } pages->removeWidget(w); w->deleteLater(); }
    void step(int d) { int i = tabs->currentIndex(); do i = (i + d + tabs->count()) % tabs->count(); while (tabs->closing.contains(page(i)) && i != tabs->currentIndex()); tabs->setCurrentIndex(i); }
    void turn(int i) { auto w = i >= 0 ? page(i) : nullptr; if (!w) return; if (auto o = pages->currentWidget(); o != w) { int k = i; for (int j = 0; j < tabs->count(); j++) if (page(j) == o) k = j; veil(k == i ? QPoint(0, 28) : QPoint(k < i ? 40 : -40, 0)); } leaveSearch(); pages->setCurrentWidget(w); sync(cur()); settle(); }
    void sync(Explorer *e) {   // pasek, okruszki i karta po przejściu do innego folderu
        if (!e) return; for (int i = 0; i < tabs->count(); i++) if (page(i) == e) { tabs->setTabText(i, titleOf(e->cur).replace('&', "&&")); tabs->setTabText(i, titleOf(e->cur)); tabs->setTabIcon(i, iconOf(e->cur)); tabs->setTabToolTip(i, e->cur.endsWith(':') ? QString() : e->cur); } if (e != cur()) return;
        leaveSearch(); setWindowTitle(titleOf(e->cur)); setWindowIcon(iconOf(e->cur)); crumbs->path = e->cur; crumbs->update(); bBack->setEnabled(!e->back.isEmpty()); bFwd->setEnabled(!e->fwd.isEmpty()); bUp->setEnabled(e->cur != "home:"); for (auto i : items) { const bool c = i->path == e->cur; if (i->cur != c) { i->cur = c; i->update(); } }
        const bool tr = e->cur == "trash:", file = !e->virt(); cmd->setVisible(file); for (auto b : {bNew, bCut, bCopy, bPaste, bRen, bProp}) b->setVisible(!tr); for (auto b : {bRest, bEmpty}) b->setVisible(tr); status();
    }
    void status() {
        auto e = cur(); if (!e || found) return; auto s = e->sel(); const int n = e->cur == "home:" ? -1 : e->cur == "control:" ? e->cp->count() : e->md->rowCount(e->tv->rootIndex()); count->setText(n < 0 ? QString() : TR("Elementów: %1").arg(n)); qint64 b = 0; bool dir = false; for (auto &p : s) { QFileInfo f(p); if (f.isDir()) dir = true; else b += f.size(); }
        picked->setText(s.isEmpty() ? QString() : TR("Zaznaczono: %1").arg(s.size()) + (dir ? QString() : "  ·  " + humanSize(b))); for (auto x : {bCut, bCopy, bDel, bRest}) x->setEnabled(!s.isEmpty()); bRen->setEnabled(s.size() == 1); auto m = QApplication::clipboard()->mimeData(); bPaste->setEnabled(m && m->hasUrls()); bEmpty->setEnabled(n > 0); if (!pane->isHidden()) preview();
    }
    void preview(const QString &hit = {}) {
        auto e = cur(); if (!e) return; auto s = hit.isEmpty() ? e->sel() : QStringList{hit}; const QString p = s.size() == 1 ? s[0] : s.isEmpty() && !e->virt() ? e->real(e->cur) : QString(); if (p.isEmpty()) { pPic->clear(); pName->setText(s.isEmpty() ? QString() : TR("Zaznaczono: %1").arg(s.size())); pInfo->clear(); return; } QFileInfo f(p);
        QPixmap t = th.get(f, 220); pPic->setPixmap(t.isNull() ? e->ip.icon(f).pixmap(96, 96) : t); pName->setText(s.isEmpty() ? titleOf(e->cur) : f.fileName()); QStringList l{e->ip.type(f)}; if (f.isFile()) l << humanSize(f.size()); QSize z = t.isNull() ? QSize() : QImageReader(p).size(); if (z.isValid()) l << QString("%1 × %2").arg(z.width()).arg(z.height()); l << TR("Zmodyfikowany:") + " " + QLocale().toString(f.lastModified(), QLocale::ShortFormat); pInfo->setText(l.join("\n"));
    }

    // ---- dyski: menu i otwieranie wykonuje Explorer na ukrytej liście Mojego komputera
    void disk(Explorer *e, const QString &key, const QPoint *at) { e->fillPc(); for (int i = 0; i < e->pc->topLevelItemCount(); i++) if (auto t = e->pc->topLevelItem(i); t->data(0, Qt::UserRole).toString() == key) { if (at) e->diskMenu(t, *at); else e->openDisk(e->diskOf(t)); return; } }
    static QString keyOf(const Disk &d) { return "disk:" + (d.path.isEmpty() ? d.mount : d.path); }
    void fillSide() {
        while (auto i = side->takeAt(0)) { if (i->widget()) { i->widget()->hide(); i->widget()->deleteLater(); } delete i; } items.clear(); const QString now = cur() ? cur()->cur : QString(); QVBoxLayout *to = side; QList<Fold *> folds;
        auto put = [&](const QIcon &i, const QString &t, const QString &p) { auto w = new Item(i, t, p); w->cur = p == now; to->addWidget(w); items << w; return w; }; auto link = [this](Item *w) { connect(w, &QAbstractButton::clicked, this, [this, w] { cur()->go(w->path); }); w->middle = [this, w] { open(w->path); }; };
        auto head = [&, this](const char *id, const QString &t) {   // sekcja zwijana nagłówkiem
            auto h = new Head(t); side->addSpacing(8); side->addWidget(h); h->open = !cfg().value(QString("files/closed-") + id, false).toBool(); auto in = new QWidget; to = new QVBoxLayout(in); to->setContentsMargins(0, 0, 0, 0); to->setSpacing(0); auto f = new Fold(in, h->open, 0, side->parentWidget()); folds << f; side->addWidget(f);
            connect(h, &QAbstractButton::clicked, this, [h, f, id = QString(id)] { h->open = !h->open; h->update(); f->go(h->open); cfg().setValue("files/closed-" + id, !h->open); cfg().sync(); });
        };
        link(put(iconOf("home:"), special("home:"), "home:"));
        head("pins", TR("Przypięte")); for (auto &p : pins()) { if (!p.endsWith(':') && !QFileInfo(p).isDir()) continue; auto w = put(iconOf(p), titleOf(p), p); w->pin = true; link(w); w->more = [this, p](QPoint g) { QMenu m; m.addAction(TR("Otwórz w nowej &karcie"), this, [this, p] { open(p); }); m.addAction(TR("O&depnij z paska bocznego"), this, [this, p] { auto l = pins(); l.removeAll(p); QTimer::singleShot(0, this, [this, l] { setPins(l); }); }); m.exec(g); }; }
        head("disks", TR("Dyski")); for (auto &d : dk->list()) { const QString k = keyOf(d); auto w = put(icon(d.icon()), d.name(), d.mount.isEmpty() ? k : d.mount); connect(w, &QAbstractButton::clicked, this, [this, k] { disk(cur(), k, nullptr); }); w->more = [this, k](QPoint g) { disk(cur(), k, &g); }; if (!d.mount.isEmpty()) w->middle = [this, m = d.mount] { open(m); }; }
        for (auto f : folds) f->apply(); side->addStretch();
    }
    void home(Explorer *e) {
        auto w = new QWidget; auto v = new QVBoxLayout(w); v->setContentsMargins(24, 16, 24, 24); v->setSpacing(8); auto title = [&](const QString &t) { auto l = new QLabel(t); QFont f = l->font(); f.setWeight(QFont::DemiBold); f.setPointSizeF(f.pointSizeF() * 1.15); l->setFont(f); v->addSpacing(8); v->addWidget(l); };
        title(TR("Szybki dostęp")); auto q = new Flow; v->addWidget(q); auto places = pins(); places << QDir::homePath(); for (auto &p : places) { if (!p.endsWith(':') && !QFileInfo(p).isDir()) continue; auto b = new Big(iconOf(p), titleOf(p), {}, -2); q->add(b); connect(b, &QAbstractButton::clicked, e, [e, p] { e->go(p); }); }
        title(TR("Dyski")); auto d = new Flow; v->addWidget(d); for (auto &x : dk->list()) { const bool m = !x.mount.isEmpty() && x.size > 0; auto b = new Big(icon(x.icon()), x.name(), m ? TR("%1 wolne z %2").arg(humanSize(x.free), humanSize(x.size)) : x.empty ? TR("Pusty") : x.locked ? TR("Zaszyfrowany") : TR("Niezamontowany"), m ? 1 - double(x.free) / x.size : -1); d->add(b); const QString k = keyOf(x); connect(b, &QAbstractButton::clicked, e, [this, e, k] { disk(e, k, nullptr); }); b->more = [this, e, k](QPoint g) { disk(e, k, &g); }; }
        if (auto r = recent(10); !r.isEmpty()) { title(TR("Ostatnie pliki")); auto c = new QVBoxLayout; c->setSpacing(0); v->addLayout(c); for (auto &f : r) { auto i = new Item(e->ip.icon(f), f.fileName() + "   —   " + f.path().replace(QDir::homePath(), "~"), f.filePath()); c->addWidget(i); connect(i, &QAbstractButton::clicked, this, [p = f.filePath()] { openPath(p); }); i->more = [this, p = f.filePath()](QPoint g) { QMenu m; m.addAction(TR("&Otwórz"), this, [p] { openPath(p); }); m.addAction(TR("Otwórz &lokalizację pliku"), this, [this, p] { reveal(p); }); m.exec(g); }; } }
        v->addStretch(); auto old = e->home->takeWidget(); e->home->setWidget(w); if (old) old->deleteLater(); w->setAutoFillBackground(false);
    }
    void reveal(const QString &p) { auto e = cur(); e->go(QFileInfo(p).path()); QTimer::singleShot(250, e, [e, p] { auto i = e->md->index(p); e->view()->setCurrentIndex(i); e->view()->scrollTo(i); }); }

    // ---- wpisywanie ścieżki i wyszukiwanie w podfolderach
    void type(bool find) { auto e = cur(); if (find && e->virt()) e->go(QDir::homePath()); searching = find; line->setPlaceholderText(find ? TR("Szukaj w: %1").arg(titleOf(cur()->cur)) : TR("Wpisz ścieżkę")); line->setText(find ? QString() : cur()->cur.endsWith(':') ? QString() : cur()->cur); omni->setCurrentWidget(line); line->setFocus(); line->selectAll(); pill->update(); }
    void leaveSearch() { if (halt) *halt = true; omni->setCurrentWidget(crumbs); pill->update(); if (found) { veil({0, 0}); pages->removeWidget(found); found->deleteLater(); found = nullptr; int i = tabs->currentIndex(); if (i >= 0) pages->setCurrentWidget(page(i)); settle(); } }
    void enter() { QString t = line->text().trimmed(); if (t.isEmpty()) { leaveSearch(); return; } if (searching) { search(t); return; } auto e = cur(); if (t.startsWith('~')) t = QDir::homePath() + t.mid(1); if (QFileInfo(t).isFile() || t.contains("://")) { openPath(t); leaveSearch(); } else e->go(t); }
    void search(const QString &t) {
        auto e = cur(); if (!e) return; if (halt) *halt = true; halt = std::make_shared<std::atomic<bool>>(false); if (!found) { veil({0, 28}); found = new QTreeWidget; found->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); new Glide(found); found->setFrameShape(QFrame::NoFrame); found->setRootIsDecorated(false); found->setHeaderLabels({S("IDS_SHV_COLUMN_NAME"), TR("Folder")}); found->setColumnWidth(0, 300); found->setItemDelegate(new Rows(found)); found->setContextMenuPolicy(Qt::CustomContextMenu); pages->addWidget(found);
            connect(found, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *i) { QString p = i->data(0, Qt::UserRole).toString(); if (QFileInfo(p).isDir()) { QTimer::singleShot(0, this, [this, p] { leaveSearch(); cur()->go(p); }); } else openPath(p); }); connect(found, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *i) { if (i && !pane->isHidden()) preview(i->data(0, Qt::UserRole).toString()); }); connect(found, &QWidget::customContextMenuRequested, this, [this](QPoint q) { auto i = found->itemAt(q); if (!i) return; QString p = i->data(0, Qt::UserRole).toString(); QMenu m; m.addAction(TR("&Otwórz"), this, [p] { openPath(p); }); m.addAction(TR("Otwórz &lokalizację pliku"), this, [this, p] { QTimer::singleShot(0, this, [this, p] { leaveSearch(); reveal(p); }); }); m.exec(found->viewport()->mapToGlobal(q)); }); }
        found->clear(); pages->setCurrentWidget(found); cmd->hide(); bBack->setEnabled(true); picked->clear(); count->setText(TR("Szukanie…")); settle(); auto stop = halt; const QString root = e->real(e->cur); QPointer<Window> me(this); const bool hid = e->md->filter() & QDir::Hidden;
        QThreadPool::globalInstance()->start([me, stop, root, t, hid] {
            QStringList hit; int n = 0; auto flush = [&](bool end) { QMetaObject::invokeMethod(qApp, [me, stop, hit, n, end] { if (!me || *stop || !me->found) return; Icons ic; for (auto &p : hit) { QFileInfo f(p); auto i = new QTreeWidgetItem(me->found, {f.fileName(), f.path().replace(QDir::homePath(), "~")}); i->setIcon(0, ic.icon(f)); i->setData(0, Qt::UserRole, p); } me->count->setText(end ? n ? TR("Znaleziono: %1").arg(n) : TR("Nic nie znaleziono.") : TR("Szukanie…")); }, Qt::QueuedConnection); hit.clear(); };
            QDirIterator i(root, QDir::AllEntries | QDir::NoDotAndDotDot | (hid ? QDir::Hidden : QDir::Filter(0)), QDirIterator::Subdirectories); QElapsedTimer c; c.start(); while (i.hasNext() && !*stop && n < 2000) { i.next(); if (i.fileName().contains(t, Qt::CaseInsensitive)) { hit << i.filePath(); n++; } if (c.elapsed() > 200) { c.restart(); if (!hit.isEmpty()) flush(false); } } if (!*stop) flush(true);
        });
    }

    // ---- własna ramka: cień, krawędzie do zmiany rozmiaru i belka z kartami
    QWidget *body = new QWidget; Title *bar = new Title; QVBoxLayout *outer = nullptr; QList<Cap *> caps; QHBoxLayout *capRow = nullptr; Btn *plus = nullptr;
    bool full() const { return windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen); }
    QtWaylandClient::QWaylandWindow *wl() const { return windowHandle() ? dynamic_cast<QtWaylandClient::QWaylandWindow *>(windowHandle()->handle()) : nullptr; }
    void frame() {   // po zmianie motywu, maksymalizacji albo rozmiaru
        auto &f = Frame::get(); const bool m = full(); const int b = m ? 0 : f.border, o = m ? 0 : Frame::M; outer->setContentsMargins(o + b, o + b, o + b, o + b); setMinimumSize(560 + 2 * o, 380 + 2 * o);
        if (auto w = wl()) w->setCustomMargins(QMargins(o, o, o, o)); if (windowHandle()) windowHandle()->setMask(m ? QRegion() : QRegion(rect().adjusted(o - 8, o - 8, 8 - o, 8 - o))); update();
    }
    void skin() { Frame::get().load(); capRow->setSpacing(Frame::get().v.value("window.button.spacing").toInt()); for (auto c : caps) c->fit(); frame(); bar->update(); tabs->update(); plus->update(); }
    Qt::Edges edges(QPoint p) const { if (full()) return {}; const QRect r = rect().adjusted(Frame::M, Frame::M, -Frame::M, -Frame::M); const int c = 14; Qt::Edges e; const bool l = p.x() < r.left() + 3, t = p.y() < r.top() + 3, x = p.x() > r.right() - 3, y = p.y() > r.bottom() - 3; if (!l && !t && !x && !y) return e; if (l || p.x() < r.left() + c) e |= Qt::LeftEdge; else if (x || p.x() > r.right() - c) e |= Qt::RightEdge; if (t || p.y() < r.top() + c) e |= Qt::TopEdge; else if (y || p.y() > r.bottom() - c) e |= Qt::BottomEdge; return e; }
    void mouseMoveEvent(QMouseEvent *e) override { const auto d = edges(e->pos()); const bool h = d & (Qt::LeftEdge | Qt::RightEdge), v = d & (Qt::TopEdge | Qt::BottomEdge); setCursor(!d ? Qt::ArrowCursor : h && v ? (bool(d & Qt::LeftEdge) == bool(d & Qt::TopEdge) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor) : h ? Qt::SizeHorCursor : Qt::SizeVerCursor); }
    void mousePressEvent(QMouseEvent *e) override { if (auto d = edges(e->pos()); d && e->button() == Qt::LeftButton) windowHandle()->startSystemResize(d); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); const bool m = full(); const int o = m ? 0 : Frame::M; Frame::get().on = isActiveWindow(); Frame::get().paint(p, rect().adjusted(o, o, -o, -o), bar->height(), m); }
    void changeEvent(QEvent *e) override { QWidget::changeEvent(e); if (!outer) return; if (e->type() == QEvent::WindowStateChange) { frame(); for (auto c : caps) c->update(); } else if (e->type() == QEvent::ActivationChange) { Frame::get().on = isActiveWindow(); update(); bar->update(); for (auto c : caps) c->update(); tabs->update(); plus->update(); } else if (e->type() == QEvent::StyleChange || e->type() == QEvent::PaletteChange) QTimer::singleShot(200, this, [this] { skin(); }); }

    Window() {
        Frame::get().load(); setWindowFlag(Qt::FramelessWindowHint); setAttribute(Qt::WA_TranslucentBackground); setMouseTracking(true); outer = new QVBoxLayout(this); outer->setSpacing(0); outer->addWidget(body); body->setCursor(Qt::ArrowCursor); resize(cfg().value("files/size", QSize(1080, 700)).toSize() + QSize(2 * Frame::M, 2 * Frame::M)); winId(); auto v = new QVBoxLayout(body); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0); bar->setFixedHeight(40); auto th0 = new QHBoxLayout(bar); th0->setContentsMargins(6, 0, 6, 0); th0->setSpacing(4); th0->addWidget(tabs, 0, Qt::AlignBottom);
        bar->menu = [this] { if (auto w = wl(); w && w->shellSurface()) if (auto d = w->display()->lastInputDevice()) w->shellSurface()->showWindowMenu(d); }; auto add = new Btn("newtab", TR("Nowa karta (Ctrl+T)")); th0->addWidget(add); plus = add; add->cap = true; th0->addStretch(); auto ch = capRow = new QHBoxLayout; ch->setSpacing(Frame::get().v.value("window.button.spacing").toInt()); th0->addLayout(ch); for (auto &[i, t] : QList<std::pair<QString, QString>>{{"iconify", TR("Minimalizuj")}, {"max", TR("Maksymalizuj")}, {"close", TR("Zamknij")}}) { auto c = new Cap(i, t); caps << c; ch->addWidget(c); } v->addWidget(bar);
        connect(caps[0], &QAbstractButton::clicked, this, [this] { showMinimized(); }); connect(caps[1], &QAbstractButton::clicked, this, [this] { if (isMaximized()) showNormal(); else showMaximized(); }); connect(caps[2], &QAbstractButton::clicked, this, [this] { close(); }); frame();
        tabs->gone = [this](QWidget *w) { gone(w); }; connect(add, &QAbstractButton::clicked, this, [this] { open("home:"); }); connect(tabs, &QTabBar::currentChanged, this, [this](int i) { turn(i); }); connect(tabs, &QTabBar::tabBarClicked, this, [this](int i) { if (found && i == tabs->currentIndex()) turn(i); }); connect(tabs, &QTabBar::tabCloseRequested, this, [this](int i) { QTimer::singleShot(0, this, [this, i] { shut(i); }); });
        connect(tabs, &QWidget::customContextMenuRequested, this, [this](QPoint q) { int i = tabs->tabAt(q); if (i < 0) return; auto e = qobject_cast<Explorer *>(page(i)); QMenu m; m.addAction(TR("&Powiel kartę"), this, [this, e] { open(e->cur); }); m.addAction(TR("Przenieś do &nowego okna"), this, [this, e, i] { QProcess::startDetached(QCoreApplication::applicationFilePath(), {"explorer", e->cur}); shut(i); })->setEnabled(tabs->count() > 1); m.addSeparator(); m.addAction(TR("&Zamknij kartę"), this, [this, i] { shut(i); }); m.addAction(TR("Zamknij &inne karty"), this, [this, i] { for (int k = tabs->count() - 1; k >= 0; k--) if (k != i) shut(k); })->setEnabled(tabs->count() > 1); m.exec(tabs->mapToGlobal(q)); });
        auto nav = new QWidget; nav->setFixedHeight(48); auto n = new QHBoxLayout(nav); n->setContentsMargins(8, 4, 8, 4); n->setSpacing(4); v->addWidget(nav); n->addWidget(bBack = new Btn("back", TR("Wstecz"))); n->addWidget(bFwd = new Btn("forward", TR("Dalej"))); n->addWidget(bUp = new Btn("up", TR("W górę"))); n->addWidget(bRe = new Btn("refresh", TR("Odśwież (F5)")));
        pill->setFixedHeight(36); auto ph = new QHBoxLayout(pill); ph->setContentsMargins(8, 2, 6, 2); ph->addWidget(omni, 1); omni->addWidget(crumbs); omni->addWidget(line); line->setFrame(false); line->setStyleSheet("QLineEdit { background: transparent; border: none; padding: 0 6px; }"); pill->focus = [this] { return line->hasFocus(); }; auto se = new Btn("search", TR("Szukaj (Ctrl+F)")); se->setFixedSize(34, 28); ph->addWidget(se); n->addWidget(pill, 1);
        crumbs->go = [this](QString p) { cur()->go(p); }; crumbs->edit = [this] { type(false); }; connect(se, &QAbstractButton::clicked, this, [this] { if (found || omni->currentWidget() == line) leaveSearch(), sync(cur()); else type(true); }); connect(line, &QLineEdit::returnPressed, this, [this] { enter(); }); line->installEventFilter(this);
        connect(bBack, &QAbstractButton::clicked, this, [this] { if (found) turn(tabs->currentIndex()); else if (auto e = cur()) { way = -1; e->aBack->trigger(); way = 0; } }); connect(bFwd, &QAbstractButton::clicked, this, [this] { if (auto e = cur()) { way = 1; e->aFwd->trigger(); way = 0; } }); connect(bUp, &QAbstractButton::clicked, this, [this] { if (auto e = cur()) e->up(); }); connect(bRe, &QAbstractButton::clicked, this, [this] { if (auto e = cur()) e->go(e->cur, false); });
        auto sp = new QSplitter; sp->setHandleWidth(4); v->addWidget(sp, 1); auto left = new QWidget; auto lv = new QVBoxLayout(left); lv->setContentsMargins(8, 4, 4, 6); lv->setSpacing(2); auto sa = new QScrollArea; sa->setWidgetResizable(true); new Glide(sa); sa->setFrameShape(QFrame::NoFrame); sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); auto sw = new QWidget; side = new QVBoxLayout(sw); side->setContentsMargins(0, 0, 4, 0); side->setSpacing(0); sa->setWidget(sw); for (QWidget *w : {(QWidget *)sa->viewport(), sw}) w->setAutoFillBackground(false); lv->addWidget(sa, 1);
        auto set = new Item({}, TR("Ustawienia"), {}); set->gear = true; lv->addWidget(set); connect(set, &QAbstractButton::clicked, this, [this, set] { options(set->mapToGlobal(QPoint(0, 0))); }); sp->addWidget(left);
        auto r = new QVBoxLayout(right); r->setContentsMargins(4, 0, 8, 0); r->setSpacing(6); sp->addWidget(right); sp->setStretchFactor(1, 1); sp->setCollapsible(1, false); sp->setSizes({cfg().value("files/side", 230).toInt(), 850}); connect(sp, &QSplitter::splitterMoved, this, [this, sp] { setProperty("side", sp->sizes()[0]); });
        cmd = new Card; cmd->setFixedHeight(46); auto c = new QHBoxLayout(cmd); c->setContentsMargins(8, 0, 8, 0); c->setSpacing(2); r->addWidget(cmd); auto btn = [&](const char *i, const QString &t, std::function<void(Explorer *)> f, const QString &s = {}) { auto b = new Btn(i, t, s); c->addWidget(b); if (f) connect(b, &QAbstractButton::clicked, this, [this, f] { if (auto e = cur()) f(e); }); return b; };
        bNew = btn("new", TR("Nowy"), {}, TR("Nowy")); auto nm = new QMenu(this); nm->addAction(QIcon(sign("newfolder", ink(), card())), S("FCIDM_SHVIEW_NEWFOLDER"), this, [this] { cur()->newFolder(); }); nm->addAction(QIcon(sign("newfile", ink(), card())), TR("&Dokument tekstowy"), this, [this] { cur()->newText(); }); bNew->menu(nm);
        bCut = btn("cut", TR("Wytnij"), [](auto e) { e->clip(true); }); bCopy = btn("copy", TR("Kopiuj"), [](auto e) { e->clip(false); }); bPaste = btn("paste", TR("Wklej"), [](auto e) { e->paste(); }); bRen = btn("rename", TR("Zmień nazwę"), [](auto e) { e->rename(); }); bRest = btn("restore", TR("Przywróć"), [](auto e) { e->restore(); }, TR("Przywróć")); bDel = btn("delete", TR("Usuń"), [](auto e) { e->del(); }); bEmpty = btn("delete", TR("Opróżnij Kosz"), [](auto e) { e->askEmpty(); }, TR("Opróżnij Kosz")); bProp = btn("props", TR("Właściwości"), [](auto e) { e->props(); }); c->addStretch();
        bSel = btn("select", TR("Zaznaczanie"), {}); auto sm = new QMenu(this); sm->addAction(QIcon(sign("selall", ink(), card())), TR("Zaznacz &wszystko"), this, [this] { cur()->view()->selectAll(); }); sm->addAction(QIcon(sign("selinv", ink(), card())), TR("&Odwróć zaznaczenie"), this, [this] { auto e = cur(); auto i = e->tv->rootIndex(); int k = e->md->rowCount(i); if (k) e->tv->selectionModel()->select(QItemSelection(e->md->index(0, 0, i), e->md->index(k - 1, e->md->columnCount() - 1, i)), QItemSelectionModel::Toggle); }); sm->addAction(QIcon(sign("selnone", ink(), card())), TR("W&yczyść zaznaczenie"), this, [this] { cur()->tv->clearSelection(); }); bSel->menu(sm);
        bSort = btn("sort", TR("Sortowanie"), {}); auto om = new QMenu(this); bSort->menu(om); auto g1 = new QActionGroup(om), g2 = new QActionGroup(om); for (auto &[t, k] : QList<std::pair<QString, int>>{{TR("&Nazwa"), 0}, {TR("&Data modyfikacji"), 3}, {TR("&Rozmiar"), 1}, {TR("&Typ"), 2}}) { auto a = om->addAction(t); a->setCheckable(true); a->setData(k); g1->addAction(a); } om->addSeparator(); for (auto &[t, k] : QList<std::pair<QString, int>>{{TR("R&osnąco"), 0}, {TR("&Malejąco"), 1}}) { auto a = om->addAction(t); a->setCheckable(true); a->setData(k); g2->addAction(a); }
        connect(om, &QMenu::aboutToShow, this, [=, this] { auto h = cur()->tv->header(); for (auto a : g1->actions()) a->setChecked(a->data().toInt() == h->sortIndicatorSection()); for (auto a : g2->actions()) a->setChecked(a->data().toInt() == int(h->sortIndicatorOrder())); }); connect(om, &QMenu::triggered, this, [=, this] { cur()->tv->sortByColumn(g1->checkedAction() ? g1->checkedAction()->data().toInt() : 0, Qt::SortOrder(g2->checkedAction() ? g2->checkedAction()->data().toInt() : 0)); });
        bView = btn("details", TR("Układ"), {}); auto vm = new QMenu(this); bView->menu(vm); auto g3 = new QActionGroup(vm); for (auto &[i, t, k] : QList<std::tuple<const char *, QString, int>>{{"details", TR("&Szczegóły"), -1}, {"list", TR("&Lista"), 0}, {"cards", TR("Ś&rednie ikony"), 64}, {"grid", TR("&Duże ikony"), 96}}) { auto a = vm->addAction(QIcon(sign(i, ink(), card())), t, this, [this, k] { for (int x = 0; x < tabs->count(); x++) if (auto e = qobject_cast<Explorer *>(page(x))) { if (e == cur()) veil({0, 0}); e->view(k); } settle(); }); a->setCheckable(true); a->setData(k); g3->addAction(a); } connect(vm, &QMenu::aboutToShow, this, [g3] { for (auto a : g3->actions()) a->setChecked(a->data().toInt() == cfg().value("files/view", 96).toInt()); });
        bPane = btn("pane", TR("Okienko informacji"), {}); bPane->setCheckable(true); connect(bPane, &QAbstractButton::toggled, this, [this](bool b) { drawer->go(b); if (b) status(); if (cfg().value("files/pane", false).toBool() != b) { cfg().setValue("files/pane", b); cfg().sync(); } });
        auto mid = new QHBoxLayout; mid->setSpacing(0); r->addLayout(mid, 1); auto body = new Card; auto bl = new QVBoxLayout(body); bl->setContentsMargins(5, 5, 5, 5); bl->addWidget(pages); mid->addWidget(body, 1); pane->setFixedWidth(260); auto pv = new QVBoxLayout(pane); pv->setContentsMargins(16, 16, 16, 16); pv->setSpacing(10); pPic->setAlignment(Qt::AlignCenter); pPic->setMinimumHeight(110); QFont bf = pName->font(); bf.setWeight(QFont::DemiBold); pName->setFont(bf); for (auto l : {pName, pInfo}) { l->setWordWrap(true); l->setTextFormat(Qt::PlainText); l->setTextInteractionFlags(Qt::TextSelectableByMouse); } pv->addWidget(pPic); pv->addWidget(pName); pv->addWidget(pInfo); pv->addStretch(); mid->addWidget(drawer = new Drawer(pane));
        auto st = new QHBoxLayout; st->setContentsMargins(10, 0, 10, 4); st->setSpacing(16); r->addLayout(st); for (auto l : {count, picked}) { l->setFixedHeight(26); st->addWidget(l); } st->addStretch();
        th.ready = [this] { if (auto e = cur()) { e->lv->viewport()->update(); if (!pane->isHidden()) { auto i = found ? found->currentItem() : nullptr; if (!found || i) preview(i ? i->data(0, Qt::UserRole).toString() : QString()); } } }; connect(dk, &Disks::changed, this, [this] { fillSide(); for (int i = 0; i < tabs->count(); i++) if (auto e = qobject_cast<Explorer *>(page(i)); e && e->cur == "home:") home(e); }); connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [this] { status(); });
        auto key = [this](const char *k, std::function<void()> f) { auto s = new QShortcut(QKeySequence(k), this); connect(s, &QShortcut::activated, this, f); };
        key("Ctrl+T", [this] { open("home:"); }); key("Ctrl+W", [this] { shut(tabs->currentIndex()); }); key("Ctrl+Tab", [this] { step(1); }); key("Ctrl+Shift+Tab", [this] { step(-1); }); key("Ctrl+N", [this] { QProcess::startDetached(QCoreApplication::applicationFilePath(), {"explorer"}); }); key("Ctrl+L", [this] { type(false); }); key("Alt+D", [this] { type(false); }); key("Ctrl+F", [this] { type(true); }); key("Alt+Left", [this] { bBack->click(); }); key("Alt+Right", [this] { bFwd->click(); }); key("Alt+Up", [this] { bUp->click(); }); key("F5", [this] { bRe->click(); }); key("Ctrl+H", [this] { hidden(!showHidden()); });
        fillSide();
    }
    void begin(const QString &p) { open(p); fillSide(); bPane->setChecked(cfg().value("files/pane", false).toBool()); }
    static bool showHidden() { return cfg().value("files/hidden", false).toBool(); }
    void hidden(bool b) { cfg().setValue("files/hidden", b); cfg().sync(); for (int i = 0; i < tabs->count(); i++) if (auto e = qobject_cast<Explorer *>(page(i))) { auto f = e->md->filter(); f.setFlag(QDir::Hidden, b); e->md->setFilter(f); } }
    void options(QPoint g) {
        QMenu m; auto h = m.addAction(TR("Pokaż &ukryte pliki") + "\tCtrl+H"); h->setCheckable(true); h->setChecked(showHidden()); connect(h, &QAction::toggled, this, [this](bool b) { hidden(b); }); auto am = m.addAction(TR("&Automatycznie montuj dyski wymienne")); am->setCheckable(true); am->setChecked(cfg().value("disks/automount", true).toBool()); connect(am, &QAction::toggled, this, [](bool b) { cfg().setValue("disks/automount", b); cfg().sync(); });
        m.addAction(TR("Przywróć domyślne &przypięcia"), this, [this] { cfg().remove("files/pins"); cfg().sync(); QTimer::singleShot(0, this, [this] { setPins(pins()); }); }); m.addSeparator(); m.addAction(icon("shell4"), TR("Wróć do &Eksploratora ReactOS"), this, [this] { const QString p = cur() ? cur()->cur : QString(); swapExplorer(false, p == "home:" ? "computer:" : p); close(); }); m.exec(g - QPoint(0, m.sizeHint().height()));
    }
    bool eventFilter(QObject *o, QEvent *e) override { if (o == line) { if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) { leaveSearch(); sync(cur()); return true; } if (e->type() == QEvent::FocusOut && !found && !line->text().isEmpty() && !searching) QTimer::singleShot(0, this, [this] { if (!line->hasFocus() && !found) leaveSearch(); }); if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut) pill->update(); } return QWidget::eventFilter(o, e); }
    void resizeEvent(QResizeEvent *e) override { QWidget::resizeEvent(e); frame(); if (const QString t = width() < 860 ? QString() : TR("Nowy"); bNew->text() != t) bNew->setText(t); int w = 110; for (auto c : caps) w += c->width() + 4; tabs->room = (full() ? width() : width() - 2 * Frame::M) - w; tabs->setElideMode(Qt::ElideRight); }   // przelicza szerokości kart
    void closeEvent(QCloseEvent *e) override { if (halt) *halt = true; if (!full()) cfg().setValue("files/size", size() - QSize(2 * Frame::M, 2 * Frame::M)); if (property("side").isValid()) cfg().setValue("files/side", property("side")); cfg().sync(); QWidget::closeEvent(e); }
};
}
