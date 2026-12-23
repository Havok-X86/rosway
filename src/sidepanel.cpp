#include <QFileSystemWatcher>
// Panel boczny na wzór paska funkcji (charms) z Windows 8: wskaźnik w prawym górnym rogu pokazuje kwadrat, kliknięcie kwadratu wysuwa panel.
// Na górze panelu są zakładki: szybkie ustawienia (kafelki i suwaki) i powiadomienia (ta sama historia co pod dzwonkiem na pasku LiberNT).
#include <QVariantAnimation>
#include "ros.h"
#include "motion.h"
#include "hass.h"
#include "media.h"
#include "toplevels.h"
#include <QJsonArray>
#include <QLineEdit>
#include <QRegularExpression>
#include <LayerShellQt/Window>
#include <QAbstractButton>
#include <QAnimationDriver>
#include <QApplication>
#include <QElapsedTimer>
#include <QBoxLayout>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSaveFile>
#include <QStorageInfo>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
#include <QWindow>
#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
using namespace ros;
using namespace motion;
using LW = LayerShellQt::Window;

bool startsUp(const AppEntry &e); void setStartsUp(const AppEntry &e, bool on);

namespace {
const int kCorner = 2, kHint = 56, kBelow = 48, kWidth = 345;

LW *layer(QWidget *w, QScreen *s, LW::Layer l, const char *scope, LW::Anchors a) {
    w->setAttribute(Qt::WA_TranslucentBackground); w->setWindowFlag(Qt::FramelessWindowHint); w->winId(); w->windowHandle()->setScreen(s);
    auto x = LW::get(w->windowHandle()); x->setLayer(l); x->setScope(scope); x->setAnchors(a); return x;
}
// układ jak w Windows 8 (ostre krawędzie, cienkie duże nagłówki), kolory z motywu RosWay
QColor back() { auto &t = Theme::get(); return t.flat() ? t.palette().color(QPalette::Window) : t.palette().color(QPalette::Highlight); }
QColor fore() { auto &t = Theme::get(); return t.flat() ? t.palette().color(QPalette::WindowText) : t.palette().color(QPalette::HighlightedText); }
QColor onBack() { auto &t = Theme::get(); return t.palette().color(t.flat() ? QPalette::Highlight : QPalette::HighlightedText); }   // włączone
QColor onFore() { auto &t = Theme::get(); return t.palette().color(t.flat() ? QPalette::HighlightedText : QPalette::Highlight); }
void ring(QPainter &p, const QRect &r) { p.save(); p.setBrush(Qt::NoBrush); p.setPen(QPen(fore(), 1, Qt::DotLine)); p.drawRect(r.adjusted(0, 0, -1, -1)); p.restore(); }
void knob(QPainter &p, const QRect &s, double on) {   // przełącznik 40×16
    QColor a = fore(), b = fore(); a.setAlpha(60); b.setAlpha(150); p.fillRect(s.adjusted(2, 2, -2, -2), mix(a, onBack(), on)); p.setPen(QPen(b, 1)); p.setBrush(Qt::NoBrush); p.drawRect(s.adjusted(0, 0, -1, -1)); p.fillRect(QRectF(s.x() + on * 30, s.y() - 1, 10, 18), fore());
}
QColor bright() { return onBack(); }    // wskazówki i paski

// ---- ruch jak w Windows 8: cubic-bezier(0.1, 0.9, 0.2, 1), treść wjeżdża z 40 px rzędami, naciśnięty kafelek maleje do 97,5%
double eased(double t, double ms) { return metroCurve().valueForProgress(qBound(0.0, t / ms, 1.0)); }
struct Bands {   // obraz treści pocięty na rzędy (widżety z własnością „row”), które wjeżdżają jeden po drugim
    QPixmap pm; QList<int> cut; static constexpr int Step = 28, Most = 7, Len = 420;
    void take(QWidget *w) {
        pm = w->grab(); cut = {0}; for (auto c : w->findChildren<QWidget *>()) if (c->property("row").toBool() && c->isVisibleTo(w)) { int y = c->mapTo(w, QPoint()).y(); if (y > 0 && y < w->height() && !cut.contains(y)) cut << y; }
        std::sort(cut.begin(), cut.end()); cut << w->height();
    }
    int total() const { return Len + Step * qMin<int>(Most, cut.size() - 2); }
    void draw(QPainter &p, QPointF at, double t) const {
        const double d = pm.devicePixelRatio(); for (int i = 0; i + 1 < cut.size(); i++) { const double k = t - Step * qMin(Most, i); if (k <= 0) continue; p.setOpacity(qMin(1.0, k / 170)); const int y = cut[i], h = cut[i + 1] - y; p.drawPixmap(QPointF(at.x() + 40 * (1 - eased(k, Len)), at.y() + y), pm, QRectF(0, y * d, pm.width(), h * d)); }
        p.setOpacity(1);
    }
};
struct Enter : QWidget {   // nakładka przy zmianie zakładki; pod nią działa już prawdziwa treść
    Bands b; QVariantAnimation a; double t = 0;
    Enter(QWidget *over) : QWidget(over->parentWidget()) {
        setAttribute(Qt::WA_TransparentForMouseEvents); b.take(over); setGeometry(over->geometry()); a.setStartValue(0.0); a.setEndValue(double(b.total())); a.setDuration(b.total());
        connect(&a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { t = v.toDouble(); update(); }); connect(&a, &QVariantAnimation::finished, this, [this] { hide(); deleteLater(); }); show(); raise(); a.start();
    }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), back()); b.draw(p, {0, 0}, t); }
};
template <class W> W *row(W *w) { w->setProperty("row", true); return w; }
QFont metro(int px, bool light = false) {   // odpowiednik Segoe UI: pierwsza czcionka z odmianą Light
    static const QString fam = [] { for (auto f : {"Segoe UI", "Selawik", "Open Sans", "Noto Sans", "Ubuntu Sans", "Lato"}) if (QFontDatabase::styles(f).contains("Light")) return QString(f); return QString(QFontDatabase::hasFamily("Noto Sans") ? "Noto Sans" : "Source Sans Pro"); }();
    QFont f(fam); f.setPixelSize(px); f.setWeight(light ? QFont::Light : QFont::Normal); return f;
}
QColor wash(int a) { QColor c = fore(); c.setAlpha(a); return c; }
QPixmap glyph(const char *n, const QColor &c, int z = 20) {
    QPixmap m(QString("%1/liber/%2-32.png").arg(dataDir(), n)); if (m.isNull()) return m; QPainter p(&m); p.setCompositionMode(QPainter::CompositionMode_SourceIn); p.fillRect(m.rect(), c); p.end();
    const double r = qApp->devicePixelRatio(); m = m.scaled(QSize(z, z) * r, Qt::KeepAspectRatio, Qt::SmoothTransformation); m.setDevicePixelRatio(r); return m;
}

struct Button : QAbstractButton {   // wspólne: najechanie, obwódka fokusu
    Fade hov{this, 160}, prs{this, 167};
    Button() { setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); connect(this, &QAbstractButton::pressed, this, [this] { prs.to(1); }); connect(this, &QAbstractButton::released, this, [this] { prs.to(0); }); }
    void enterEvent(QEnterEvent *e) override { hov.to(1); QAbstractButton::enterEvent(e); }
    void leaveEvent(QEvent *e) override { hov.to(0); QAbstractButton::leaveEvent(e); }
    void squeeze(QPainter &p) { if (prs.v <= 0) return; const double k = 1 - .025 * prs.v; p.setRenderHint(QPainter::SmoothPixmapTransform); p.translate(width() / 2.0, height() / 2.0); p.scale(k, k); p.translate(-width() / 2.0, -height() / 2.0); }
    void frame(QPainter &p, const QColor &bg) { p.fillRect(rect(), bg); if (hasFocus()) ring(p, rect()); }
};
struct Tab : Button {   // nagłówki jak w Metro: duży cienki napis, nieaktywny przygaszony
    int count = 0;
    Tab(const QString &t) { setText(t); setCheckable(true); setAutoExclusive(true); setFont(metro(18, true)); setCursor(Qt::PointingHandCursor); }
    QSize sizeHint() const override { return {QFontMetrics(metro(18, true)).horizontalAdvance(text()) + 2 + (count ? 20 : 0), 40}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const QColor c = isChecked() ? fore() : wash(130 + 70 * hov.v); p.setPen(c); p.setFont(metro(18, true)); p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, text());
        if (count) { p.setFont(metro(11)); p.drawText(QRect(QFontMetrics(metro(18, true)).horizontalAdvance(text()) + 4, 6, 18, 16), Qt::AlignLeft | Qt::AlignVCenter, QString::number(count)); }
        if (hasFocus()) { p.setPen(QPen(fore(), 1, Qt::DotLine)); p.drawRect(rect().adjusted(0, 0, -1, -1)); }
    }
};
bool easyMode() { return cfg().value("sidepanel/easy", false).toBool(); }   // tryb ułatwiony: lewy przycisk otwiera opcje, prawy przełącza od razu
QString moreTip() { return easyMode() ? TR("Prawy przycisk: przełącz od razu") : TR("Prawy przycisk: więcej opcji"); }
struct Tile : Button {   // symbol nad podpisem, trzy w rzędzie; włączony ma wypełnione tło; prawy przycisk otwiera opcje
    std::function<void()> more; void contextMenuEvent(QContextMenuEvent *e) override { if (more) { e->accept(); more(); } }
    const char *ic; QString sub; bool on = false, info = false; Fade lit{this, 220}, del{this, 180}, pop{this, 260}; QIcon pic;   // info: podpis to nazwa sieci albo urządzenia
    Tile(const char *i, const QString &t) : ic(i) { setText(t); setFixedHeight(88); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); setAccessibleName(t); setToolTip(t); }
    QSize sizeHint() const override { return {98, 88}; }
    QSize minimumSizeHint() const override { return {60, 88}; }
    void set(bool o, const QString &s, bool i = false) { if (on == o && sub == s && info == i) return; on = o; lit.to(o); sub = s; info = i; setToolTip(text() + ": " + s + (more ? "\n" + moreTip() : QString())); setAccessibleDescription(s); update(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); if (pop.goal) { p.setOpacity(pop.v); const double k = .85 + .15 * pop.v; p.translate(width() / 2.0, height() / 2.0); p.scale(k, k); p.translate(-width() / 2.0, -height() / 2.0); } if (!isEnabled()) p.setOpacity(.4); squeeze(p); const QColor f = mix(fore(), onFore(), lit.v); frame(p, mix(wash(32 * hov.v + 20 * prs.v), onBack().lighter(100 + 8 * hov.v), lit.v));
        if (pic.isNull()) p.drawPixmap((width() - 32) / 2, 12, glyph(ic, f, 32)); else pic.paint(&p, QRect((width() - 32) / 2, 12, 32, 32)); p.setFont(metro(12)); p.setPen(f); const QRect r(4, 49, width() - 8, 34); const QString t = info && !sub.isEmpty() ? sub : text();
        const QFontMetrics m(metro(12)); if (info || !t.contains(' ') || m.horizontalAdvance(t) <= r.width()) p.drawText(r, Qt::AlignHCenter | Qt::AlignTop, m.elidedText(t, Qt::ElideRight, r.width())); else p.drawText(r, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, t);
        if (del.v > 0) { p.setOpacity(del.v); const QRect x(width() - 22, 4, 18, 18); p.fillRect(x, fore()); p.drawPixmap(x.x() + 4, x.y() + 4, glyph("rw_dismiss", back(), 10)); }
    }
};
struct Small : Button {   // sam symbol albo przycisk z ramką; link: sam napis, jak „Zmień ustawienia komputera”
    const char *ic; bool link = false;
    Small(const char *i, const QString &tip, int z = 32) : ic(i) { setToolTip(tip); setAccessibleName(tip); if (ic) setFixedSize(z, z); else { setText(tip); setToolTip({}); setFixedHeight(30); setFont(metro(13)); } }
    QSize sizeHint() const override { return ic ? size() : QSize(QFontMetrics(metro(13)).horizontalAdvance(text()) + (link ? 2 : 30), 30); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (!ic) { const bool inv = !link && isDown(); frame(p, inv ? fore() : wash(link ? 0 : 45 * hov.v)); if (!link) { p.setPen(QPen(fore(), 2)); p.setBrush(Qt::NoBrush); p.drawRect(rect().adjusted(1, 1, -1, -1)); } p.setFont(metro(13)); p.setPen(inv ? back() : link ? wash(200 + 55 * hov.v) : fore()); p.drawText(rect(), link ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignCenter, text()); return; }
        if (!isEnabled()) p.setOpacity(.4); frame(p, wash(isEnabled() ? 40 * hov.v + 20 * prs.v : 0)); const int z = width() < 30 ? 12 : 20; p.drawPixmap((width() - z) / 2, (height() - z) / 2, glyph(ic, fore(), z));
    }
};
struct Slider : QSlider {   // gruby płaski pasek z prostokątnym uchwytem
    static constexpr int W = 10; Slider() : QSlider(Qt::Horizontal) { setFixedHeight(32); setAttribute(Qt::WA_Hover); }
    int at(double x) const { return minimum() + qRound(qBound(0.0, (x - W / 2.0) / qMax(1, width() - W), 1.0) * (maximum() - minimum())); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); if (!isEnabled()) p.setOpacity(.4); const int x = qRound(double(value() - minimum()) / qMax(1, maximum() - minimum()) * (width() - W)), y = height() / 2;
        p.fillRect(0, y - 5, width(), 10, wash(60)); p.fillRect(0, y - 5, x, 10, underMouse() ? bright().lighter(108) : bright()); p.fillRect(x, y - 10, W, 20, fore()); if (hasFocus()) { p.setPen(QPen(fore(), 1, Qt::DotLine)); p.drawRect(rect().adjusted(0, 0, -1, -1)); }
    }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) { setSliderDown(true); setValue(at(e->position().x())); } }
    void mouseMoveEvent(QMouseEvent *e) override { if (isSliderDown()) setValue(at(e->position().x())); }
    void mouseReleaseEvent(QMouseEvent *) override { setSliderDown(false); }
};
void thinBars(QAbstractScrollArea *a) { new Glide(a); const QColor c = fore(); a->verticalScrollBar()->setStyleSheet(QString("QScrollBar{background:transparent;width:8px;margin:0}QScrollBar::handle{background:rgba(%1,%2,%3,90);min-height:30px;margin-left:3px}QScrollBar::handle:hover{background:rgba(%1,%2,%3,160)}QScrollBar::add-line,QScrollBar::sub-line{height:0}QScrollBar::add-page,QScrollBar::sub-page{background:transparent}").arg(c.red()).arg(c.green()).arg(c.blue())); }
void ask(QObject *ctx, const QString &prog, const QStringList &a, std::function<void(QString)> f) {   // odpowiedź programu bez blokowania powłoki; brak programu: pusty tekst
    auto p = new QProcess(ctx); auto env = QProcessEnvironment::systemEnvironment(); env.insert("LC_ALL", "C.UTF-8"); p->setProcessEnvironment(env);
    QObject::connect(p, &QProcess::finished, ctx, [p, f] { f(QString::fromUtf8(p->readAllStandardOutput())); p->deleteLater(); });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [p, f](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { f({}); p->deleteLater(); } }); p->start(prog, a);
}

