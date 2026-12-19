// Panel boczny na wzór paska funkcji (charms) z Windows 8: wskaźnik w prawym górnym rogu pokazuje kwadrat, kliknięcie kwadratu wysuwa panel.
// Na górze panelu są zakładki: szybkie ustawienia (kafelki i suwaki) i powiadomienia (ta sama historia co pod dzwonkiem na pasku LiberNT).
#include <QVariantAnimation>
#include "ros.h"
#include <LayerShellQt/Window>
#include <QAbstractButton>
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
using namespace ros;
using LW = LayerShellQt::Window;

namespace {
const int kCorner = 2, kHint = 56, kWidth = 345;

LW *layer(QWidget *w, QScreen *s, LW::Layer l, const char *scope, LW::Anchors a) {
    w->setAttribute(Qt::WA_TranslucentBackground); w->setWindowFlag(Qt::FramelessWindowHint); w->winId(); w->windowHandle()->setScreen(s);
    auto x = LW::get(w->windowHandle()); x->setLayer(l); x->setScope(scope); x->setAnchors(a); return x;
}
// wygląd Windows 8: jednolite tło w ciemnym odcieniu akcentu motywu, biały tekst, ostre krawędzie, cienkie duże nagłówki
QColor accent(int sat, int val) { QColor c = Theme::get().palette().color(QPalette::Highlight); return QColor::fromHsv(c.hsvSaturation() < 40 || c.hsvHue() < 0 ? 255 : c.hsvHue(), sat, val); }   // szary motyw: fiolet jak w Windows 8
QColor back() { return accent(225, 105); }
QColor fore() { return Qt::white; }
QColor onBack() { return accent(205, 190); }   // włączone
QColor onFore() { return Qt::white; }
QColor bright() { return accent(95, 255); }    // wskazówki i paski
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
    Button() { setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::TabFocus); }
    void frame(QPainter &p, const QColor &bg) { p.fillRect(rect(), bg); if (hasFocus()) { p.setPen(QPen(fore(), 1, Qt::DotLine)); p.drawRect(rect().adjusted(0, 0, -1, -1)); } }
};
struct Tab : Button {   // nagłówki jak w Metro: duży cienki napis, nieaktywny przygaszony
    int count = 0;
    Tab(const QString &t) { setText(t); setCheckable(true); setAutoExclusive(true); setFont(metro(18, true)); setCursor(Qt::PointingHandCursor); }
    QSize sizeHint() const override { return {QFontMetrics(metro(18, true)).horizontalAdvance(text()) + 2 + (count ? 20 : 0), 40}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); const QColor c = isChecked() ? fore() : wash(underMouse() ? 200 : 130); p.setPen(c); p.setFont(metro(18, true)); p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, text());
        if (count) { p.setFont(metro(11)); p.drawText(QRect(QFontMetrics(metro(18, true)).horizontalAdvance(text()) + 4, 6, 18, 16), Qt::AlignLeft | Qt::AlignVCenter, QString::number(count)); }
        if (hasFocus()) { p.setPen(QPen(fore(), 1, Qt::DotLine)); p.drawRect(rect().adjusted(0, 0, -1, -1)); }
    }
};
struct Tile : Button {   // symbol nad podpisem, trzy w rzędzie; włączony ma wypełnione tło
    const char *ic; QString sub; bool on = false, info = false;   // info: podpis to nazwa sieci albo urządzenia
    Tile(const char *i, const QString &t) : ic(i) { setText(t); setFixedHeight(88); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); setAccessibleName(t); setToolTip(t); }
    QSize sizeHint() const override { return {98, 88}; }
    QSize minimumSizeHint() const override { return {60, 88}; }
    void set(bool o, const QString &s, bool i = false) { if (on == o && sub == s && info == i) return; on = o; sub = s; info = i; setToolTip(text() + ": " + s); setAccessibleDescription(s); update(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); frame(p, on ? onBack().lighter(isDown() ? 90 : underMouse() ? 112 : 100) : wash(isDown() ? 55 : underMouse() ? 32 : 0));
        p.drawPixmap((width() - 32) / 2, 12, glyph(ic, fore(), 32)); p.setFont(metro(12)); p.setPen(fore()); const QRect r(4, 49, width() - 8, 34); const QString t = info && !sub.isEmpty() ? sub : text();
        const QFontMetrics m(metro(12)); if (info || !t.contains(' ') || m.horizontalAdvance(t) <= r.width()) p.drawText(r, Qt::AlignHCenter | Qt::AlignTop, m.elidedText(t, Qt::ElideRight, r.width())); else p.drawText(r, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, t);
    }
};
struct Small : Button {   // sam symbol albo przycisk z ramką; link: sam napis, jak „Zmień ustawienia komputera”
    const char *ic; bool link = false;
    Small(const char *i, const QString &tip, int z = 32) : ic(i) { setToolTip(tip); setAccessibleName(tip); if (ic) setFixedSize(z, z); else { setText(tip); setToolTip({}); setFixedHeight(30); setFont(metro(13)); } }
    QSize sizeHint() const override { return ic ? size() : QSize(QFontMetrics(metro(13)).horizontalAdvance(text()) + (link ? 2 : 30), 30); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (!ic) { const bool inv = !link && isDown(); frame(p, inv ? fore() : wash(!link && underMouse() ? 45 : 0)); if (!link) { p.setPen(QPen(fore(), 2)); p.setBrush(Qt::NoBrush); p.drawRect(rect().adjusted(1, 1, -1, -1)); } p.setFont(metro(13)); p.setPen(inv ? back() : link && !underMouse() ? wash(215) : fore()); p.drawText(rect(), link ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignCenter, text()); return; }
        frame(p, wash(isDown() ? 60 : underMouse() ? 40 : 0)); const int z = width() < 30 ? 12 : 20; p.drawPixmap((width() - z) / 2, (height() - z) / 2, glyph(ic, fore(), z));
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
void thinBars(QAbstractScrollArea *a) { a->verticalScrollBar()->setStyleSheet("QScrollBar{background:transparent;width:8px;margin:0}QScrollBar::handle{background:rgba(255,255,255,90);min-height:30px;margin-left:3px}QScrollBar::handle:hover{background:rgba(255,255,255,160)}QScrollBar::add-line,QScrollBar::sub-line{height:0}QScrollBar::add-page,QScrollBar::sub-page{background:transparent}"); }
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
        setFixedHeight(110); setFrameShape(QFrame::NoFrame); { auto p = palette(); p.setColor(QPalette::Base, QColor::fromRgb(back().lighter(118).rgb())); p.setColor(QPalette::Text, fore()); p.setColor(QPalette::PlaceholderText, wash(150)); setPalette(p); viewport()->setPalette(p); } thinBars(this); setPlaceholderText(TR("Wpisz notatkę…")); setTabChangesFocus(true); QFile f(path()); if (f.open(QIODevice::ReadOnly)) setPlainText(QString::fromUtf8(f.readAll()));
        t.setSingleShot(true); t.setInterval(600); connect(&t, &QTimer::timeout, this, [this] { save(); }); connect(this, &QPlainTextEdit::textChanged, this, [this] { dirty = true; t.start(); });
    }
    ~NoteGadget() override { save(); }
    void save() { if (!dirty) return; QDir().mkpath(QFileInfo(path()).path()); QSaveFile f(path()); if (f.open(QIODevice::WriteOnly)) { f.write(toPlainText().toUtf8()); if (f.commit()) dirty = false; } }
};
struct GadgetKind { const char *id; QString name, about; std::function<QWidget *()> make; };
QList<GadgetKind> gadgetKinds() {
    return {{"clock", TR("Zegar"), TR("Tarcza zegara i dzisiejsza data"), [] { return new ClockGadget; }}, {"calendar", TR("Kalendarz"), TR("Miesiąc z zaznaczonym dniem"), [] { return new CalendarGadget; }},
            {"load", TR("Obciążenie komputera"), TR("Procesor, pamięć i miejsce na dysku"), [] { return new LoadGadget; }}, {"note", TR("Notatka"), TR("Krótki tekst, zapisuje się sam"), [] { return new NoteGadget; }}};
}
struct Plate : QWidget { void paintEvent(QPaintEvent *) override { QPainter p(this); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(wash(22)); p.drawRect(rect()); } };
struct Choice : Button {   // pozycja na liście do dodania
    QString about; Choice(const GadgetKind &k) : about(k.about) { setText(k.name); setToolTip(k.about); setAccessibleName(k.name); setFixedHeight(50); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    QSize sizeHint() const override { return {200, 50}; }
    void paintEvent(QPaintEvent *) override { QPainter p(this); frame(p, wash(isDown() ? 45 : underMouse() ? 34 : 14)); p.setPen(fore()); QRect r(12, 0, width() - 48, height()); p.drawText(r.adjusted(0, 0, 0, -height() / 2), Qt::AlignBottom, text()); p.setPen(wash(180)); p.drawText(r.adjusted(0, height() / 2 + 1, 0, 0), Qt::AlignTop, fontMetrics().elidedText(about, Qt::ElideRight, r.width())); p.drawPixmap(width() - 30, (height() - 16) / 2, glyph("rw_add", fore(), 16)); }
};
struct Gadgets : QWidget {
    QVBoxLayout *v = new QVBoxLayout(this); Small *add = new Small(nullptr, TR("Dodaj")); QWidget *pick = nullptr; QLabel *none = new QLabel(TR("Nie ma jeszcze żadnych gadżetów."));
    static QStringList list() { QStringList l = cfg().value("sidepanel/gadgets").toStringList(); l.removeAll(QString()); return l; }
    Gadgets() {
        v->setContentsMargins(0, 0, 0, 0); v->setSpacing(8); auto h = new QHBoxLayout; auto t = new QLabel(TR("Gadżety")); t->setFont(metro(19, true)); h->addWidget(t, 1); h->addWidget(add); v->addLayout(h); v->addWidget(none); auto p = none->palette(); p.setColor(QPalette::WindowText, wash(150)); none->setPalette(p);
        for (auto &id : list()) put(id); connect(add, &Button::clicked, this, [this] { choose(!pick); }); look();
    }
    void look() { auto l = list(); int left = 0; for (auto &k : gadgetKinds()) left += !l.contains(k.id); none->setVisible(l.isEmpty() && !pick); add->setVisible(left || pick); add->setText(pick ? TR("Anuluj") : TR("Dodaj")); add->updateGeometry(); add->update(); }
    void store(const QStringList &l) { cfg().setValue("sidepanel/gadgets", l); cfg().sync(); }
    void put(const QString &id) {
        for (auto &k : gadgetKinds()) if (id == k.id) {
            auto c = new Plate; auto b = new QVBoxLayout(c); b->setContentsMargins(12, 6, 12, 12); b->setSpacing(6); auto h = new QHBoxLayout; auto n = new QLabel(k.name); auto p = n->palette(); p.setColor(QPalette::WindowText, wash(170)); n->setPalette(p); h->addWidget(n, 1); auto x = new Small("rw_dismiss", TR("Usuń gadżet"), 24); h->addWidget(x); b->addLayout(h); b->addWidget(k.make()); v->addWidget(c);
            connect(x, &Button::clicked, this, [this, c, id] { auto l = list(); l.removeAll(id); store(l); c->hide(); c->deleteLater(); if (pick) { choose(false); choose(true); } look(); });
        }
    }
    void choose(bool on) {   // lista w panelu zamiast osobnego okna
        if (pick) { pick->hide(); pick->deleteLater(); pick = nullptr; }
        if (on) { pick = new QWidget; auto b = new QVBoxLayout(pick); b->setContentsMargins(0, 0, 0, 0); b->setSpacing(4); auto l = list();
            for (auto &k : gadgetKinds()) if (!l.contains(k.id)) { auto c = new Choice(k); b->addWidget(c); connect(c, &Button::clicked, this, [this, id = QString(k.id)] { auto l = list(); if (!l.contains(id)) { l << id; store(l); put(id); } choose(false); if (reveal) QTimer::singleShot(50, this, [this] { reveal(v->itemAt(v->count() - 1)->widget()); }); }); }
            v->insertWidget(1, pick); if (reveal) QTimer::singleShot(50, this, [this] { if (pick) reveal(pick); }); }
        look();
    }
    std::function<void(QWidget *)> reveal;   // przewiń, żeby było widać
};

struct Quick : QWidget {
    std::function<void(std::function<void()>)> leave;   // zamknij panel, potem zrób
    Tile *net = new Tile("wifi_1", TR("Sieć")), *bt = new Tile("bluetooth", "Bluetooth"), *dnd = new Tile("alert_snooze", TR("Nie przeszkadzać")), *dark = new Tile("rw_dark", TR("Ciemne programy"));
    Small *mute = new Small("speaker_2", TR("Wycisz")); QSlider *vol = new Slider, *bri = new Slider; QWidget *volRow, *briRow; QTimer poll; bool wifi = false, radio = false, muted = false, busy = false;
    QWidget *row(QWidget *a, QSlider *s, const QString &name) {
        auto w = new QWidget; auto h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(8); h->addWidget(a); h->addWidget(s, 1); auto l = new QLabel; l->setFixedWidth(38); l->setAlignment(Qt::AlignRight | Qt::AlignVCenter); h->addWidget(l);
        s->setRange(0, 100); s->setAccessibleName(name); s->setToolTip(name); connect(s, &QSlider::valueChanged, l, [l](int v) { l->setText(QString("%1%").arg(v)); }); l->setText("0%"); return w;
    }
    Quick() {
        auto o = new QVBoxLayout(this); o->setContentsMargins(0, 0, 0, 0); o->setSpacing(0); auto area = new QScrollArea; area->setWidgetResizable(true); area->setFrameShape(QFrame::NoFrame); area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); area->setFocusPolicy(Qt::NoFocus); area->viewport()->setAutoFillBackground(false); o->addWidget(area, 1);
        auto in = new QWidget; auto v = new QVBoxLayout(in); v->setContentsMargins(20, 8, 20, 8); v->setSpacing(8); thinBars(area); auto g = new QGridLayout; g->setSpacing(4); for (int c : {0, 1, 2}) g->setColumnStretch(c, 1); v->addLayout(g);
        Tile *shot = new Tile("rw_camera", TR("Zrzut ekranu")), *lock = new Tile("rw_lock", TR("Zablokuj")), *off = new Tile("rw_power", TR("Zamknij system"));
        int n = 0; for (auto t : {net, bt, dnd, dark, shot, lock, off}) if (t != bt || btState() >= 0) { g->addWidget(t, n / 3, n % 3); n++; }
        if (btState() < 0) { bt->setParent(this); bt->hide(); }
        auto sun = new QLabel; sun->setPixmap(glyph("brightness_high", fore())); sun->setFixedSize(32, 32); sun->setAlignment(Qt::AlignCenter);
        v->addSpacing(8); v->addWidget(volRow = row(mute, vol, TR("Głośność"))); v->addWidget(briRow = row(sun, bri, TR("Jasność ekranu"))); bri->setMinimum(5); briRow->setVisible(brightnessPct() >= 0); volRow->setEnabled(false);
        v->addSpacing(10); auto gad = new Gadgets; v->addWidget(gad); v->addStretch(); area->setWidget(in); in->setAutoFillBackground(false); gad->reveal = [area](QWidget *w) { area->ensureWidgetVisible(w, 0, 8); };
        auto all = new Small(nullptr, TR("Zmień ustawienia komputera")); all->link = true; all->setCursor(Qt::PointingHandCursor); auto foot = new QHBoxLayout; foot->setContentsMargins(20, 10, 20, 20); foot->addWidget(all); foot->addStretch(); o->addLayout(foot);
        connect(net, &Button::clicked, this, [this] { if (wifi) { QProcess::startDetached("nmcli", {"radio", "wifi", radio ? "off" : "on"}); QTimer::singleShot(700, this, [this] { refresh(); }); } else leave([] { launch("nm-connection-editor"); }); });
        connect(bt, &Button::clicked, this, [] { btPower(btState() != 1); }); btWatch(this, [this] { refresh(); });
        connect(dnd, &Button::clicked, this, [this] { flip("notify/dnd"); if (cfg().value("notify/dnd").toBool()) notifyHide(); }); connect(dark, &Button::clicked, this, [this] { flip("apps/dark"); applyAppScheme(); });
        connect(shot, &Button::clicked, this, [this] { leave([] { launch("rosway screenshot"); }); }); connect(lock, &Button::clicked, this, [this] { leave([] { launch("rosway lock"); }); });
        connect(off, &Button::clicked, this, [this] { leave([] { launch("rosway shutdown"); }); }); connect(all, &Button::clicked, this, [this] { leave([] { launch("control"); }); });
        connect(vol, &QSlider::valueChanged, this, [this](int x) { if (!busy) QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(x) + "%"}); });
        connect(bri, &QSlider::valueChanged, this, [this](int x) { if (!busy) QProcess::startDetached("brightnessctl", {"-q", "set", QString::number(x) + "%"}); });
        connect(mute, &Button::clicked, this, [this] { QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", muted ? "0" : "1"}); QTimer::singleShot(150, this, [this] { refresh(); }); });
        connect(&poll, &QTimer::timeout, this, [this] { refresh(); }); poll.start(3000); refresh();
    }
    void flip(const char *k) { cfg().setValue(k, !cfg().value(k, false).toBool()); cfg().sync(); refresh(); }
    static QString onOff(bool b) { return b ? TR("Włączone") : TR("Wyłączone"); }
    void refresh() {
        bool d = cfg().value("notify/dnd", false).toBool(), k = cfg().value("apps/dark", false).toBool(); dnd->set(d, onOff(d)); dark->set(k, onOff(k));
        QString w; int b = btState(&w); if (b >= 0) bt->set(b, b && !w.isEmpty() ? w : onOff(b), b && !w.isEmpty());
        if (int x = brightnessPct(); x >= 0 && !bri->isSliderDown()) { busy = true; bri->setValue(x); busy = false; }
        ask(this, "wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"}, [this](const QString &o) {
            auto f = o.split(' ', Qt::SkipEmptyParts); bool ok = f.value(0) == "Volume:"; volRow->setEnabled(ok); if (!ok) return;
            muted = o.contains("MUTED"); mute->ic = muted ? "speaker_mute" : "speaker_2"; mute->update(); if (!vol->isSliderDown()) { busy = true; vol->setValue(qRound(f.value(1).toDouble() * 100)); busy = false; }
        });
        ask(this, "nmcli", {"-t", "-f", "WIFI", "general"}, [this](const QString &r) {
            radio = r.trimmed() == "enabled";
            ask(this, "nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "device"}, [this](const QString &o) {
                QString air, wire; wifi = false;
                for (auto &l : o.split('\n', Qt::SkipEmptyParts)) { QString t = l.section(':', 0, 0), st = l.section(':', 1, 1), c = l.section(':', 2).replace("\\:", ":"); if (t == "wifi") wifi = true; if (!st.startsWith("connected")) continue; if (t == "wifi") air = c; if (t == "ethernet") wire = c.startsWith("netplan-") ? TR("Przewodowa") : c;   // nazwa nadana przez Ubuntu nic nie mówi
                     }
                net->ic = wifi ? radio ? "wifi_1" : "wifi_off" : wire.isEmpty() ? "plug_disconnected" : "desktop"; net->setText(wifi ? "Wi-Fi" : TR("Sieć")); net->update();
                net->set(wifi ? radio : !wire.isEmpty(), wifi ? !radio ? onOff(false) : air.isEmpty() ? TR("Brak połączenia") : air : wire.isEmpty() ? TR("Brak połączenia") : wire, !wifi || radio);
            });
        });
    }
};

