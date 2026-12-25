// Zegar i kalendarz po kliknięciu godziny na pasku zadań, jak w Windows 10: duża godzina z sekundami, data i przewijany miesiąc.
// Kliknięcie nazwy miesiąca pokazuje miesiące, a potem lata. Dołącza to tylko shell.cpp, po start10.h (te same kolory co menu Start).
#pragma once

class ClockPopup : public QWidget {
    enum View { Days, Months, Years }; enum Spot { None = -1, Date = 1000, Title, Up, Down, Link };
    enum { Side = 12, TimeY = 12, DateY = 70, LineY = 106, HeadY = 112, WeekY = 154, GridY = 184, GridH = 240, FootY = 430, W = 360, Hgt = 476 };
    int from, g, hot = None, view = Days; bool gone = false; QDate m, sel, today = QDate::currentDate(); QTime last; QTimer beat; QVariantAnimation rise, roll, zoom; double k = 0, pos = 0, a = 0, b = 0, z = 1; bool deeper = false; int wheel = 0;
    const QLocale loc{english() ? "en_US" : "pl_PL"}; const int first = english() ? QLocale::system().firstDayOfWeek() - 1 : 0;   // po polsku zawsze od poniedziałku, po angielsku według regionu
    static QColor ink(double o) { return start10::ink(o); } static QColor accent() { return start10::accent(); } static QFont px(int s) { return start10::px(s); }
    static QColor back() { return Theme::get().flat() ? qApp->palette().color(QPalette::Window) : start10::dark() ? QColor(0x1f, 0x1f, 0x1f) : QColor(0xf2, 0xf2, 0xf2); }
    // Każdy widok to nieskończona siatka; pozycja (pos) jest numerem jej górnego rzędu. Dni liczy się od dnia juliańskiego 0, który był poniedziałkiem.
    int cols() const { return view == Days ? 7 : 4; } int rows() const { return view == Days ? 6 : 4; } double rowH() const { return double(GridH) / rows(); } double colW() const { return double(W - 2 * Side) / cols(); }
    static int decade(int y) { return y - y % 10; }
    int top() const { return view == Days ? int((QDate(m.year(), m.month(), 1).toJulianDay() - first) / 7) : view == Months ? m.year() * 3 : decade(m.year()) / 4; }
    QDate dateAt(int i) const { return view == Days ? QDate::fromJulianDay(qint64(i) + first) : view == Months ? QDate(i / 12, i % 12 + 1, 1) : QDate(i, 1, 1); }
    bool inside(const QDate &d) const { return view == Days ? d.month() == m.month() && d.year() == m.year() : view == Months ? d.year() == m.year() : decade(d.year()) == decade(m.year()); }
    bool same(const QDate &x, const QDate &y) const { return view == Days ? x == y : x.year() == y.year() && (view == Years || x.month() == y.month()); }
    QString title() const { return view == Days ? loc.standaloneMonthName(m.month()) + " " + QString::number(m.year()) : view == Months ? QString::number(m.year()) : QString("%1–%2").arg(decade(m.year())).arg(decade(m.year()) + 9); }
    QRect spot(int s) const { switch (s) { case Date: return {Side, DateY, qMin(W - 2 * Side, QFontMetrics(px(15)).horizontalAdvance(loc.toString(today, longDate())) + 16), 28}; case Title: return {Side, HeadY, W - 2 * Side - 88, 40}; case Up: return {W - Side - 84, HeadY, 42, 40}; case Down: return {W - Side - 42, HeadY, 42, 40}; case Link: return {Side, FootY + 6, W - 2 * Side, 34}; } return {}; }
    static QString longDate() { return english() ? "dddd, MMMM d, yyyy" : "dddd, d MMMM yyyy"; }
    int at(QPointF q) const {
        const QPoint p = (q - QPointF(g, g)).toPoint(); for (int s : {Date, Title, Up, Down, Link}) if (spot(s).contains(p)) return s;
        if (!QRect(Side, GridY, W - 2 * Side, GridH).contains(p)) return None; return int((p.y() - GridY) / rowH()) * cols() + qMin(cols() - 1, int((p.x() - Side) / colW()));
    }
    int cell(int h) const { return top() * cols() + h; }   // numer na siatce dla pola pod wskaźnikiem
    void scroll() { roll.stop(); const double to = top(); if (!animationsOn() || std::abs(to - pos) > 40) { pos = to; update(); return; } a = pos; b = to; roll.start(); }
    void month(const QDate &d) { if (d.year() < 1601 || d.year() > 9990) return; m = QDate(d.year(), d.month(), 1); scroll(); }
    void step(int n) { month(view == Days ? m.addMonths(n) : m.addYears(view == Months ? n : n * 10)); }
    void to(int v, const QDate &d) { deeper = v < view; view = v; roll.stop(); m = QDate(d.year(), d.month(), 1); pos = top(); hot = None; zoom.stop(); if (animationsOn()) { z = 0; zoom.start(); } else z = 1; update(); }
    void now() { sel = {}; if (view != Days) to(Days, today); else month(today); update(); }
    void hit(int h) {
        if (h == None) return; if (h == Date) now(); else if (h == Title) { if (view < Years) to(view + 1, m); } else if (h == Up) step(-1); else if (h == Down) step(1); else if (h == Link) { leave(); launch("control date"); }
        else { const QDate d = dateAt(cell(h)); if (view != Days) to(view - 1, view == Years ? QDate(d.year(), m.month(), 1) : d); else { sel = d; if (!inside(d)) month(d); update(); } }
    }
    void leave() { if (gone) return; gone = true; hide(); deleteLater(); }
public:
    ClockPopup(QWidget *bar, int edge) : QWidget(bar, Qt::Popup | Qt::FramelessWindowHint), from(edge), g(Theme::get().flat() ? 6 : 0) {
        setAttribute(Qt::WA_TranslucentBackground); setAttribute(Qt::WA_DeleteOnClose); setWindowTitle(TR("Kalendarz")); setAccessibleName(TR("Kalendarz")); setMouseTracking(true); setFocusPolicy(Qt::StrongFocus); setFixedSize(W + 2 * g, Hgt + 2 * g); m = QDate(today.year(), today.month(), 1); pos = top();
        auto anim = [this](QVariantAnimation &v, int ms, auto f) { v.setStartValue(0.); v.setEndValue(1.); v.setDuration(ms); v.setEasingCurve(motion::metroCurve()); connect(&v, &QVariantAnimation::valueChanged, this, [this, f](const QVariant &x) { f(x.toDouble()); update(); }); };
        anim(rise, 220, [this](double t) { k = t; }); anim(roll, 320, [this](double t) { pos = a + (b - a) * t; }); anim(zoom, 220, [this](double t) { z = t; }); if (animationsOn()) rise.start(); else k = 1;
        connect(&beat, &QTimer::timeout, this, [this] { const QTime t = QTime::currentTime(); if (t.second() == last.second()) return; last = t; if (const QDate d = QDate::currentDate(); d != today) { today = d; update(); } else update(0, 0, width(), g + DateY); }); beat.start(100);
    }
    QSize sizeHint() const override { return size(); }
protected:
    void hideEvent(QHideEvent *) override { if (!gone) { gone = true; deleteLater(); } }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); p.setOpacity(k); const double d = (1 - k) * 24; p.translate(g + (from == 2 ? -d : from == 3 ? d : 0), g + (from == 0 ? d : from == 1 ? -d : 0));
        const double r = g ? 8 : 0; p.setPen(QPen(ink(.18), 1)); p.setBrush(back()); p.drawRoundedRect(QRectF(.5, .5, W - 1, Hgt - 1), r, r); const double soft = g ? 4 : 0;
        auto glow = [&](const QRectF &q) { p.setPen(Qt::NoPen); p.setBrush(ink(.1)); p.drawRoundedRect(q, soft, soft); };
        QFont big = px(44); big.setWeight(QFont::Light); p.setFont(big); p.setPen(ink(.96)); p.drawText(QRect(Side + 6, TimeY, W - 2 * Side, 56), Qt::AlignVCenter, QTime::currentTime().toString("HH:mm:ss"));
        p.setFont(px(15)); if (hot == Date) glow(spot(Date)); p.setPen(accent()); p.drawText(spot(Date).adjusted(8, 0, 0, 0), Qt::AlignVCenter, loc.toString(today, longDate()));
        p.fillRect(QRectF(0, LineY, W, 1), ink(.12)); p.fillRect(QRectF(0, FootY, W, 1), ink(.12));
        if (hot == Title && view < Years) glow(spot(Title)); QString t = title(); t[0] = t[0].toUpper(); p.setPen(ink(.96)); p.drawText(spot(Title).adjusted(8, 0, 0, 0), Qt::AlignVCenter, t);
        for (int s : {Up, Down}) { if (hot == s) glow(spot(s)); const QPointF c = QRectF(spot(s)).center(); const double y = s == Up ? 3 : -3; p.setPen(QPen(ink(.9), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush); p.drawPolyline(QPolygonF{c + QPointF(-6, y), c + QPointF(0, -y), c + QPointF(6, y)}); }
        if (hot == Link) glow(spot(Link)); p.setFont(px(13)); p.setPen(accent()); p.drawText(spot(Link).adjusted(8, 0, 0, 0), Qt::AlignVCenter, TR("Ustawienia daty i godziny"));
        const double cw = colW(), rh = rowH(); if (view == Days) { p.setPen(ink(.75)); for (int i = 0; i < 7; i++) p.drawText(QRectF(Side + i * cw, WeekY, cw, GridY - WeekY), Qt::AlignCenter, loc.standaloneDayName((first + i) % 7 + 1, QLocale::ShortFormat).left(2)); }
        const QRectF area(Side, GridY, W - 2 * Side, GridH); p.setClipRect(area); p.setOpacity(k * z); if (z < 1) { const double s = deeper ? .85 + .15 * z : 1.15 - .15 * z; p.translate(area.center()); p.scale(s, s); p.translate(-area.center()); }
        p.setFont(px(view == Days ? 14 : 15)); const int r0 = int(std::floor(pos));
        for (int y = r0; y <= r0 + rows(); y++) for (int x = 0; x < cols(); x++) {
            const QDate c = dateAt(y * cols() + x); const QRectF q = QRectF(Side + x * cw, GridY + (y - pos) * rh, cw, rh).adjusted(1, 1, -1, -1); const bool now = same(c, today), over = roll.state() != QAbstractAnimation::Running && hot >= 0 && hot < Date && cell(hot) == y * cols() + x, picked = view == Days && sel.isValid() && c == sel;
            if (now) { p.setPen(Qt::NoPen); p.setBrush(accent()); p.drawRoundedRect(q, soft, soft); }
            if (over || picked) { p.setBrush(Qt::NoBrush); p.setPen(QPen(picked ? now ? ink(.96) : accent() : ink(.45), 2)); p.drawRoundedRect(q.adjusted(1, 1, -1, -1), soft, soft); }
            p.setPen(now ? start10::dark() ? QColor(Qt::black) : QColor(Qt::white) : ink(inside(c) ? .96 : .42)); p.drawText(q, Qt::AlignCenter, view == Days ? QString::number(c.day()) : view == Months ? loc.standaloneMonthName(c.month(), QLocale::ShortFormat) : QString::number(c.year()));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override { if (const int h = at(e->position()); h != hot) { hot = h; setCursor(h == Date || h == Link ? Qt::PointingHandCursor : Qt::ArrowCursor); update(); } }
    void leaveEvent(QEvent *) override { hot = None; update(); }
    void mousePressEvent(QMouseEvent *e) override { if (!rect().contains(e->position().toPoint())) return leave(); if (e->button() == Qt::LeftButton) hit(at(e->position())); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { mousePressEvent(e); }
    void wheelEvent(QWheelEvent *e) override { wheel += e->angleDelta().y(); for (; wheel >= 120; wheel -= 120) step(-1); for (; wheel <= -120; wheel += 120) step(1); e->accept(); }
    void keyPressEvent(QKeyEvent *e) override {
        const int key = e->key(), by = key == Qt::Key_Left ? -1 : key == Qt::Key_Right ? 1 : key == Qt::Key_Up ? -7 : key == Qt::Key_Down ? 7 : 0;
        if (key == Qt::Key_Escape) leave(); else if (key == Qt::Key_PageUp) step(-1); else if (key == Qt::Key_PageDown) step(1); else if (key == Qt::Key_Home) now();
        else if (by && view == Days) { sel = (sel.isValid() ? sel : today).addDays(by); if (!inside(sel)) month(sel); update(); }
    }
};