// ---- gadżety pod szybkimi ustawieniami: lista w shell.conf [sidepanel] gadgets, po jednym z każdego rodzaju
struct ClockGadget : QWidget {
    QTimer t; ClockGadget() { setFixedHeight(104); connect(&t, &QTimer::timeout, this, qOverload<>(&QWidget::update)); t.start(1000); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const QDateTime n = QDateTime::currentDateTime(); const QTime c = n.time();
        p.save(); p.translate(52, 50); p.setPen(QPen(wash(120), 1.5)); p.setBrush(wash(14)); p.drawEllipse(QPointF(0, 0), 46, 46);
        for (int i = 0; i < 12; i++) { p.setPen(QPen(wash(i % 3 ? 110 : 230), i % 3 ? 1 : 2)); p.drawLine(QPointF(0, -42), QPointF(0, i % 3 ? -39 : -36)); p.rotate(30); }
        auto hand = [&](double deg, double len, double w, const QColor &k) { p.save(); p.rotate(deg); p.setPen(QPen(k, w, Qt::SolidLine, Qt::RoundCap)); p.drawLine(QPointF(0, 6), QPointF(0, -len)); p.restore(); };
        hand((c.hour() % 12) * 30 + c.minute() * .5, 23, 3.2, fore()); hand(c.minute() * 6 + c.second() * .1, 34, 2.2, fore()); hand(c.second() * 6, 37, 1.1, bright()); p.setPen(Qt::NoPen); p.setBrush(bright()); p.drawEllipse(QPointF(0, 0), 2.5, 2.5); p.restore();
        const QRect r(118, 0, width() - 118, height() - 4); p.setPen(fore()); p.setFont(metro(40, true)); p.drawText(r.adjusted(-2, 0, 0, -42), Qt::AlignBottom, c.toString("HH:mm"));
        p.setFont(font()); p.setPen(wash(190)); const QLocale l(english() ? "en_GB" : "pl_PL"); p.drawText(r.adjusted(0, 62, 0, 0), Qt::AlignTop, l.toString(n.date(), "dddd") + "\n" + l.toString(n.date(), "d MMMM yyyy"));
    }
};
struct CalendarGadget : QWidget {
    QDate m = QDate::currentDate().addDays(1 - QDate::currentDate().day()); QTimer t; static constexpr int R = 24;
    CalendarGadget() { setFixedHeight(R * 8 + 2); connect(&t, &QTimer::timeout, this, qOverload<>(&QWidget::update)); t.start(60000); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); const QLocale l(english() ? "en_GB" : "pl_PL"); const QDate now = QDate::currentDate(); const double w = width() / 7.0; p.setFont(metro(15, true)); p.setPen(fore());
        p.drawText(QRect(R, 0, width() - 2 * R, R), Qt::AlignCenter, l.standaloneMonthName(m.month()) + " " + QString::number(m.year()));
        p.setPen(QPen(fore(), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); for (int s : {-1, 1}) { const double x = s < 0 ? R / 2.0 : width() - R / 2.0, y = R / 2.0; p.drawPolyline(QPolygonF{{x - 2.0 * s, y - 4}, {x + 2.0 * s, y}, {x - 2.0 * s, y + 4}}); }
        p.setFont(font()); for (int i = 0; i < 7; i++) { p.setPen(wash(140)); p.drawText(QRectF(i * w, R, w, R), Qt::AlignCenter, l.standaloneDayName(i + 1, QLocale::ShortFormat).left(2)); }
        const QDate first = m.addDays(1 - m.dayOfWeek());
        for (int i = 0; i < 42; i++) { const QDate d = first.addDays(i); const QRectF c(i % 7 * w, (i / 7 + 2) * R, w, R); if (d == now) { p.setPen(Qt::NoPen); p.setBrush(onBack()); p.drawRect(QRectF(c.center().x() - 13, c.y() + 1, 26, R - 2)); } p.setPen(d == now ? onFore() : wash(d.month() == m.month() ? 255 : 90)); p.drawText(c, Qt::AlignCenter, QString::number(d.day())); }
    }
    void step(int n) { m = m.addMonths(n); update(); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() != Qt::LeftButton || e->position().y() >= R) return; const int x = e->position().x(); if (x < R + 6) step(-1); else if (x > width() - R - 6) step(1); else { m = QDate::currentDate(); m = m.addDays(1 - m.day()); update(); } }
    void wheelEvent(QWheelEvent *e) override { if (e->position().y() < R && e->angleDelta().y()) step(e->angleDelta().y() > 0 ? -1 : 1); else e->ignore(); }
};
struct LoadGadget : QWidget {   // procesor, pamięć, dysk
    QTimer t; quint64 busy = 0, all = 0; double cpu = 0; LoadGadget() { setFixedHeight(3 * 36); sample(); connect(&t, &QTimer::timeout, this, [this] { sample(); update(); }); t.start(1500); QTimer::singleShot(300, this, [this] { sample(); update(); }); }
    void sample() {
        QFile f("/proc/stat"); if (!f.open(QIODevice::ReadOnly)) return; auto v = f.readLine().simplified().split(' '); quint64 a = 0; for (int i = 1; i < qMin(9, int(v.size())); i++) a += v[i].toULongLong();
        const quint64 b = a - v.value(4).toULongLong() - v.value(5).toULongLong(); if (all && a > all) cpu = qBound(0.0, double(b - busy) / (a - all), 1.0); busy = b; all = a;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); double tot = 0, av = 0; QFile f("/proc/meminfo"); if (f.open(QIODevice::ReadOnly)) for (auto &l : f.readAll().split('\n')) { if (l.startsWith("MemTotal:")) tot = l.simplified().split(' ').value(1).toDouble(); if (l.startsWith("MemAvailable:")) av = l.simplified().split(' ').value(1).toDouble(); }
        const QStorageInfo d(QDir::homePath()); const QLocale l(english() ? "en_GB" : "pl_PL"); auto gb = [&](double b) { return l.toString(b / 1073741824.0, 'f', b < 107374182400.0 ? 1 : 0); }; int y = 0;
        auto row = [&](const QString &n, double k, const QString &s) { p.setPen(fore()); p.drawText(QRect(0, y, width(), 20), Qt::AlignVCenter, n); p.setPen(wash(190)); p.drawText(QRect(0, y, width(), 20), Qt::AlignVCenter | Qt::AlignRight, s); p.setPen(Qt::NoPen); p.setBrush(wash(40)); const QRectF r(0, y + 22, width(), 5); p.drawRoundedRect(r, 0, 0); p.setBrush(bright()); p.drawRoundedRect(QRectF(0, y + 22, width() * qBound(0.0, k, 1.0), 5), 0, 0); y += 36; };
        row(TR("Procesor"), cpu, QString("%1%").arg(qRound(cpu * 100))); row(TR("Pamięć"), tot ? 1 - av / tot : 0, QString("%1 / %2 GB").arg(gb((tot - av) * 1024), gb(tot * 1024)));
        const double ds = d.bytesTotal(), du = ds - d.bytesAvailable(); row(TR("Dysk"), ds > 0 ? du / ds : 0, QString("%1 / %2 GB").arg(gb(du), gb(ds)));
    }
};
struct NoteGadget : QPlainTextEdit {   // treść w pliku, nie w shell.conf: zapis ustawień odświeża całą powłokę
    QTimer t; bool dirty = false; static QString path() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/rosway/gadget-note.txt"; }
    NoteGadget() {
        setFixedHeight(110); setFrameShape(QFrame::NoFrame); { auto p = palette(); p.setColor(QPalette::Base, QColor::fromRgb(mix(back(), fore(), .04).rgb())); p.setColor(QPalette::Text, fore()); p.setColor(QPalette::PlaceholderText, wash(150)); setPalette(p); viewport()->setPalette(p); } thinBars(this); setPlaceholderText(TR("Wpisz notatkę…")); setTabChangesFocus(true); QFile f(path()); if (f.open(QIODevice::ReadOnly)) setPlainText(QString::fromUtf8(f.readAll()));
        t.setSingleShot(true); t.setInterval(600); connect(&t, &QTimer::timeout, this, [this] { save(); }); connect(this, &QPlainTextEdit::textChanged, this, [this] { dirty = true; t.start(); });
    }
    ~NoteGadget() override { save(); }
    void save() { if (!dirty) return; QDir().mkpath(QFileInfo(path()).path()); QSaveFile f(path()); if (f.open(QIODevice::WriteOnly)) { f.write(toPlainText().toUtf8()); if (f.commit()) dirty = false; } }
};
// ---- Home Assistant: połączenie, wybór urządzeń i sterowanie
std::function<void(std::function<void()>)> g_leave;   // zamknij panel, potem zrób
void metroEdit(QLineEdit *e, const QString &hint) {
    auto rgba = [](int a) { const QColor c = fore(); return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(a); };
    e->setPlaceholderText(hint); e->setAccessibleName(hint); e->setFixedHeight(32); e->setFont(metro(13)); auto p = e->palette(); p.setColor(QPalette::PlaceholderText, wash(140)); e->setPalette(p);
    e->setStyleSheet(QString("QLineEdit{background:%1;color:%2;border:1px solid %3;border-radius:0;padding:0 6px}QLineEdit:focus{border:2px solid %4;padding:0 5px}").arg(rgba(14), fore().name(), rgba(110), bright().name()));
}
QLabel *para(const QString &t, int a, int w = 281) { auto l = new QLabel(t); l->setFont(metro(12)); l->setTextFormat(Qt::PlainText); l->setWordWrap(true); auto p = l->palette(); p.setColor(QPalette::WindowText, wash(a)); l->setPalette(p); l->setFixedSize(w, l->heightForWidth(w)); return l; }
bool hassTwo(const QString &d) { static const QStringList l{"light", "switch", "input_boolean", "fan", "cover", "automation", "media_player"}; return l.contains(d); }
bool hassFire(const QString &d) { static const QStringList l{"scene", "script", "button", "input_button"}; return l.contains(d); }
bool hassOn(const Hass::Entity &e) { return e.domain() == "cover" ? e.state == "open" || e.state == "opening" : e.domain() == "media_player" ? e.state == "playing" : e.state == "on"; }
const char *hassSign(const QString &d) { return d == "light" ? "rw_bulb" : d == "cover" ? "rw_blinds" : hassFire(d) || d == "media_player" ? "rw_play" : d == "sensor" || d == "binary_sensor" || d == "climate" ? "rw_gauge" : "rw_power"; }
void hassAct(const Hass::Entity &e) {
    auto &h = Hass::get(); const QString d = e.domain(); const bool on = hassOn(e); if (!e.ok()) return;
    if (d == "light" || d == "switch" || d == "input_boolean" || d == "fan" || d == "automation") h.call(e.id, on ? "turn_off" : "turn_on", {}, on ? "off" : "on");
    else if (d == "cover") h.call(e.id, on ? "close_cover" : "open_cover", {}, on ? "closing" : "opening"); else if (d == "media_player") h.call(e.id, "media_play_pause"); else if (hassFire(d)) h.call(e.id, d == "button" || d == "input_button" ? "press" : "turn_on");
}
struct HassRow : Button {   // jedno urządzenie: nazwa, stan albo przełącznik
    Hass::Entity e; Fade lit{this, 200}; Slider *dim = nullptr; Small *less = nullptr, *more = nullptr; QTimer send; bool busy = false; double want = 0;
    bool two() const { return hassTwo(e.domain()); } bool fire() const { return hassFire(e.domain()); } bool on() const { return hassOn(e); }
    HassRow(const Hass::Entity &x) {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); e.id = x.id; send.setSingleShot(true); send.setInterval(150);
        if (x.domain() == "light") { dim = new Slider; dim->setParent(this); dim->setRange(1, 100); dim->setAccessibleName(TR("Jasność")); dim->setToolTip(TR("Jasność")); connect(dim, &QSlider::valueChanged, this, [this] { if (!busy) send.start(); }); connect(&send, &QTimer::timeout, this, [this] { Hass::get().call(e.id, "turn_on", {{"brightness_pct", dim->value()}}); }); }
        if (x.domain() == "climate") { less = new Small("rw_minus", TR("Chłodniej"), 28); more = new Small("rw_add", TR("Cieplej"), 28); for (auto b : {less, more}) { b->setParent(this); connect(b, &Button::clicked, this, [this, b] { double st = e.attr["target_temp_step"].toDouble(); if (st <= 0) st = .5; double t = (send.isActive() ? want : e.attr["temperature"].toDouble()) + (b == more ? st : -st); want = qBound(e.attr["min_temp"].toDouble(5), t, e.attr["max_temp"].toDouble(35)); send.start(); update(); }); }
            send.setInterval(700); connect(&send, &QTimer::timeout, this, [this] { e.attr["temperature"] = want; Hass::get().call(e.id, "set_temperature", {{"temperature", want}}); }); }
        connect(this, &Button::clicked, this, [this] {
            if (!e.ok()) return; hassAct(e); if (fire()) { flash = 1; QTimer::singleShot(1200, this, [this] { flash = 0; update(); }); update(); }
        });
        setCursor(two() || fire() ? Qt::PointingHandCursor : Qt::ArrowCursor); if (!two() && !fire()) setFocusPolicy(Qt::NoFocus); set(x);
    }
    int flash = 0;
    void set(const Hass::Entity &x) {
        if (e.state == x.state && e.attr == x.attr && height() == want_()) return; e = x; setAccessibleName(e.name()); setAccessibleDescription(value()); setToolTip(e.name()); lit.to(on());
        if (dim) { busy = true; if (!dim->isSliderDown() && !send.isActive() && e.attr.contains("brightness") && !e.attr["brightness"].isNull()) dim->setValue(qMax(1, qRound(e.attr["brightness"].toDouble() / 2.55))); busy = false; dim->setVisible(bright_()); }
        for (auto b : {less, more}) if (b) b->setVisible(e.ok() && e.attr["temperature"].isDouble()); setFixedHeight(want_()); update();
    }
    bool bright_() const { if (!dim || !on()) return false; for (auto m : e.attr["supported_color_modes"].toArray()) if (m.toString() != "onoff") return true; return e.attr["brightness"].isDouble(); }
    int want_() const { return bright_() ? 70 : 40; }
    QSize sizeHint() const override { return {200, want_()}; }
    void resizeEvent(QResizeEvent *) override { if (dim) dim->setGeometry(32, 38, width() - 40, 28); if (more) { more->move(width() - 28, 6); less->move(width() - 112, 6); } }
    QString value() const {
        if (!e.ok()) return TR("Niedostępne"); const QString u = e.attr["unit_of_measurement"].toString(); if (e.state == "unknown") return fire() ? QString() : "–"; if (e.domain() == "binary_sensor") return e.state == "on" ? TR("Tak") : TR("Nie");
        if (e.domain() == "sensor") { bool n; const double v = e.state.toDouble(&n); if (!n) return e.state + (u.isEmpty() ? "" : " " + u); const int d = qMin(2, int(e.state.section('.', 1, 1).size())); return QLocale(english() ? "en_GB" : "pl_PL").toString(v, 'f', d) + (u.isEmpty() ? "" : " " + u); } return {};
    }
    const char *sign() const { return hassSign(e.domain()); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); if (two() || fire()) frame(p, wash(22 * hov.v + 14 * prs.v)); if (!e.ok()) p.setOpacity(.5); p.drawPixmap(4, 10, glyph(sign(), mix(fore(), bright(), lit.v * (Theme::get().flat() ? 1 : 0)), 20)); p.setFont(metro(13)); p.setPen(fore()); const QFontMetrics m(metro(13)); int r = width() - 4; const QString v = value();
        if (two() && e.ok()) {   // przełącznik Windows 8: płaska ramka i prostokątny uchwyt
            knob(p, QRect(r - 40, 12, 40, 16), lit.v); r -= 48;
        } else if (less && !less->isHidden()) { p.drawText(QRect(width() - 84, 0, 56, 40), Qt::AlignCenter, QLocale(english() ? "en_GB" : "pl_PL").toString(send.isActive() ? want : e.attr["temperature"].toDouble(), 'f', 1) + "°"); r -= 114; }
        else { const QString t = flash ? TR("Wysłano") : fire() && e.ok() ? TR("Uruchom") : v; const QString c = m.elidedText(t, Qt::ElideRight, 120); p.setPen(wash(190)); p.drawText(QRect(0, 0, r, 40), Qt::AlignRight | Qt::AlignVCenter, c); r -= m.horizontalAdvance(c) + 8; }
        p.setPen(fore()); p.drawText(QRect(32, 0, r - 32, 40), Qt::AlignVCenter, m.elidedText(e.name(), Qt::ElideRight, r - 32));
    }
};
struct Tick : Button {   // pozycja listy wyboru urządzeń
    Tick(const QString &t, const QString &sub) { setText(t); setToolTip(sub); setAccessibleName(t); setCheckable(true); setFixedHeight(30); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    QSize sizeHint() const override { return {200, 30}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); frame(p, wash(26 * hov.v)); const QRect b(6, 7, 16, 16); p.setPen(QPen(fore(), 2)); p.drawRect(b.adjusted(1, 1, -1, -1)); if (isChecked()) p.fillRect(b.adjusted(4, 4, -4, -4), fore()); p.setFont(metro(13)); p.setPen(fore()); p.drawText(QRect(32, 0, width() - 36, height()), Qt::AlignVCenter, QFontMetrics(metro(13)).elidedText(text(), Qt::ElideRight, width() - 36));
    }
};
struct HassGadget : QWidget {
    enum Page { None, Setup, List, Pick } page = None; QVBoxLayout *v = new QVBoxLayout(this); QWidget *in = nullptr; QTimer poll; QHash<QString, HassRow *> rows; QStringList shown; QString fault; QLabel *warn = nullptr;
    static QString &draft() { static QString d; return d; }   // wpisany adres przetrwa zamknięcie panelu (po token trzeba pójść do przeglądarki)
    HassGadget() {
        v->setContentsMargins(0, 0, 0, 0); auto &h = Hass::get(); connect(&h, &Hass::changed, this, [this] { sync(); }); connect(&poll, &QTimer::timeout, this, [this] { if (page == List) Hass::get().refresh(); }); poll.start(4000); sync(); h.refresh();
    }
    QVBoxLayout *fresh(Page p) { if (in) { in->hide(); in->deleteLater(); } page = p; rows.clear(); warn = nullptr; in = new QWidget; auto b = new QVBoxLayout(in); b->setContentsMargins(0, 0, 0, 0); b->setSpacing(6); v->addWidget(in); return b; }
    void sync() {
        auto &h = Hass::get(); if (page == Pick && h.configured()) return; if (!h.configured()) { if (page != Setup) setup(); return; }
        if (page != List || shown != h.chosen() || fault != h.error) { list(); return; } for (auto it = rows.begin(); it != rows.end(); ++it) if (h.ents.contains(it.key())) it.value()->set(h.ents[it.key()]);
    }
    void setup() {
        auto b = fresh(Setup); b->addWidget(para(TR("Podaj adres Home Assistant i token długoterminowy. Token utworzysz w swoim profilu, w zakładce Zabezpieczenia."), 190));
        QLineEdit *a = new QLineEdit, *t = new QLineEdit; metroEdit(a, "http://homeassistant.local:8123"); metroEdit(t, TR("Token")); t->setEchoMode(QLineEdit::Password); a->setText(draft().isEmpty() ? Hass::get().url : draft()); connect(a, &QLineEdit::textChanged, this, [](const QString &s) { draft() = s; }); b->addWidget(a); b->addWidget(t);
        auto err = new QLabel; err->setFont(metro(12)); err->setWordWrap(true); err->hide(); b->addWidget(err); auto h = new QHBoxLayout; Small *get = new Small(nullptr, TR("Utwórz token")), *ok = new Small(nullptr, TR("Połącz")); get->link = true; get->setCursor(Qt::PointingHandCursor); h->addWidget(get); h->addStretch(); h->addWidget(ok); b->addLayout(h);
        auto say = [err](const QString &s) { err->setText(s); err->setFixedHeight(s.isEmpty() ? 0 : err->heightForWidth(281)); err->setVisible(!s.isEmpty()); };
        connect(get, &Button::clicked, this, [a, say] { const QString u = Hass::cleanUrl(a->text()); if (u.isEmpty()) { say(TR("Najpierw wpisz adres.")); a->setFocus(); return; } auto go = [u] { QProcess::startDetached("xdg-open", {u + "/profile/security"}); }; if (g_leave) g_leave(go); });
        auto go = [=, this] {
            const QString u = Hass::cleanUrl(a->text()), k = t->text().trimmed(); if (u.isEmpty()) return say(TR("Adres jest niepoprawny.")); if (k.isEmpty() || k.contains(QRegularExpression("\\s"))) return say(TR("Wklej token."));
            ok->setEnabled(false); say(TR("Łączenie…")); QPointer<QWidget> alive(in); QPointer<HassGadget> me(this); Hass::get().connectTo(u, k, [=](const QString &e) { if (e.isEmpty()) { draft().clear(); if (me && Hass::get().chosen().isEmpty()) me->pick(); } else if (alive) { ok->setEnabled(true); say(e); } });
        };
        connect(ok, &Button::clicked, this, go); connect(t, &QLineEdit::returnPressed, this, go); connect(a, &QLineEdit::returnPressed, t, qOverload<>(&QWidget::setFocus));
    }
    void list() {
        auto &h = Hass::get(); auto b = fresh(List); b->setSpacing(2); shown = h.chosen(); fault = h.error; if (!fault.isEmpty()) b->addWidget(para(fault, 255)); if (!h.kept) b->addWidget(para(TR("Pęk kluczy jest niedostępny, więc token zostanie zapomniany po wylogowaniu."), 190));
        if (shown.isEmpty()) b->addWidget(para(TR("Wybierz urządzenia, którymi chcesz sterować."), 190));
        for (auto &id : shown) { auto r = new HassRow(h.ents.value(id, Hass::Entity{id, h.ents.isEmpty() ? "unknown" : "unavailable", {}})); rows[id] = r; b->addWidget(r); }
        auto f = new QHBoxLayout; f->setContentsMargins(0, 4, 0, 0); Small *ch = new Small(nullptr, TR("Wybierz urządzenia")), *off = new Small(nullptr, TR("Rozłącz")); for (auto s : {ch, off}) { s->link = true; s->setCursor(Qt::PointingHandCursor); } f->addWidget(ch); f->addStretch(); f->addWidget(off); b->addLayout(f);
        connect(ch, &Button::clicked, this, [this] { pick(); }); connect(off, &Button::clicked, this, [off] { if (!off->property("sure").toBool()) { off->setProperty("sure", true); off->setText(TR("Na pewno rozłączyć?")); off->updateGeometry(); return; } QTimer::singleShot(0, qApp, [] { Hass::get().forget(); }); });
    }
    void pick() {
        auto b = fresh(Pick); auto q = new QLineEdit; metroEdit(q, TR("Szukaj")); b->addWidget(q); auto a = new QScrollArea; a->setFixedHeight(240); a->setWidgetResizable(true); a->setFrameShape(QFrame::NoFrame); a->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); a->viewport()->setAutoFillBackground(false); thinBars(a); b->addWidget(a);
        auto w = new QWidget; auto l = new QVBoxLayout(w); l->setContentsMargins(0, 0, 8, 0); l->setSpacing(0); a->setWidget(w); w->setAutoFillBackground(false); auto done = new Small(nullptr, TR("Gotowe")); b->addWidget(done, 0, Qt::AlignRight); auto sel = std::make_shared<QStringList>(Hass::get().chosen());
        auto fill = [=, this] {
            while (auto i = l->takeAt(0)) { delete i->widget(); delete i; } auto es = Hass::get().ents.values(); auto rank = [&](const Hass::Entity &e) { const QString d = e.domain(); return (sel->contains(e.id) ? 0 : 10) + (d == "light" ? 0 : d.endsWith("sensor") ? 3 : d == "switch" || d == "input_boolean" ? 1 : 2); };
            std::sort(es.begin(), es.end(), [&](auto &x, auto &y) { const int i = rank(x), j = rank(y); return i != j ? i < j : x.name().localeAwareCompare(y.name()) < 0; }); int n = 0; const QString s = q->text().trimmed();
            for (auto &e : es) { if (!s.isEmpty() && !e.name().contains(s, Qt::CaseInsensitive) && !e.id.contains(s, Qt::CaseInsensitive)) continue; if (++n > 200) break; auto t = new Tick(e.name(), e.id); t->setChecked(sel->contains(e.id)); connect(t, &Button::toggled, t, [sel, id = e.id](bool o) { sel->removeAll(id); if (o) *sel << id; }); l->addWidget(t); }
            if (!n) l->addWidget(para(Hass::get().ents.isEmpty() ? TR("Wczytywanie…") : TR("Nic nie znaleziono."), 170, 260)); else if (n > 200) l->addWidget(para(TR("Lista jest długa. Wpisz nazwę, żeby zobaczyć resztę."), 170, 260)); l->addStretch();
        };
        fill(); connect(q, &QLineEdit::textChanged, in, fill); connect(&Hass::get(), &Hass::changed, in, [=, n = Hass::get().ents.size()]() mutable { if (Hass::get().ents.size() != n) { n = Hass::get().ents.size(); fill(); } }); Hass::get().refresh(true);
        connect(done, &Button::clicked, this, [this, sel] { page = None; Hass::get().choose(*sel); }); if (in->isVisible()) q->setFocus();
    }
};
struct GadgetKind { const char *id; QString name, about; std::function<QWidget *()> make; };
QList<GadgetKind> gadgetKinds() {
    return {{"clock", TR("Zegar"), TR("Tarcza zegara i dzisiejsza data"), [] { return new ClockGadget; }}, {"calendar", TR("Kalendarz"), TR("Miesiąc z zaznaczonym dniem"), [] { return new CalendarGadget; }},
            {"load", TR("Obciążenie komputera"), TR("Procesor, pamięć i miejsce na dysku"), [] { return new LoadGadget; }}, {"note", TR("Notatka"), TR("Krótki tekst, zapisuje się sam"), [] { return new NoteGadget; }}, {"hass", "Home Assistant", TR("Światła, gniazdka, sceny i czujniki"), [] { return new HassGadget; }}};
}
struct Plate : QWidget { void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), wash(22)); } };
struct Choice : Button {   // pozycja na liście do dodania
    QString about; QIcon pic; const char *ic = nullptr; Choice(const GadgetKind &k) : Choice(k.name, k.about) {} Choice(const QString &n, const QString &a) : about(a) { setText(n); setToolTip(a); setAccessibleName(n); setFixedHeight(50); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    QSize sizeHint() const override { return {200, 50}; }
    void paintEvent(QPaintEvent *) override { QPainter p(this); if (!isEnabled()) p.setOpacity(.4); squeeze(p); frame(p, wash(isEnabled() ? 14 + 20 * hov.v : 14)); p.setPen(fore()); const int x = ic || !pic.isNull() ? 46 : 12; if (!pic.isNull()) pic.paint(&p, QRect(12, (height() - 24) / 2, 24, 24)); else if (ic) p.drawPixmap(12, (height() - 24) / 2, glyph(ic, fore(), 24)); QRect r(x, 0, width() - x - 36, height()); p.drawText(r.adjusted(0, 0, 0, -height() / 2), Qt::AlignBottom, fontMetrics().elidedText(text(), Qt::ElideRight, r.width())); p.setPen(wash(180)); p.drawText(r.adjusted(0, height() / 2 + 1, 0, 0), Qt::AlignTop, fontMetrics().elidedText(about, Qt::ElideRight, r.width())); p.drawPixmap(width() - 30, (height() - 16) / 2, glyph("rw_add", fore(), 16)); }
};
struct Gadgets : QWidget {
    QVBoxLayout *v = new QVBoxLayout(this); Small *add = new Small(nullptr, TR("Dodaj")); Fold *pick = nullptr, *none;
    static QStringList list() { QStringList l = cfg().value("sidepanel/gadgets").toStringList(); l.removeAll(QString()); return l; }
    Gadgets() {
        v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0); auto h = new QHBoxLayout; auto t = new QLabel(TR("Gadżety")); t->setFont(metro(19, true)); h->addWidget(t, 1); h->addWidget(row(add)); v->addLayout(h);
        auto n = new QLabel(TR("Nie ma jeszcze żadnych gadżetów.")); n->setFont(metro(13)); auto p = n->palette(); p.setColor(QPalette::WindowText, wash(150)); n->setPalette(p); none = new Fold(n, list().isEmpty()); v->addWidget(none);
        for (auto &id : list()) put(id); connect(add, &Button::clicked, this, [this] { choose(!pick); }); look();
    }
    void look() { auto l = list(); int left = 0; for (auto &k : gadgetKinds()) left += !l.contains(k.id); if (const bool e = l.isEmpty() && !pick; e != (none->k > 0)) none->go(e); add->setVisible(left || pick); add->setText(pick ? TR("Anuluj") : TR("Dodaj")); add->updateGeometry(); add->update(); }
    void store(const QStringList &l) { cfg().setValue("sidepanel/gadgets", l); cfg().sync(); }
    void put(const QString &id, bool grow = false) {
        for (auto &k : gadgetKinds()) if (id == k.id) {
            auto c = new Plate; auto b = new QVBoxLayout(c); b->setContentsMargins(12, 6, 12, 12); b->setSpacing(6); auto h = new QHBoxLayout; auto n = new QLabel(k.name); auto p = n->palette(); p.setColor(QPalette::WindowText, wash(170)); n->setPalette(p); h->addWidget(n, 1); auto x = new Small("rw_dismiss", TR("Usuń gadżet"), 24); h->addWidget(x); b->addLayout(h); b->addWidget(k.make());
            auto f = row(new Fold(c, !grow)); v->addWidget(f); if (grow) { f->moved = [this, f] { if (reveal) reveal(f); }; f->done = [f] { QTimer::singleShot(60, f, [f] { f->moved = {}; }); }; f->go(true); }
            connect(x, &Button::clicked, this, [this, f, x, id] { x->setEnabled(false); auto l = list(); l.removeAll(id); store(l); f->moved = {}; f->done = [f] { f->deleteLater(); }; f->go(false); if (pick) { pick->hide(); pick->deleteLater(); offer(true); } look(); });
        }
    }
    void offer(bool at) {
        auto w = new QWidget; auto b = new QVBoxLayout(w); b->setContentsMargins(0, 0, 0, 0); b->setSpacing(4); auto l = list();
        for (auto &k : gadgetKinds()) if (!l.contains(k.id)) { auto c = new Choice(k); b->addWidget(c); connect(c, &Button::clicked, this, [this, id = QString(k.id)] { auto l = list(); if (!pick || l.contains(id)) return; l << id; store(l); choose(false); put(id, true); }); }
        pick = new Fold(w, at); v->insertWidget(1, pick);
    }
    void choose(bool on) {   // lista w panelu zamiast osobnego okna
        if (pick) { auto f = pick; pick = nullptr; f->moved = {}; f->done = [f] { f->deleteLater(); }; f->go(false); }
        if (on) { offer(false); pick->moved = [this, f = pick] { if (reveal) reveal(f); }; pick->go(true); }
        look();
    }
    std::function<void(QWidget *)> reveal;   // przewiń, żeby było widać
};