struct Card : QWidget {
    Card(const NoteInfo &n) {
        auto h = new QHBoxLayout(this); h->setContentsMargins(12, 10, 8, 10); h->setSpacing(10); auto ic = new QLabel; ic->setPixmap(n.icon.isNull() ? glyph("alert", fore()) : n.icon.pixmap(24, 24)); ic->setFixedSize(24, 24); ic->setAlignment(Qt::AlignCenter); h->addWidget(ic, 0, Qt::AlignTop);
        auto v = new QVBoxLayout; v->setSpacing(3); h->addLayout(v, 1); auto label = [&](const QString &s, bool bold, int a) { auto l = new QLabel(s); l->setTextFormat(Qt::PlainText); l->setWordWrap(true); l->setMinimumWidth(0); l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); QFont f = font(); f.setBold(bold); l->setFont(f); auto p = l->palette(); p.setColor(QPalette::WindowText, wash(a)); l->setPalette(p); v->addWidget(l); };
        label(n.title, true, 255); if (!n.body.isEmpty()) label(n.body, false, 210); label(n.time.date() == QDate::currentDate() ? n.time.toString("HH:mm") : QLocale().toString(n.time, QLocale::ShortFormat), false, 140);
        auto x = new Small("rw_dismiss", TR("Usuń"), 24); h->addWidget(x, 0, Qt::AlignTop); connect(x, &Button::clicked, this, [id = n.id] { QTimer::singleShot(0, qApp, [id] { notifyForget(id); }); });
    }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(wash(22)); p.drawRect(rect()); }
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
    QWidget *body; QVariantAnimation anim; double open = 0; bool closing = false;
    SidePanel(QScreen *s) {
        setAttribute(Qt::WA_DeleteOnClose); resize(s->size());
        auto l = layer(this, s, LW::LayerOverlay, "side-panel", LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
        body = new QWidget(this); { QPalette p(fore(), back()); for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(r, fore()); body->setPalette(p); } body->setGeometry(width(), 0, kWidth, height()); fill();
        anim.setDuration(220); anim.setEasingCurve(QEasingCurve::OutCubic);
        connect(&anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { move_(v.toDouble()); });
        connect(&anim, &QVariantAnimation::finished, this, [this] { if (closing) close(); });
        setFocusPolicy(Qt::StrongFocus); show(); setFocus(); slide(1);
    }
    ~SidePanel() override { notifyWatch({}); }
    void fill() {
        body->setFont(metro(13)); auto v = new QVBoxLayout(body); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0); auto h = new QHBoxLayout; h->setContentsMargins(20, 18, 8, 8); h->setSpacing(16); v->addLayout(h); auto st = new QStackedWidget; v->addWidget(st, 1);
        auto q = new Quick; auto n = new Notes; st->addWidget(q); st->addWidget(n); Tab *a = new Tab(TR("Szybkie ustawienia")), *b = new Tab(TR("Powiadomienia")); h->addWidget(a); h->addWidget(b); h->addStretch();
        auto sel = [st](int i) { g_tab = i; st->setCurrentIndex(i); if (i) notifyHide(); }; connect(a, &Button::clicked, this, [sel] { sel(0); }); connect(b, &Button::clicked, this, [sel] { sel(1); });
        auto upd = [n, b] { n->reload(); b->count = notifyHistory().size(); b->updateGeometry(); b->update(); }; upd(); notifyWatch(upd); (g_tab ? b : a)->setChecked(true); sel(g_tab);
        q->leave = [this](std::function<void()> f) { after = f; dismiss(); };
    }
    std::function<void()> after;   // po schowaniu panelu (zrzut ekranu ma go nie obejmować)
    void closeEvent(QCloseEvent *) override { if (after) QTimer::singleShot(120, qApp, after); }
    QRect strip() const { int w = qMin(kWidth, width()); return {width() - qRound(w * open), 0, w, height()}; }
    void move_(double v) { auto a = strip(); open = v; body->setGeometry(strip()); update((a | strip()).adjusted(-1, 0, 0, 0)); }
    void slide(double to) { if (!animationsOn()) { move_(to); if (closing) close(); return; } anim.stop(); anim.setStartValue(open); anim.setEndValue(to); anim.start(); }
    void dismiss() { if (!closing) { closing = true; slide(0); } }
    void resizeEvent(QResizeEvent *) override { body->setGeometry(strip()); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); auto r = strip(); p.fillRect(r, back());
    }
    void mousePressEvent(QMouseEvent *e) override { if (!strip().contains(e->pos())) dismiss(); }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) dismiss(); }
};
QPointer<SidePanel> g_panel;