// ---- kafelki szybkich ustawień: kolejność w shell.conf [sidepanel] tiles; także „app:plik.desktop” i „ha:urządzenie”
struct QuickKind { const char *id, *ic; QString name, about, cmd; };   // cmd: polecenie uruchamiane po schowaniu panelu; puste: przełącznik
const QList<QuickKind> &quickKinds() {
    static const QList<QuickKind> l{{"net", "wifi_1", TR("Sieć"), TR("Wi-Fi albo połączenia sieciowe"), {}}, {"bt", "bluetooth", "Bluetooth", TR("Włącza i wyłącza Bluetooth"), {}}, {"dnd", "alert_snooze", TR("Nie przeszkadzać"), TR("Powiadomienia bez chmurek"), {}}, {"dark", "rw_dark", TR("Ciemne programy"), TR("Ciemny wygląd programów"), {}}, {"night", "rw_night", TR("Nocne światło"), TR("Filtr światła niebieskiego"), {}},
        {"shot", "rw_camera", TR("Zrzut ekranu"), TR("Otwiera program do zrzutów"), "rosway screenshot"}, {"rec", "rw_record", TR("Nagraj ekran"), TR("Film z całego ekranu, z dźwiękiem"), {}}, {"lock", "rw_lock", TR("Zablokuj"), TR("Blokada ekranu"), "rosway lock"}, {"off", "rw_power", TR("Zamknij system"), TR("Wyłączanie i wylogowanie"), "rosway shutdown"},
        {"mic", "rw_mic", TR("Mikrofon"), TR("Włącza i wycisza mikrofon"), {}}, {"awake", "rw_cup", TR("Nie usypiaj"), TR("Komputer i ekran nie zasypiają"), {}}, {"anim", "rw_motion", TR("Animacje"), TR("Animacje okien i pulpitu"), {}}, {"region", "rw_crop", TR("Wycinek ekranu"), TR("Zrzut zaznaczonego obszaru"), "rosway screenshot --region"}, {"sleep", "rw_moon", TR("Uśpij"), TR("Usypia komputer od razu"), "systemctl suspend"},
        {"mixer", "speaker_2", TR("Mikser"), TR("Głośność programów i głośniki"), "sndvol32"}, {"display", "desktop", TR("Ekran"), TR("Motyw, tapeta i rozdzielczość"), "control desk"}, {"power", "battery_charge", TR("Zasilanie"), TR("Kiedy gasić ekran i usypiać"), "control powercfg"}, {"update", "rw_update", TR("Aktualizacje"), TR("Aktualizacje AtomDE i systemu"), "wupdmgr"}, {"tasks", "rw_gauge", TR("Menedżer zadań"), TR("Uruchomione programy"), "taskmgr"}};
    return l;
}
const QuickKind *quickKind(const QString &id) { for (auto &k : quickKinds()) if (id == k.id) return &k; return nullptr; }
QString appId(const AppEntry &e) { return "app:" + QFileInfo(e.file).completeBaseName(); }

bool insidePanel(const QString &id); void setInsidePanel(const QString &id, bool on);
QPointer<QScreen> g_panelScreen;
#include "quickpages.h"
#include "dockapp.h"
// Miejsce zajęte przez program w panelu: niewidoczny pasek przy prawej krawędzi rezerwuje je w labwc, więc zmaksymalizowane i przyciągnięte okna kończą się
// przed panelem. Warstwa tła jest układana po pasku zadań, dlatego rezerwacja nie przesuwa go drugi raz (sam ustępuje w taskbarYield).
struct Reserve : QWidget {
    LW *ls; Reserve(QScreen *s, int px) {
        setAttribute(Qt::WA_TransparentForMouseEvents); setWindowFlag(Qt::WindowTransparentForInput); resize(1, s->size().height()); ls = layer(this, s, LW::LayerBackground, "side-panel-space", LW::Anchors(LW::AnchorTop | LW::AnchorRight | LW::AnchorBottom));
        ls->setKeyboardInteractivity(LW::KeyboardInteractivityNone); ls->setExclusiveZone(px); show();
    }
    void set(int px) { if (ls->exclusionZone() == px) return; ls->setExclusiveZone(px); update(); windowHandle()->requestUpdate(); }
};
QPointer<Reserve> g_space;
void makeRoom(QScreen *s, int px) {   // 0: cały ekran z powrotem dla okien
    const bool byBar = taskbarYield(s, px);   // pasek przy prawej krawędzi odsuwa się od niej razem ze swoją rezerwacją
    if (!px || byBar) { delete g_space; return; } if (g_space && g_space->screen() != s) delete g_space; if (g_space) g_space->set(px); else g_space = new Reserve(s, px);
}