struct Hint : QWidget {
    QVariantAnimation fade; QTimer hide_; double a = 0; bool over = false; QScreen *scr; QWidget *corner = nullptr;
    Hint(QScreen *s) : scr(s) {
        setFixedSize(kHint, kHint); auto l = layer(this, s, LW::LayerTop, "side-panel-hint", LW::Anchors(LW::AnchorTop | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);   // sam kąt, także nad paskiem zadań
        hide_.setSingleShot(true); hide_.setInterval(350); connect(&hide_, &QTimer::timeout, this, [this] { if (corner->underMouse()) hide_.start(); else hide(); });   // zasłania przycisk „Zamknij” zmaksymalizowanego okna, więc znika zaraz po zjechaniu
        fade.setDuration(140); connect(&fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { a = v.toDouble(); update(); });
    }
    void pop() { over = false; hide_.start(); if (isVisible()) return; a = animationsOn() ? 0 : 1; show(); if (animationsOn()) { fade.setStartValue(0.0); fade.setEndValue(1.0); fade.start(); } }
    void enterEvent(QEnterEvent *) override { over = true; hide_.stop(); update(); }
    void leaveEvent(QEvent *) override { over = false; hide_.start(); update(); }
    void activate() { hide_.stop(); over = false; hide(); if (!g_panel) g_panel = new SidePanel(scr); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) activate(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setOpacity(a); p.fillRect(rect(), over ? onBack() : back());
        p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(fore(), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); QPointF m = QRectF(rect()).center(); p.drawPolyline(QPolygonF{m + QPointF(4, -9), m + QPointF(-5, 0), m + QPointF(4, 9)});
    }
};

// warstwa Top: pod oknami na pełnym ekranie (gry, filmy), więc róg tam nie przeszkadza
struct Corner : QWidget {
    Hint hint; QTimer dwell;
    Corner(QScreen *s) : hint(s) {
        hint.corner = this; setFixedSize(kCorner, kCorner); auto l = layer(this, s, LW::LayerTop, "side-panel-corner", LW::Anchors(LW::AnchorTop | LW::AnchorRight));
        l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        dwell.setSingleShot(true); dwell.setInterval(120); connect(&dwell, &QTimer::timeout, this, [this] { if (!g_panel) hint.pop(); }); show();
    }
    void enterEvent(QEnterEvent *) override { dwell.start(); }
    void leaveEvent(QEvent *) override { dwell.stop(); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton && hint.isVisible()) hint.activate(); }   // kliknięcie bez ruszenia wskaźnika po pokazaniu kwadratu
};
QHash<QScreen *, Corner *> g_corners;
}

void applySidePanel() {
    static bool once = false;
    if (!once) {
        once = true; QObject::connect(qApp, &QGuiApplication::screenAdded, qApp, [] { applySidePanel(); });
        QObject::connect(qApp, &QGuiApplication::screenRemoved, qApp, [](QScreen *s) { delete g_corners.take(s); if (g_panel && g_panel->screen() == s) delete g_panel; });
    }
    if (!cfg().value("sidepanel/enabled", true).toBool()) { qDeleteAll(g_corners); g_corners.clear(); return; }
    for (auto s : qApp->screens()) if (!g_corners.contains(s) && !s->name().isEmpty()) g_corners[s] = new Corner(s);
}