// ---- odtwarzacz na dole panelu: tylko gdy coś gra; po wstrzymaniu zostaje do zamknięcia panelu, żeby dało się wznowić
struct Song : Button {   // okładka, tytuł i wykonawca; kliknięcie pokazuje okno odtwarzacza
    QString artist, app, url = "-"; QPixmap art, old; Fade swap{this, 260}; static constexpr int Z = 60;
    Song() { setFixedHeight(Z); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    void cover(const QImage &im) { old = art; art = {}; if (!im.isNull()) { const double r = devicePixelRatioF(); const int n = qRound(Z * r); QImage k = im.scaled(n, n, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation); art = QPixmap::fromImage(k.copy((k.width() - n) / 2, (k.height() - n) / 2, n, n)); art.setDevicePixelRatio(r); } swap.a.stop(); swap.v = swap.goal = 0; swap.to(1); update(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); squeeze(p); frame(p, wash(22 * hov.v)); auto pic = [&](const QPixmap &m, double o) { p.setOpacity(o); if (m.isNull()) { p.fillRect(0, 0, Z, Z, wash(30)); p.drawPixmap((Z - 28) / 2, (Z - 28) / 2, glyph("rw_music", wash(200), 28)); } else p.drawPixmap(0, 0, m); p.setOpacity(1); };
        if (swap.v < 1) pic(old, 1 - swap.v); pic(art, swap.v); p.setClipping(false); const int x = Z + 12, w = width() - x - 4; auto put = [&](int y, int px, int a, const QString &t) { const QFont f = metro(px); p.setFont(f); p.setPen(wash(a)); p.drawText(QRect(x, y, w, 20), Qt::AlignVCenter, QFontMetrics(f).elidedText(t, Qt::ElideRight, w)); };
        const bool two = !artist.isEmpty(); put(two ? 1 : 10, 15, 255, text()); if (two) put(21, 13, 200, artist); put(two ? 40 : 31, 12, 140, app);
    }
};
struct Round : Button {   // przycisk odtwarzania: koło jak na pasku aplikacji Windows 8
    const char *ic, *was = nullptr; Fade turn{this, 180}; Round(const char *i) : ic(i) { setFixedSize(44, 44); turn.v = turn.goal = 1; }
    void set(const char *i, const QString &tip) { setToolTip(tip); setAccessibleName(tip); if (!qstrcmp(i, ic)) return; was = ic; ic = i; turn.a.stop(); turn.v = turn.goal = 0; turn.to(1); update(); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); squeeze(p); p.setRenderHint(QPainter::Antialiasing); const QColor f = mix(fore(), back(), prs.v); p.setPen(QPen(fore(), 2)); p.setBrush(mix(wash(45 * hov.v), fore(), prs.v)); p.drawEllipse(QRectF(rect()).adjusted(2, 2, -2, -2)); if (hasFocus()) { p.setPen(QPen(fore(), 1, Qt::DotLine)); p.setBrush(Qt::NoBrush); p.drawRect(rect().adjusted(0, 0, -1, -1)); } if (was && turn.v < 1) { p.setOpacity(1 - turn.v); p.drawPixmap(12, 12, glyph(was, f)); } p.setOpacity(turn.v); p.drawPixmap(12, 12, glyph(ic, f)); }
};
struct Mode : Small {   // losowo, powtarzanie: włączone w kolorze akcentu
    bool on = false; Mode(const char *i, const QString &t) : Small(i, t) {} void set(bool o, const char *i, const QString &t) { on = o; ic = i; setToolTip(t); setAccessibleName(t); update(); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); frame(p, wash(40 * hov.v + 20 * prs.v)); p.drawPixmap(6, 6, glyph(ic, on ? bright() : wash(170))); if (on) p.fillRect(13, 27, 6, 2, bright()); }
};
Toplevel *windowOf(const Media::Player &p) {   // okno odtwarzacza; przeglądarki nie pozwalają pokazać się przez MPRIS, a karta z filmem ma jego tytuł w nazwie okna
    Toplevel *best = nullptr; int top = 0; if (!Toplevels::first) return best; const QString key = p.bus.section('.', 3, 3).toLower();
    for (auto t : Toplevels::first->list) { const QString a = t->appId.toLower(); if (!t->ready || a.isEmpty()) continue; int n = (a.contains(key) || key.contains(a) || a == p.entry.toLower()) ? 1 : 0; if (n && !p.title.isEmpty() && t->title.contains(p.title)) n = 2; if (n > top) { top = n; best = t; } } return best;
}
struct PlayerBar : QWidget {
    Song *song = new Song; Slider *at = new Slider; QLabel *t0 = new QLabel, *t1 = new QLabel; Mode *mix_ = new Mode("rw_shuffle", TR("Losowo")), *rep = new Mode("rw_repeat", TR("Powtarzanie")); Small *prev = new Small("rw_prev", TR("Poprzedni")), *next = new Small("rw_next", TR("Następny")), *more = new Small(nullptr, " "); Round *play = new Round("rw_pause"); QWidget *times = new QWidget; QTimer tick; int left = 0;
    static QString clock(qint64 us) { const qint64 s = us / 1000000; return s >= 3600 ? QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) : QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')); }
    PlayerBar() {
        auto v = new QVBoxLayout(this); v->setContentsMargins(20, 12, 20, 4); v->setSpacing(4); more->link = true; more->setCursor(Qt::PointingHandCursor); v->addWidget(more); v->addWidget(song); auto h = new QHBoxLayout(times); h->setContentsMargins(0, 2, 0, 0); h->setSpacing(8); for (auto t : {t0, t1}) { t->setFont(metro(12)); t->setMinimumWidth(34); } t1->setAlignment(Qt::AlignRight | Qt::AlignVCenter); h->addWidget(t0); h->addWidget(at, 1); h->addWidget(t1); v->addWidget(times); at->setAccessibleName(TR("Miejsce w utworze"));
        auto b = new QHBoxLayout; b->setSpacing(8); b->addWidget(mix_); b->addStretch(); b->addWidget(prev); b->addWidget(play); b->addWidget(next); b->addStretch(); b->addWidget(rep); v->addLayout(b); for (QWidget *w : {(QWidget *)mix_, (QWidget *)rep}) { auto p = w->sizePolicy(); p.setRetainSizeWhenHidden(true); w->setSizePolicy(p); }
        auto &m = Media::get(); connect(play, &Button::clicked, this, [] { Media::get().call("PlayPause"); }); connect(prev, &Button::clicked, this, [] { Media::get().call("Previous"); }); connect(next, &Button::clicked, this, [] { Media::get().call("Next"); });
        connect(mix_, &Button::clicked, this, [] { if (auto p = Media::get().current()) Media::get().set("Shuffle", !p->shuffle); }); connect(rep, &Button::clicked, this, [] { if (auto p = Media::get().current()) Media::get().set("LoopStatus", p->loop == "None" ? "Playlist" : p->loop == "Playlist" ? "Track" : "None"); });
        connect(more, &Button::clicked, this, [] { auto &m = Media::get(); auto l = m.live(); auto c = m.current(); if (l.size() > 1) m.choose(l[(l.indexOf(c) + 1) % l.size()]->bus); }); connect(song, &Button::clicked, this, [] { auto p = Media::get().current(); if (!p || !g_leave) return; if (windowOf(*p)) g_leave([b = *p] { if (auto t = windowOf(b)) t->raise(); }); else if (p->raise) g_leave([] { Media::get().call("Raise", {}, true); }); });
        connect(at, &QSlider::valueChanged, this, [this](int x) { t0->setText(clock(qint64(x) * 1000)); }); connect(at, &QSlider::sliderReleased, this, [this] { Media::get().seek(qint64(at->value()) * 1000); }); connect(&tick, &QTimer::timeout, this, [this] { step(); if (++left % 8 == 0) Media::get().refresh(); }); tick.start(500); connect(&m, &Media::changed, this, [this] { load(); }); load();
    }
    void step() { auto p = Media::get().current(); if (p && p->len > 0 && !at->isSliderDown()) at->setValue(p->now() / 1000); }
    void load() {
        auto &m = Media::get(); auto p = m.current(); if (!p) return; const QString t = p->title.isEmpty() ? TR("Nieznany utwór") : p->title; if (song->text() != t || song->artist != p->artist || song->app != p->name) { song->setText(t); song->artist = p->artist; song->app = p->name; song->setAccessibleName(t + (p->artist.isEmpty() ? QString() : ", " + p->artist)); song->setToolTip(song->accessibleName()); song->update(); }
        song->setCursor(p->raise || windowOf(*p) ? Qt::PointingHandCursor : Qt::ArrowCursor); if (song->url != p->art) { song->url = p->art; const QString u = p->art; if (u.isEmpty()) song->cover({}); else m.cover(u, song, [this, u](const QImage &i) { if (song->url == u) song->cover(i); }); }
        play->set(p->playing ? "rw_pause" : "rw_play", p->playing ? TR("Wstrzymaj") : TR("Odtwarzaj")); play->setEnabled(p->pause); for (auto [b, on] : {std::pair(prev, p->prev), std::pair(next, p->next)}) { b->setEnabled(on); b->setVisible(on || p->prev || p->next); } mix_->setVisible(p->hasShuffle); mix_->set(p->shuffle, "rw_shuffle", p->shuffle ? TR("Losowo: włączone") : TR("Losowo: wyłączone"));
        rep->setVisible(!p->loop.isEmpty()); rep->set(p->loop == "Track" || p->loop == "Playlist", p->loop == "Track" ? "rw_repeat1" : "rw_repeat", p->loop == "Track" ? TR("Powtarzaj utwór") : p->loop == "Playlist" ? TR("Powtarzaj wszystko") : TR("Bez powtarzania"));
        times->setVisible(p->len > 0); if (p->len > 0) { at->setEnabled(p->seek); if (!at->isSliderDown()) at->setRange(0, int(p->len / 1000)); t1->setText(clock(p->len)); step(); t0->setText(clock(qint64(at->value()) * 1000)); }
        auto l = m.live(); more->setVisible(l.size() > 1); if (l.size() > 1) { const QString s = TR("Odtwarzacz %1 z %2 – następny").arg(l.indexOf(p) + 1).arg(l.size()); more->setText(s); more->setAccessibleName(s); more->updateGeometry(); more->update(); }
    }
};

struct Quick : QWidget {
    struct Last { bool ok = false, wifi = false, radio = false, on = false, info = false, muted = false; const char *ic = nullptr; QString sub, text; int vol = -1; }; static Last &last() { static Last l; return l; }   // żeby po otwarciu nic nie przeskakiwało, zanim odpowiedzą nmcli i wpctl
    std::function<void()> changed; Small *all_ = new Small(nullptr, TR("Zmień ustawienia komputera"));
    std::function<void(std::function<void()>)> leave;   // zamknij panel, potem zrób
    Tile *net = new Tile("wifi_1", TR("Sieć")), *bt = new Tile("bluetooth", "Bluetooth"), *dnd = new Tile("alert_snooze", TR("Nie przeszkadzać")), *dark = new Tile("rw_dark", TR("Ciemne programy"));
    QHash<QString, Tile *> tiles; QGridLayout *g = new QGridLayout; Tile *edit = new Tile("rw_add", TR("Dodaj")); Fold *picker = nullptr; QVBoxLayout *col = nullptr; std::function<void(QWidget *)> reveal; static int &mic() { static int m = -1; return m; }
    static QStringList list() { if (!cfg().contains("sidepanel/tiles")) return {"net", "bt", "dnd", "dark", "night", "shot", "rec", "lock", "off"}; QStringList l = cfg().value("sidepanel/tiles").toStringList(); l.removeAll(QString()); l.removeDuplicates(); return l; }
    Tile *tile(const QString &id) {   // nullptr: nie ma już takiego programu albo opcji
        if (auto t = tiles.value(id)) return t; Tile *t = nullptr;
        if (id == "net") t = net; else if (id == "bt") t = btState() >= 0 ? bt : nullptr; else if (id == "dnd") t = dnd; else if (id == "dark") t = dark; else if (auto k = quickKind(id)) t = new Tile(k->ic, k->name);
        else if (id.startsWith("app:")) { for (auto &e : appEntries()) if (appId(e) == id) { t = new Tile("window", e.name); t->pic = entryIcon(e.icon); if (t->pic.isNull()) t->pic = icon("window"); break; } }
        else if (id.startsWith("ha:")) { const QString e = id.mid(3); t = new Tile(hassSign(e.section('.', 0, 0)), Hass::get().ents.value(e, {e, {}, {}}).name()); }
        if (!t) return nullptr; tiles[id] = row(t); if (id == "anim") needsVulkan(t); if (id == "rec") { auto s = new QTimer(t); connect(s, &QTimer::timeout, t, [this] { recShow(); }); s->start(1000); recShow(); } connect(t, &Button::clicked, this, [this, id] { if (picker) drop(id); else if (easyMode() && deepen) deepen(id, true); else run(id); }); t->more = [this, id] { if (picker) return; if (easyMode()) run(id); else if (deepen) deepen(id, true); }; t->setToolTip(t->text() + "\n" + moreTip()); return t;
    }
    void recShow() { if (auto t = tiles.value("rec")) { const qint64 s = recordingSince(); t->set(s, s ? TR("Stop") + " · " + recordingTime(s) : onOff(false), s); } }
    void arrange(const QString &fresh = {}) {
        while (auto i = g->takeAt(0)) delete i; int n = 0; QSet<Tile *> used; QStringList ha;
        for (auto &id : list()) if (auto t = tile(id)) { g->addWidget(t, n / 3, n % 3); n++; used << t; t->show(); t->del.to(picker ? 1 : 0); if (id == fresh && animationsOn()) { t->pop.v = 0; t->pop.goal = 0; t->pop.to(1); } if (id.startsWith("ha:")) ha << id.mid(3); }
        for (auto t : {net, bt, dnd, dark}) if (!used.contains(t)) { if (!t->parentWidget()) t->setParent(this); t->hide(); } for (auto t : std::as_const(tiles)) if (!used.contains(t)) t->hide();
        g->addWidget(row(edit), n / 3, n % 3); Hass::get().extra = ha;
    }
    void store(const QStringList &l) { cfg().setValue("sidepanel/tiles", l); cfg().sync(); }
    void drop(const QString &id) { auto l = list(); l.removeAll(id); store(l); arrange(); if (refill) refill(); }
    void run(const QString &id) {
        if (id == "net") { if (wifi) { QProcess::startDetached("nmcli", {"radio", "wifi", radio ? "off" : "on"}); QTimer::singleShot(700, this, [this] { refresh(); }); } else leave([] { launch("nm-connection-editor"); }); }
        else if (id == "bt") btPower(btState() != 1); else if (id == "dnd") { setQuiet(!cfg().value("notify/dnd", false).toBool()); refresh(); } else if (id == "dark") { flip("apps/dark"); applyAppScheme(); } else if (id == "night") { nightLightToggle(); applyNightLight(); refresh(); }
        else if (id == "mic") { QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SOURCE@", mic() == 1 ? "1" : "0"}); QTimer::singleShot(150, this, [this] { refresh(); }); }
        else if (id == "rec") { if (recordingSince()) { stopRecording(); leave([] {}); } else leave([n = screen()->name()] { launch("rosway record --full --screen=" + n); }); }
        else if (id == "awake") { setAwake(!keepAwake()); refresh(); } else if (id == "anim") { cfg().setValue("effects/animations", !animationsOn()); cfg().sync(); applyAnimations(); refresh(); }
        else if (auto k = quickKind(id)) leave([c = k->cmd] { launch(c); }); else if (id.startsWith("app:")) { if (insidePanel(id) && embed) return embed(id); for (auto &e : appEntries()) if (appId(e) == id) { leave([e] { runEntry(e); }); break; } }
        else if (id.startsWith("ha:")) hassAct(Hass::get().ents.value(id.mid(3)));
    }
    std::function<void()> refill; std::function<void(QString, bool)> deepen; std::function<void(QString)> embed;   // otwórz opcje kafelka na całym panelu
    void editing(bool on) {   // tryb edycji: krzyżyki na kafelkach i lista opcji pod nimi
        if (picker) { auto f = picker; picker = nullptr; refill = {}; f->moved = {}; f->done = [f] { f->deleteLater(); }; f->go(false); }
        if (on) {
            auto w = new Plate; auto b = new QVBoxLayout(w); b->setContentsMargins(12, 12, 12, 12); b->setSpacing(6); auto q = new QLineEdit; metroEdit(q, TR("Szukaj opcji albo programu")); b->addWidget(q); auto a = new QScrollArea; a->setFixedHeight(264); a->setWidgetResizable(true); a->setFrameShape(QFrame::NoFrame); a->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); a->setFocusPolicy(Qt::NoFocus); a->viewport()->setAutoFillBackground(false); thinBars(a); b->addWidget(a);
            refill = [this, a, q] {
                const int y = a->verticalScrollBar()->value(); auto w = new QWidget; auto l = new QVBoxLayout(w); l->setContentsMargins(0, 0, 8, 0); l->setSpacing(4); const auto have = list(); const QString s = q->text().trimmed(); int n = 0;
                auto put = [&](const QString &id, const QString &name, const QString &about, const char *ic, const QIcon &pic) { if (have.contains(id) || (!s.isEmpty() && !name.contains(s, Qt::CaseInsensitive) && !about.contains(s, Qt::CaseInsensitive))) return; auto c = new Choice(name, about); c->ic = ic; c->pic = pic; if (id == "anim") needsVulkan(c); l->addWidget(c); n++; connect(c, &Button::clicked, this, [this, q, id] { QTimer::singleShot(0, this, [this, q, id] { auto l = list(); if (!picker || l.contains(id)) return; l << id; store(l); arrange(id); refresh(); if (!q->text().isEmpty()) q->clear(); else if (refill) refill(); }); }); };
                for (auto &k : quickKinds()) if ((QString(k.id) != "bt" || btState() >= 0) && (QString(k.id) != "mic" || mic() >= 0)) put(k.id, k.name, k.about, k.ic, {});
                auto es = Hass::get().ents.values(); std::sort(es.begin(), es.end(), [](auto &x, auto &y) { return x.name().localeAwareCompare(y.name()) < 0; }); for (auto &e : es) if (hassTwo(e.domain()) || hassFire(e.domain())) put("ha:" + e.id, e.name(), "Home Assistant", hassSign(e.domain()), {});
                for (auto &e : appEntries()) { QIcon i = entryIcon(e.icon); put(appId(e), e.name, TR("Program") + (e.category.isEmpty() ? QString() : " · " + e.category), "desktop", i.isNull() ? icon("window") : i); }
                if (!n) l->addWidget(para(TR("Nic nie znaleziono."), 170, 260)); l->addStretch(); a->setWidget(w); w->setAutoFillBackground(false); a->verticalScrollBar()->setValue(y);
            };
            refill(); connect(q, &QLineEdit::textChanged, w, [this, a] { if (refill) { refill(); a->verticalScrollBar()->setValue(0); } }); connect(&Hass::get(), &Hass::changed, w, [this, n = Hass::get().ents.size()]() mutable { if (Hass::get().ents.size() != n) { n = Hass::get().ents.size(); if (refill) refill(); } }); Hass::get().refresh(true);
            picker = new Fold(w, false); picker->moved = [this, f = picker] { if (reveal) reveal(f); }; picker->done = [f = picker] { QTimer::singleShot(60, f, [f] { f->moved = {}; }); }; col->insertWidget(1, picker); picker->go(true);
        }
        edit->ic = on ? "rw_check" : "rw_add"; edit->setText(on ? TR("Gotowe") : TR("Dodaj")); edit->setToolTip(on ? TR("Kończy edycję") : TR("Dodaje i usuwa szybkie ustawienia")); edit->update(); for (auto t : std::as_const(tiles)) t->del.to(on ? 1 : 0); if (auto t = tiles.value("anim")) t->setEnabled(on || vulkan());   // w edycji kafelek da się usunąć
    }
    Small *mute = new Small("speaker_2", TR("Wycisz")); QSlider *vol = new Slider, *bri = new Slider; QWidget *volRow, *briRow; QTimer poll; bool wifi = false, radio = false, muted = false, busy = false;
    QWidget *line(QWidget *a, QSlider *s, const QString &name) {
        auto w = new QWidget; auto h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(8); h->addWidget(a); h->addWidget(s, 1); auto l = new QLabel; l->setFixedWidth(38); l->setAlignment(Qt::AlignRight | Qt::AlignVCenter); h->addWidget(l);
        s->setRange(0, 100); s->setAccessibleName(name); s->setToolTip(name); connect(s, &QSlider::valueChanged, l, [l](int v) { l->setText(QString("%1%").arg(v)); }); l->setText("0%"); return w;
    }
    Quick() {
        auto o = new QVBoxLayout(this); o->setContentsMargins(0, 0, 0, 0); o->setSpacing(0); auto area = new QScrollArea; area->setWidgetResizable(true); area->setFrameShape(QFrame::NoFrame); area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); area->setFocusPolicy(Qt::NoFocus); area->viewport()->setAutoFillBackground(false); o->addWidget(area, 1);
        auto in = new QWidget; auto v = new QVBoxLayout(in); v->setContentsMargins(20, 8, 20, 8); v->setSpacing(8); thinBars(area); col = v; g->setSpacing(4); for (int c : {0, 1, 2}) g->setColumnStretch(c, 1); v->addLayout(g);
        edit->setToolTip(TR("Dodaje i usuwa szybkie ustawienia")); connect(edit, &Button::clicked, this, [this] { editing(!picker); }); reveal = [area](QWidget *w) { area->ensureWidgetVisible(w, 0, 8); }; arrange();
        auto sun = new QLabel; sun->setPixmap(glyph("brightness_high", fore())); sun->setFixedSize(32, 32); sun->setAlignment(Qt::AlignCenter);
        v->addSpacing(8); v->addWidget(volRow = line(mute, vol, TR("Głośność"))); v->addWidget(briRow = line(sun, bri, TR("Jasność ekranu"))); bri->setMinimum(5); briRow->setVisible(brightnessPct() >= 0); row(volRow)->setEnabled(false); row(briRow); row(all_); for (auto [w, p] : {std::pair(volRow, "sound"), std::pair(briRow, "display")}) { w->setContextMenuPolicy(Qt::CustomContextMenu); connect(w, &QWidget::customContextMenuRequested, this, [this, p = QString(p)] { if (deepen) deepen(p, false); }); }
        v->addSpacing(10); auto gad = new Gadgets; v->addWidget(gad); v->addStretch(); area->setWidget(in); in->setAutoFillBackground(false); gad->reveal = [area](QWidget *w) { area->ensureWidgetVisible(w, 0, 8); };
        auto all = all_; all->link = true; all->setCursor(Qt::PointingHandCursor); auto foot = new QHBoxLayout; foot->setContentsMargins(20, 10, 20, 20); foot->addWidget(all); foot->addStretch(); auto bar = new PlayerBar; auto player = new Fold(bar, Media::get().playing(), 0, this); o->addWidget(player); o->addLayout(foot);
        connect(&Media::get(), &Media::changed, player, [this, player, bar] { const bool on = Media::get().playing() || (player->goal > 0 && Media::get().current()); if (on != (player->goal > 0)) { player->go(on); if (changed) changed(); } else if (player->a.state() != QAbstractAnimation::Running) player->apply(); });
        btWatch(this, [this] { refresh(); }); connect(&Hass::get(), &Hass::changed, this, [this] { hass(); }); connect(all, &Button::clicked, this, [this] { leave([] { launch("control"); }); });
        connect(vol, &QSlider::valueChanged, this, [this](int x) { if (!busy) QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(x) + "%"}); });
        connect(bri, &QSlider::valueChanged, this, [this](int x) { if (!busy) QProcess::startDetached("brightnessctl", {"-q", "set", QString::number(x) + "%"}); });
        connect(mute, &Button::clicked, this, [this] { QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", muted ? "0" : "1"}); QTimer::singleShot(150, this, [this] { refresh(); }); });
        connect(&poll, &QTimer::timeout, this, [this] { refresh(); }); poll.start(3000);
        if (auto &l = last(); l.ok) { wifi = l.wifi; radio = l.radio; net->ic = l.ic; net->setText(l.text); net->set(l.on, l.sub, l.info); } if (auto &l = last(); l.vol >= 0) { volRow->setEnabled(true); muted = l.muted; mute->ic = muted ? "speaker_mute" : "speaker_2"; busy = true; vol->setValue(l.vol); busy = false; }
        refresh();
    }
    void flip(const char *k) { cfg().setValue(k, !cfg().value(k, false).toBool()); cfg().sync(); refresh(); }
    void hass() { for (auto it = tiles.begin(); it != tiles.end(); ++it) if (it.key().startsWith("ha:")) { auto e = Hass::get().ents.value(it.key().mid(3)); if (e.id.isEmpty()) continue; it.value()->setText(e.name()); it.value()->set(e.ok() && hassTwo(e.domain()) && hassOn(e), e.ok() ? hassTwo(e.domain()) ? onOff(hassOn(e)) : TR("Uruchom") : TR("Niedostępne")); } }
    void refresh() {
        bool d = cfg().value("notify/dnd", false).toBool(), k = cfg().value("apps/dark", false).toBool(); dnd->set(d, onOff(d)); dark->set(k, onOff(k));
        if (auto t = tiles.value("night")) { const int m = cfg().value("nightlight/mode", 0).toInt(); t->set(m != 0, m == 2 ? TR("Według godzin") : m == 3 ? TR("Od zachodu słońca") : onOff(m != 0)); }
        if (auto t = tiles.value("awake")) t->set(keepAwake(), onOff(keepAwake())); if (auto t = tiles.value("anim")) t->set(animationsOn(), vulkan() ? onOff(animationsOn()) : TR("Niedostępne")); hass(); if (!Hass::get().extra.isEmpty()) Hass::get().refresh();
        auto micShow = [this] { if (auto t = tiles.value("mic")) t->set(mic() == 1, mic() < 0 ? TR("Brak mikrofonu") : onOff(mic() == 1)); }; micShow(); ask(this, "wpctl", {"get-volume", "@DEFAULT_AUDIO_SOURCE@"}, [micShow](const QString &o) { mic() = !o.startsWith("Volume:") ? -1 : o.contains("MUTED") ? 0 : 1; micShow(); });
        QString w; int b = btState(&w); if (b >= 0) bt->set(b, b && !w.isEmpty() ? w : onOff(b), b && !w.isEmpty());
        if (int x = brightnessPct(); x >= 0 && !bri->isSliderDown()) { busy = true; bri->setValue(x); busy = false; }
        ask(this, "wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"}, [this](const QString &o) {
            auto f = o.split(' ', Qt::SkipEmptyParts); bool ok = f.value(0) == "Volume:"; volRow->setEnabled(ok); if (!ok) return;
            muted = o.contains("MUTED"); mute->ic = muted ? "speaker_mute" : "speaker_2"; mute->update(); if (!vol->isSliderDown()) { busy = true; vol->setValue(qRound(f.value(1).toDouble() * 100)); busy = false; } last().muted = muted; last().vol = vol->value(); if (changed) changed();
        });
        ask(this, "nmcli", {"-t", "-f", "WIFI", "general"}, [this](const QString &r) {
            radio = r.trimmed() == "enabled";
            ask(this, "nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "device"}, [this](const QString &o) {
                QString air, wire; wifi = false;
                for (auto &l : o.split('\n', Qt::SkipEmptyParts)) { QString t = l.section(':', 0, 0), st = l.section(':', 1, 1), c = l.section(':', 2).replace("\\:", ":"); if (t == "wifi") wifi = true; if (!st.startsWith("connected")) continue; if (t == "wifi") air = c; if (t == "ethernet") wire = c.startsWith("netplan-") ? TR("Przewodowa") : c;   // nazwa nadana przez Ubuntu nic nie mówi
                     }
                net->ic = wifi ? radio ? "wifi_1" : "wifi_off" : wire.isEmpty() ? "plug_disconnected" : "desktop"; net->setText(wifi ? "Wi-Fi" : TR("Sieć")); net->update();
                net->set(wifi ? radio : !wire.isEmpty(), wifi ? !radio ? onOff(false) : air.isEmpty() ? TR("Brak połączenia") : air : wire.isEmpty() ? TR("Brak połączenia") : wire, !wifi || radio); last() = {true, wifi, radio, net->on, net->info, last().muted, net->ic, net->sub, net->text(), last().vol}; if (changed) changed();
            });
        });
    }
};

struct Card : QWidget {
    Card(const NoteInfo &n) {
        setProperty("row", true);
        auto h = new QHBoxLayout(this); h->setContentsMargins(12, 10, 8, 10); h->setSpacing(10); auto ic = new QLabel; ic->setPixmap(n.icon.isNull() ? glyph("alert", fore()) : n.icon.pixmap(24, 24)); ic->setFixedSize(24, 24); ic->setAlignment(Qt::AlignCenter); h->addWidget(ic, 0, Qt::AlignTop);
        auto v = new QVBoxLayout; v->setSpacing(3); h->addLayout(v, 1); auto label = [&](const QString &s, bool bold, int a) { auto l = new QLabel(s); l->setTextFormat(Qt::PlainText); l->setWordWrap(true); l->setMinimumWidth(0); l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); QFont f = font(); f.setBold(bold); l->setFont(f); auto p = l->palette(); p.setColor(QPalette::WindowText, wash(a)); l->setPalette(p); v->addWidget(l); };
        label(n.title, true, 255); if (!n.body.isEmpty()) label(n.body, false, 210); label(n.time.date() == QDate::currentDate() ? n.time.toString("HH:mm") : QLocale().toString(n.time, QLocale::ShortFormat), false, 140);
        auto x = new Small("rw_dismiss", TR("Usuń"), 24); h->addWidget(x, 0, Qt::AlignTop); connect(x, &Button::clicked, this, [id = n.id] { QTimer::singleShot(0, qApp, [id] { notifyForget(id); }); });
    }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), wash(22)); }
};
struct Notes : QWidget {
    QScrollArea *area = new QScrollArea; QLabel *none = new QLabel(TR("Brak nowych powiadomień")); Small *clear = new Small(nullptr, TR("Wyczyść wszystkie"));
    Notes() {
        auto v = new QVBoxLayout(this); v->setContentsMargins(20, 12, 20, 20); v->setSpacing(8); thinBars(area); v->addWidget(none, 1); v->addWidget(area, 1); v->addWidget(clear, 0, Qt::AlignRight); none->setAlignment(Qt::AlignHCenter | Qt::AlignTop); none->setContentsMargins(0, 40, 0, 0);
        area->setWidgetResizable(true); area->setFrameShape(QFrame::NoFrame); area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); area->viewport()->setAutoFillBackground(false); connect(clear, &Button::clicked, this, [] { notifyForget(0); });
    }
    void reload() {
        auto l = notifyHistory(); none->setVisible(l.isEmpty()); area->setVisible(!l.isEmpty()); clear->setVisible(!l.isEmpty()); auto w = new QWidget; auto v = new QVBoxLayout(w); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(8);
        for (auto &n : l) v->addWidget(new Card(n)); v->addStretch(); const int y = area->verticalScrollBar()->value(); area->setWidget(w); w->setAutoFillBackground(false); area->verticalScrollBar()->setValue(y);
    }
};
int g_tab = 0;   // ostatnio otwarta zakładka

// zajmuje cały ekran, więc kliknięcie obok panelu go zamyka
struct SidePanel : QWidget {
    QWidget *body; double open = 0, from = 0, goal = 0, now = 0; bool closing = false, running = false; Bands shot; QElapsedTimer clock; QPointer<QWidget> fwd;
    QStackedWidget *deep = nullptr; Quick *quick = nullptr; QPointer<OptionsPage> page; bool direct = false; // page: opcje na cały panel; direct: otwarte ikoną z paska zadań
    SidePanel(QScreen *s, const QString &first = {}) {
        g_panelScreen = s;
        appEntries(true);   // programy zainstalowane od ostatniego razu (np. iCloud z Panelu sterowania)
        setAttribute(Qt::WA_DeleteOnClose); resize(s->size());
        auto l = layer(this, s, LW::LayerOverlay, "side-panel", LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight));
        ls = l; l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive); windowHandle()->installEventFilter(this);
        connect(&wide.a, &QVariantAnimation::valueChanged, this, [this] { if (!running) { body->setGeometry(strip()); follow(); } }); connect(&seat, &QTimer::timeout, this, [this] { sit(); }); late.setSingleShot(true); connect(&late, &QTimer::timeout, this, [this] { if (waiting && app) { waiting = false; if (splash) return dismiss(); app->say(TR("Program nie otworzył nowego okna. Możliwe, że już działa.")); } });
        body = new QWidget(this); { QPalette p(fore(), back()); for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(r, fore()); body->setPalette(p); } body->setGeometry(width() - kWidth, 0, kWidth, height()); if (!first.isEmpty()) g_tab = first == "notes"; fill(); if (first.startsWith("app:")) embed(first); else if (!first.isEmpty() && first != "notes") { direct = true; go(first, false); }
        again.setSingleShot(true); again.setInterval(500); connect(&again, &QTimer::timeout, this, [this] { reseat(); }); auto fw = new QFileSystemWatcher({qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc")}, this); connect(fw, &QFileSystemWatcher::directoryChanged, &again, qOverload<>(&QTimer::start));
        setFocusPolicy(Qt::StrongFocus); slide(1); show(); setFocus();
    }
    // ---- program w panelu: panel szerszy o 30% (albo tyle, ile ustawiono krawędzią), okno programu pod otworem (dockapp.h)
    QPointer<DockPage> app; QPointer<Grip> grip; QPointer<Toplevel> win; QString appTile; QSet<Toplevel *> before; bool waiting = false, placed = false; int tries = 0; bool quit = false, splash = false; QElapsedTimer since; QTimer late, seat; LW *ls = nullptr; Fade veil{this, 220}, wide{this, 320};
    int wid() const { return qMin(width(), kWidth + qRound((appW - kWidth) * wide.v)); }
    QRect hole() const { const int w = qMin(width(), appW); return {width() - w, 0, w, height()}; }
    static constexpr int kApp = kWidth * 13 / 10; int appW = kApp; QPointer<Edge> rim; QElapsedTimer keyed;
    int fit(int w) const { return qBound(360, w, qMax(360, screen()->geometry().width() * 7 / 10)); }   // 360: tyle mieszczą najwęższe okna GTK
    void keys() { makeRoom(screen(), hole().width()); dockKeys(hole().translated(screen()->geometry().topLeft()), screen()->geometry()); keyed.start(); }
    void follow() { const int x = strip().x(); if (rim) rim->setGeometry(x - Edge::Z, 0, Edge::Z, height()); if (grip) grip->at(x); }
    void frameOn() { if (!grip) return; follow(); rim->show(); rim->raise(); grip->show(); grip->raise(); }
    void stretch() {   // w czasie przeciągania program zakrywa zasłona, a okno dostaje rozmiar po puszczeniu
        rim->begun = [this] { placed = false; seat.stop(); windowHandle()->setMask({}); veil.to(1); app->say(QString("%1 px").arg(appW)); };
        rim->moved = [this](int x) { appW = fit(width() - x); body->setGeometry(strip()); follow(); app->say(QString("%1 px").arg(appW)); update(); };
        rim->done = [this] { cfg().setValue("sidepanel/width/" + appTile.mid(4), appW); cfg().sync(); keys(); tries = 0; if (win) seat.start(50); };
    }
    void aim() { if (placed && grip) windowHandle()->setMask(QRegion(grip->geometry()) + rim->geometry()); }   // poza uchwytem kliknięcia trafiają do programu
    void embed(const QString &id) {
        const AppEntry *e = nullptr; for (auto &x : appEntries()) if (appId(x) == id) e = &x; if (!e) return; auto all = Toplevels::first; if (!all) { leaveWith([x = *e] { runEntry(x); }); return; }
        appTile = id; app = new DockPage(*e, &veil.v); veil.v = veil.goal = 1; placed = false; 
        appW = fit(cfg().value("sidepanel/width/" + id.mid(4), kApp).toInt()); delete grip; delete rim; rim = new Edge(this); stretch(); grip = new Grip(this); grip->moved = [this] { aim(); }; connect(grip->back, &Button::clicked, this, [this] { unembed(); }); connect(grip->hide_, &Button::clicked, this, [this] { dismiss(); }); connect(grip->pop, &Button::clicked, this, [this] { release(); }); connect(grip->shut, &Button::clicked, this, [this] { if (win) { quit = true; win->close(); } else dismiss(); });   // gdy program pyta o zapis, panel zostaje
        quit = splash = false; if (!running && isVisible()) frameOn(); else { grip->hide(); rim->hide(); }
        ls->setKeyboardInteractivity(LW::KeyboardInteractivityNone); deep->addWidget(app); deep->setCurrentWidget(app); if (isVisible()) wide.to(1); else wide.v = wide.goal = 1; keys(); since.start();
        connect(all, &Toplevels::changed, app, [this] { watch(); }); for (auto t : all->list) if (!t->child && (g_docked.value(id) == t || (!g_docked.contains(id) && ownerOf(id, t)))) return take(t);   // już uruchomiony
        before = QSet<Toplevel *>(all->list.begin(), all->list.end()); waiting = true; late.start(25000); if (!launch(e->terminal ? (newTerminal() ? "cmd " : "foot ") + e->exec : e->exec)) { waiting = false; late.stop(); app->say(TR("Nie można uruchomić programu")); }
    }
    void take(Toplevel *t) {
        waiting = false; late.stop(); win = t; g_docked[appTile] = t; if (entryIdForApp(t->appId) != appTile.mid(4)) { cfg().setValue("sidepanel/appid/" + appTile.mid(4), t->appId); cfg().sync(); }
        connect(t, &Toplevel::gone, app, [this] { const bool shown = placed; win = nullptr; placed = false; windowHandle()->setMask({}); veil.to(1); g_docked.remove(appTile); if (!quit && since.elapsed() < 12000) { before.clear(); for (auto x : Toplevels::first->list) before << x; waiting = splash = true; late.start(shown ? 700 : 8000); } else dismiss(); });   // okno powitalne zastępuje zaraz właściwe; gdy nic nie przyszło, program zamknięto i panel znika
        tries = 0; t->raise(); seat.start(50);
    }
    void sit() {   // okno jest aktywne, a panel stoi: ustaw je pod otworem i odsłoń
        if (!win || !app) return seat.stop(); if (running || wide.v < 1 || keyed.elapsed() < 450 || !win->active || win->minimized) { if (++tries % 20 == 0 && !running) win->raise(); if (tries > 120) { seat.stop(); app->say(TR("Nie można uruchomić programu")); } return; }
        seat.stop(); dockPress("F19"); QTimer::singleShot(260, app, [this] { if (!win || closing) return; placed = true; grip->pop->setEnabled(true); aim(); veil.to(0); if (user) user->raise(); user = nullptr; });
    }
    // labwc po wczytaniu ustawień (np. zmiana motywu) układa przyciągnięte okna od nowa, więc program wraca pod panel, a aktywne zostaje okno, w którym się pracuje
    QTimer again; QPointer<Toplevel> user;
    void reseat() { if (!win || !placed || closing || seat.isActive()) return; user = nullptr; for (auto t : Toplevels::first->list) if (t->active && t != win) user = t; tries = 0; win->raise(); seat.start(50); }
    void watch() {
        if (closing || !app) return; const auto &l = Toplevels::first->list;
        if (waiting) { for (auto t : l) if (!before.contains(t) && t->ready && !t->child && !dialogApp(t->appId)) return take(t); return; }
        if (!win || !placed) return; if (win->minimized) { win->active = false; return dismiss(); }
    }
    void cover() { windowHandle()->setMask({}); veil.a.stop(); veil.v = veil.goal = 1; seat.stop(); late.stop(); placed = waiting = false; makeRoom(screen(), 0); if (rim) { rim->hide(); rim->deleteLater(); rim = nullptr; } if (grip) { grip->hide(); grip->deleteLater(); grip = nullptr; } }
    void unembed() {   // strzałka wstecz: program zostaje schowany, panel wraca do kafelków
        cover(); if (win) win->set_minimized(); win = nullptr; auto a = app; app = nullptr; deep->setCurrentIndex(0); QTimer::singleShot(0, a, [a] { a->hide(); a->deleteLater(); }); wide.to(0); ls->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive); quick->refresh(); update(); setFocus();
    }
    void release() { if (!win) return; win->raise(); dockPress("F20"); g_docked.remove(appTile); win = nullptr; QTimer::singleShot(120, this, [this] { dismiss(); }); }   // z powrotem zwykłe okno
    void leaveWith(std::function<void()> f) { after = f; dismiss(); }

    ~SidePanel() override { if (app) makeRoom(screen(), 0); g_leave = {}; notifyWatch({}); }
    void fill() {
        body->setFont(metro(13)); auto out = new QVBoxLayout(body); out->setContentsMargins(0, 0, 0, 0); deep = new QStackedWidget; out->addWidget(deep); auto base = new QWidget; deep->addWidget(base); auto v = new QVBoxLayout(base); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0); auto h = new QHBoxLayout; h->setContentsMargins(20, 18, 8, 8); h->setSpacing(16); v->addLayout(h); auto st = new QStackedWidget; v->addWidget(st, 1);
        auto q = quick = new Quick; q->deepen = [this](const QString &id, bool tile) { direct = false; go(id, tile); }; q->embed = [this](const QString &id) { embed(id); }; auto n = new Notes; st->addWidget(q); st->addWidget(n); Tab *a = new Tab(TR("Szybkie ustawienia")), *b = new Tab(TR("Powiadomienia")); h->addWidget(a); h->addWidget(b); h->addStretch(); q->changed = [this] { if (running && !closing) shot.take(body); };
        auto sel = [st](int i) { g_tab = i; const bool turn = st->currentIndex() != i && st->isVisible() && animationsOn(); st->setCurrentIndex(i); if (turn) new Enter(st); if (i) notifyHide(); }; connect(a, &Button::clicked, this, [sel] { sel(0); }); connect(b, &Button::clicked, this, [sel] { sel(1); });
        auto upd = [n, b] { n->reload(); b->count = notifyHistory().size(); b->updateGeometry(); b->update(); }; upd(); notifyWatch(upd); (g_tab ? b : a)->setChecked(true); sel(g_tab);
        g_leave = q->leave = [this](std::function<void()> f) { after = f; dismiss(); };
    }
    void go(const QString &id, bool tile) {
        auto old = page; page = new OptionsPage(id, tile, [this] { home(); }); page->drop = [this, id] { quick->drop(id); }; page->embed = [this](const QString &id) { embed(id); if (page) { auto p = page; page = nullptr; p->poll.stop(); p->deleteLater(); } }; page->changed = [this] { if (running && !closing) shot.take(body); }; deep->addWidget(page); deep->setCurrentWidget(page); if (old) old->deleteLater(); if (deep->isVisible() && animationsOn()) new Enter(deep);
    }
    void home() { if (!page) return; direct = false; deep->setCurrentIndex(0); auto p = page; page = nullptr; p->poll.stop(); QTimer::singleShot(0, p, [p] { p->hide(); p->deleteLater(); }); quick->refresh(); if (animationsOn()) new Enter(deep); setFocus(); }
    std::function<void()> after;   // po schowaniu panelu (zrzut ekranu ma go nie obejmować)
    void closeEvent(QCloseEvent *) override { if (after) QTimer::singleShot(120, qApp, after); }
    QRect strip() const { int w = wid(); return {width() - qRound(w * open), 0, w, height()}; }
    // W czasie ruchu rysowany jest gotowy obraz treści, a kolejne klatki wyznacza kompozytor (requestUpdate), więc ruch ma częstotliwość ekranu.
    static constexpr double In = 480, Out = 320;
    void slide(double to) {
        if (!animationsOn()) { open = goal = to; end(); return; }
        shot.take(body); body->hide(); from = open; goal = to; now = 0; running = true; clock.invalidate(); update(QRect(width() - wid() - 1, 0, wid() + 1, height()));
        QTimer::singleShot(1500, this, [this, to] { if (running && goal == to) end(); });   // gdyby kompozytor przestał zamawiać klatki (wygaszony ekran)
    }
    void end() { running = false; open = goal; if (closing) { close(); return; } body->setGeometry(strip()); body->show(); frameOn(); shot = {}; update(); }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (o != windowHandle() || e->type() != QEvent::UpdateRequest || !running) return false;
        now = clock.nsecsElapsed() / 1e6; const double len = closing ? Out : In; const auto was = strip(); open = from + (goal - from) * eased(now, len);
        if (now >= (closing ? len : qMax<double>(len, shot.total() + kLag))) { end(); return true; }
        repaint((was | strip()).adjusted(-2, 0, 0, 0)); windowHandle()->requestUpdate(); return true;
    }
    static constexpr int kLag = 60;   // treść rusza chwilę po panelu
    void dismiss() { if (!closing) { if (app) { if (win) win->set_minimized(); cover(); } if (running) { body->setGeometry(width() - wid(), 0, wid(), height()); } closing = true; slide(0); } }
    void resizeEvent(QResizeEvent *) override { if (!running) body->setGeometry(strip()); else if (body->height() != height()) { body->setGeometry(width() - wid(), 0, wid(), height()); shot.take(body); } }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const double w = wid(), x = width() - w * open; p.setRenderHint(QPainter::Antialiasing); p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (app) p.setOpacity(veil.v); p.fillRect(QRectF(x, 0, w, height()), back()); p.setOpacity(1); p.fillRect(QRectF(x - 1, 0, 1, height()), wash(40)); if (!running) return;
        shot.draw(p, {x, 0}, closing ? 1e6 : now - kLag); if (!clock.isValid()) { clock.start(); windowHandle()->requestUpdate(); }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (!strip().contains(e->pos())) return dismiss(); if (!running || closing) return;
        end(); if (auto w = body->childAt(body->mapFrom(this, e->pos()))) { fwd = w; pass(e); }   // kliknięcie w trakcie wysuwania kończy ruch i trafia w to, co pod wskaźnikiem
    }
    void mouseReleaseEvent(QMouseEvent *e) override { if (fwd) pass(e); fwd = nullptr; }
    void mouseMoveEvent(QMouseEvent *e) override { if (fwd) pass(e); }
    void pass(QMouseEvent *e) { QMouseEvent m(e->type(), fwd->mapFromGlobal(e->globalPosition()), e->globalPosition(), e->button(), e->buttons(), e->modifiers()); QApplication::sendEvent(fwd, &m); }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() != Qt::Key_Escape) return; if (page && !direct) home(); else dismiss(); }
};
QPointer<SidePanel> g_panel;
void watchDocked() {   // schowane okno przywrócone z paska zadań wraca razem z panelem
    static bool once = false; if (once || !Toplevels::first) return; once = true;
    QObject::connect(Toplevels::first, &Toplevels::changed, qApp, [] { if (g_panel) return; for (auto i = g_docked.cbegin(); i != g_docked.cend(); ++i) if (auto t = i.value(); t && t->active && !t->minimized) { const QString id = i.key(); openSidePanel(id, nullptr); return; } });
}

struct Hint : QWidget {
    Fade seen{this, 180}, hot{this, 160}; QTimer hide_; bool over = false; QScreen *scr;
    Hint(QScreen *s) : scr(s) {
        setFixedSize(kHint, kHint); auto l = layer(this, s, LW::LayerTop, "side-panel-hint", LW::Anchors(LW::AnchorTop | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone); l->setMargins({0, kBelow, 0, 0});   // pod belką tytułu, żeby nie zasłaniać przycisku „Zamknij” zmaksymalizowanego okna
        hide_.setSingleShot(true); hide_.setInterval(1300); connect(&hide_, &QTimer::timeout, this, [this] { gone(); });
        connect(&seen.a, &QVariantAnimation::finished, this, [this] { if (seen.goal == 0) shut(); });
    }
    std::function<void()> closed; void shut() { hide(); if (closed) closed(); }
    void pop() { over = false; hide_.start(); show(); seen.to(1); }
    void gone() { seen.to(0); if (!animationsOn()) shut(); }
    void enterEvent(QEnterEvent *) override { over = true; hide_.stop(); seen.to(1); hot.to(1); }
    void leaveEvent(QEvent *) override { over = false; hide_.start(); hot.to(0); }
    void activate() { hide_.stop(); over = false; seen.to(0); hot.to(0); shut(); if (!g_panel) g_panel = new SidePanel(scr); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) activate(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setOpacity(seen.v); p.translate(kHint * .4 * (1 - seen.v), 0); p.fillRect(rect(), mix(back(), fore(), .16 * hot.v)); p.setPen(wash(70)); p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(fore(), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); QPointF m = QRectF(rect()).center(); p.drawPolyline(QPolygonF{m + QPointF(4, -9), m + QPointF(-5, 0), m + QPointF(4, 9)});
    }
};

// warstwa Top: pod oknami na pełnym ekranie (gry, filmy), więc róg tam nie przeszkadza
struct Corner : QWidget {
    Hint hint; QTimer dwell; QElapsedTimer armed;   // po dotknięciu rogu powierzchnia znika, więc kliknięcie trafia w okno pod nią; wraca, gdy zniknie przycisk panelu
    Corner(QScreen *s) : hint(s) {
        hint.closed = [this] { arm(); }; setFixedSize(kCorner, kCorner); auto l = layer(this, s, LW::LayerTop, "side-panel-corner", LW::Anchors(LW::AnchorTop | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        dwell.setSingleShot(true); dwell.setInterval(120); connect(&dwell, &QTimer::timeout, this, [this] { if (g_panel) arm(); else hint.pop(); }); show();
    }
    void arm() { armed.start(); show(); }
    void enterEvent(QEnterEvent *) override {
        const bool still = armed.isValid() && armed.elapsed() < 250; hide();   // wskaźnik cały czas stoi w rogu: bez ponownego pokazywania
        if (still) QTimer::singleShot(1500, this, [this] { arm(); }); else dwell.start();
    }
};
QHash<QScreen *, Corner *> g_corners;

// ---- okno przeciągnięte w prawy górny róg trafia do panelu. Tylko to okno: bez kafelka i bez zmiany sposobu uruchamiania programu. Początek przeciągania zgłasza belka okna (rc.xml: „rosway drag”). W trakcie labwc nie mówi
// nikomu, gdzie jest wskaźnik, ale po puszczeniu od razu oddaje go powierzchni pod nim: przezroczysta warstwa na cały ekran dowiaduje się więc, że okno
// puszczono i gdzie, po czym znika.
struct Drop : QWidget {
    Fade seen{this, 180}; QTimer tired; static inline QList<Drop *> all; static constexpr int Z = kHint + 16;
    Drop(QScreen *s) {
        all << this; setAttribute(Qt::WA_DeleteOnClose); auto l = layer(this, s, LW::LayerOverlay, "side-panel-drop", LW::Anchors(LW::AnchorTop | LW::AnchorRight | LW::AnchorBottom | LW::AnchorLeft)); resize(s->size());
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone); tired.setSingleShot(true); connect(&tired, &QTimer::timeout, this, [] { done({}); }); tired.start(120000); show(); seen.to(1);
    }
    ~Drop() override { all.removeAll(this); }
    static QString target(Toplevel **w) {   // kafelek aktywnego okna; pusto: nie da się go przypiąć
        if (!Toplevels::first) return {}; for (auto t : Toplevels::first->list) if (t->active && !t->minimized) {
            if (t->child || t->full || t->appId.isEmpty()) return {}; QString id = webAppId(t->appId, t->title); if (id.isEmpty()) id = entryIdForApp(t->appId); if (id.isEmpty()) return {}; id = "app:" + id;
            if (auto d = g_docked.value(id); d && d != t) return {}; bool known = false; for (auto &e : appEntries()) known |= appId(e) == id; if (!known) return {}; *w = t; return id; }
        return {};
    }
    static void done(std::function<void()> f) { for (auto d : std::as_const(all)) { d->tired.stop(); d->hide(); d->deleteLater(); } all.clear(); if (f) QTimer::singleShot(0, qApp, f); }
    void enterEvent(QEnterEvent *e) override {
        if (all.isEmpty()) return; const QPointF p = e->position(); if (p.x() > 8 || p.y() > 8) deskDrag(false); if (p.x() < width() - Z || p.y() > Z) return done({});
        done([s = QPointer<QScreen>(screen())] { Toplevel *t = nullptr; const QString id = target(&t); if (id.isEmpty()) return; g_docked[id] = t; openSidePanel(id, s); });
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const QRect r(width() - kHint, 0, kHint, kHint); p.setOpacity(seen.v); p.translate(kHint * .4 * (1 - seen.v), 0); p.fillRect(r, back()); p.setPen(wash(70)); p.drawRect(r.adjusted(0, 0, -1, -1)); p.drawPixmap(r.center() - QPoint(11, 11), glyph("rw_side", fore(), 24));
    }
};
void dragKeys() {   // belki okien w rc.xml z wersji bez przypinania
    QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return; QString s = f.readAll(); f.close(); const int at = s.lastIndexOf("</mouse>"); if (at < 0 || s.contains("\"rosway drag\"")) return;
    QString k; for (auto [c, b] : {std::pair("Title", "Left"), std::pair("Frame", "A-Left")}) k += QString("\n    <context name=\"%1\"><mousebind button=\"%2\" action=\"Drag\"><action name=\"Execute\" command=\"rosway drag\"/><action name=\"Move\"/></mousebind></context>").arg(c, b);
    s.insert(at, k + "\n  "); QSaveFile o(f.fileName()); if (!o.open(QIODevice::WriteOnly)) return; o.write(s.toUtf8()); if (o.commit()) QProcess::startDetached("labwc", {"--reconfigure"});
}
}

bool isDocked(const Toplevel *t) { return t && std::any_of(g_docked.cbegin(), g_docked.cend(), [t](const QPointer<Toplevel> &d) { return d == t; }); }
void windowDragged() {
    if (!cfg().value("sidepanel/enabled", true).toBool()) return; Drop::done({}); Toplevel *t = nullptr; if (Drop::target(&t).isEmpty()) return; for (auto s : qApp->screens()) if (!s->name().isEmpty()) new Drop(s);
}

void applySidePanel() {
    static bool once = false;
    if (!once) {
        once = true; watchDocked(); dragKeys(); resumeQuiet(); (new Driver)->install(); Media::get(); QObject::connect(qApp, &QGuiApplication::screenAdded, qApp, [] { applySidePanel(); });
        QObject::connect(qApp, &QGuiApplication::screenRemoved, qApp, [](QScreen *s) { delete g_corners.take(s); if (g_panel && g_panel->screen() == s) delete g_panel; });
    }
    if (!cfg().value("sidepanel/enabled", true).toBool()) { qDeleteAll(g_corners); g_corners.clear(); return; }
    for (auto s : qApp->screens()) if (!g_corners.contains(s) && !s->name().isEmpty()) g_corners[s] = new Corner(s);
}
bool openSidePanel(const QString &page, QScreen *s) {
    if (!cfg().value("sidepanel/enabled", true).toBool()) return false; if (!s) s = qApp->primaryScreen(); if (!s) return false; watchDocked(); if (g_panel && g_panel->app && !g_panel->closing) { g_panel->leaveWith([page, s = QPointer<QScreen>(s)] { openSidePanel(page, s); }); return true; } if (!g_panel) g_panel = new SidePanel(s, page); return true;
}
