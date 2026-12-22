// Nocne światło (filtr światła niebieskiego): powłoka ustawia krzywe gammy wszystkich monitorów
// przez wlr-gamma-control-unstable-v1, tak jak wlsunset/gammastep, ale bez osobnego programu.
// Tryby (shell.conf [nightlight] mode): 0 wyłączone, 1 zawsze, 2 w godzinach from–to, 3 od zachodu do wschodu słońca
// (położenie z [nightlight] lat/lon albo ze strefy czasowej). Na granicach przejście trwa 30 minut.
#include "ros.h"
#include <QSocketNotifier>
#include <QTimeZone>
#include <cmath>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "wlr-gamma-control-unstable-v1-client-protocol.h"
using namespace ros;

// ------------------------------------------------------------------ obliczenia (wspólne z oknem ustawień)
// barwa ciała doskonale czarnego (przybliżenie Tannera Hellanda), znormalizowana do 6500 K = biel
QColor nightTint(int kelvin) {
    auto raw = [](double k, double &r, double &g, double &b) {
        double t = k / 100.0;
        r = t <= 66 ? 1 : 1.292936186 * std::pow(t - 60, -0.1332047592);
        g = t <= 66 ? 0.3900815788 * std::log(t) - 0.6318414438 : 1.129890861 * std::pow(t - 60, -0.0755148492);
        b = t >= 66 ? 1 : t <= 19 ? 0 : 0.5432067891 * std::log(t - 10) - 1.19625409;
    };
    double r, g, b, r0, g0, b0; raw(qBound(1000, kelvin, 6500), r, g, b); raw(6500, r0, g0, b0);
    return QColor::fromRgbF(qBound(0.0, r / r0, 1.0), qBound(0.0, g / g0, 1.0), qBound(0.0, b / b0, 1.0));
}
// położenie domyślne: współrzędne strefy czasowej z zone1970.tab (np. Europe/Warsaw → 52.25, 21.0)
QPointF nightDefaultPlace() {
    QFile f("/usr/share/zoneinfo/zone1970.tab"); QString tz = QTimeZone::systemTimeZoneId();
    if (f.open(QIODevice::ReadOnly)) for (auto l : QString(f.readAll()).split('\n')) {
        auto c = l.split('\t'); if (c.size() < 3 || c[2] != tz) continue;
        QRegularExpressionMatch m = QRegularExpression("^([+-])(\\d{2})(\\d{2})(\\d{2})?([+-])(\\d{3})(\\d{2})(\\d{2})?$").match(c[1]); if (!m.hasMatch()) break;
        double la = m.captured(2).toInt() + m.captured(3).toInt() / 60.0, lo = m.captured(6).toInt() + m.captured(7).toInt() / 60.0;
        return {m.captured(1) == "-" ? -la : la, m.captured(5) == "-" ? -lo : lo};
    }
    return {52.23, 21.01};
}
// wschód / zachód słońca (algorytm z Almanac for Computers, NOAA), w minutach od północy czasu lokalnego; -1: brak
static int sunEvent(const QDate &d, double lat, double lon, bool rise) {
    const double R = M_PI / 180; int N = d.dayOfYear(); double lh = lon / 15, t = N + ((rise ? 6 : 18) - lh) / 24;
    double M = 0.9856 * t - 3.289, L = std::fmod(M + 1.916 * std::sin(M * R) + 0.020 * std::sin(2 * M * R) + 282.634 + 720, 360);
    double RA = std::fmod(std::atan(0.91764 * std::tan(L * R)) / R + 720, 360); RA += std::floor(L / 90) * 90 - std::floor(RA / 90) * 90; RA /= 15;
    double sd = 0.39782 * std::sin(L * R), cd = std::cos(std::asin(sd));
    double ch = (std::cos(90.833 * R) - sd * std::sin(lat * R)) / (cd * std::cos(lat * R)); if (ch > 1 || ch < -1) return -1;
    double H = (rise ? 360 - std::acos(ch) / R : std::acos(ch) / R) / 15, T = H + RA - 0.06571 * t - 6.622;
    double ut = std::fmod(T - lh + 48, 24); int off = QDateTime(d, QTime(12, 0)).offsetFromUtc() / 60;
    return (int(std::lround(ut * 60)) + off + 1440) % 1440;
}
// początek i koniec nocy (minuty) dla trybu 2/3
bool nightWindow(const QDate &d, int &from, int &to) {
    int mode = cfg().value("nightlight/mode", 0).toInt();
    if (mode == 2) { from = QTime::fromString(cfg().value("nightlight/from", "21:00").toString(), "HH:mm").msecsSinceStartOfDay() / 60000; to = QTime::fromString(cfg().value("nightlight/to", "07:00").toString(), "HH:mm").msecsSinceStartOfDay() / 60000; return true; }
    if (mode == 3) {
        QPointF p = nightDefaultPlace(); double la = cfg().value("nightlight/lat", p.x()).toDouble(), lo = cfg().value("nightlight/lon", p.y()).toDouble();
        from = sunEvent(d, la, lo, false); to = sunEvent(d, la, lo, true);
        if (from < 0 || to < 0) { from = 21 * 60; to = 7 * 60; }   // dzień / noc polarna
        return true;
    }
    return false;
}
// docelowa temperatura teraz (6500 = bez filtra)
int nightTarget(const QDateTime &now) {
    int mode = cfg().value("nightlight/mode", 0).toInt(), k = qBound(1900, cfg().value("nightlight/temp", 4000).toInt(), 6500);
    if (mode == 1) return k; int from, to; if (!nightWindow(now.date(), from, to)) return 6500;
    const int F = 30; int m = now.time().msecsSinceStartOfDay() / 60000;
    auto dist = [](int a, int b) { return (b - a + 1440) % 1440; };     // minuty od a do b
    int len = dist(from, to), in = dist(from, m);                         // długość nocy, minuty od jej początku
    double f = in < len ? qMin(1.0, qMin(double(in), double(len - in)) / F) : 0;   // 30 min narastania i wygasania
    return int(std::lround(6500 - f * (6500 - k)));
}

// ------------------------------------------------------------------ klient Wayland
namespace {
struct Out { uint32_t name = 0; wl_output *o = nullptr; zwlr_gamma_control_v1 *g = nullptr; uint32_t size = 0; bool failed = false; };
class Night : public QObject {
public:
    wl_display *d = nullptr; wl_registry *reg = nullptr; zwlr_gamma_control_manager_v1 *mgr = nullptr; QList<Out *> outs;
    QTimer tick, anim; int cur = 6500, from = 6500, to = 6500, step = 0;
    static Night &get() { static Night *n = new Night; return *n; }
    Night() {
        d = wl_display_connect(nullptr); if (!d) return;
        static const wl_registry_listener rl = {
            [](void *p, wl_registry *r, uint32_t n, const char *i, uint32_t v) { static_cast<Night *>(p)->global(r, n, i, v); },
            [](void *p, wl_registry *, uint32_t n) { static_cast<Night *>(p)->remove(n); } };
        reg = wl_display_get_registry(d); wl_registry_add_listener(reg, &rl, this); wl_display_roundtrip(d);
        auto sn = new QSocketNotifier(wl_display_get_fd(d), QSocketNotifier::Read, this);
        connect(sn, &QSocketNotifier::activated, this, [this] { if (wl_display_dispatch(d) < 0) qWarning("rosway: nocne światło: utracono połączenie z labwc"); });
        auto disp = QAbstractEventDispatcher::instance(); connect(disp, &QAbstractEventDispatcher::aboutToBlock, this, [this] { wl_display_flush(d); });
        tick.setInterval(60000); connect(&tick, &QTimer::timeout, this, [this] { update(false); }); tick.start();
        anim.setInterval(30); connect(&anim, &QTimer::timeout, this, [this] { step++; double t = qMin(1.0, step / 30.0); set(int(std::lround(from + (to - from) * (1 - std::pow(1 - t, 3))))); if (t >= 1) anim.stop(); });
    }
    void global(wl_registry *r, uint32_t n, const char *i, uint32_t) {
        if (!strcmp(i, zwlr_gamma_control_manager_v1_interface.name)) mgr = static_cast<zwlr_gamma_control_manager_v1 *>(wl_registry_bind(r, n, &zwlr_gamma_control_manager_v1_interface, 1));
        else if (!strcmp(i, wl_output_interface.name)) { auto o = new Out; o->name = n; o->o = static_cast<wl_output *>(wl_registry_bind(r, n, &wl_output_interface, 1)); outs << o; if (mgr && cur != 6500) QTimer::singleShot(0, this, [this, c = cur] { cur = 6500; set(c); }); }
    }
    void remove(uint32_t n) { for (int k = 0; k < outs.size(); k++) if (outs[k]->name == n) { auto o = outs.takeAt(k); if (o->g) zwlr_gamma_control_v1_destroy(o->g); wl_output_release(o->o); delete o; return; } }
    void control(Out *o) {
        static const zwlr_gamma_control_v1_listener gl = {
            [](void *p, zwlr_gamma_control_v1 *, uint32_t size) { auto o = static_cast<Out *>(p); o->size = size; Night::get().apply(o); },
            [](void *p, zwlr_gamma_control_v1 *) { auto o = static_cast<Out *>(p); o->failed = true; qWarning("rosway: nocne światło: monitor nie pozwala zmienić gammy (inny program już ją ustawia?)"); } };
        o->g = zwlr_gamma_control_manager_v1_get_gamma_control(mgr, o->o); zwlr_gamma_control_v1_add_listener(o->g, &gl, o);
    }
    void apply(Out *o) {
        if (!o->g || o->failed || !o->size) return;
        QColor c = nightTint(cur); double m[3] = {c.redF(), c.greenF(), c.blueF()};
        size_t bytes = size_t(o->size) * 3 * sizeof(uint16_t); int fd = memfd_create("rosway-gamma", MFD_CLOEXEC); if (fd < 0) return;
        if (ftruncate(fd, off_t(bytes)) == 0) if (void *p = mmap(nullptr, bytes, PROT_WRITE, MAP_SHARED, fd, 0); p != MAP_FAILED) {
            auto r = static_cast<uint16_t *>(p);
            for (int ch = 0; ch < 3; ch++) for (uint32_t i = 0; i < o->size; i++) r[ch * o->size + i] = uint16_t(std::lround(65535.0 * i / (o->size - 1) * m[ch]));
            munmap(p, bytes); zwlr_gamma_control_v1_set_gamma(o->g, fd);
        }
        close(fd); wl_display_flush(d);
    }
    void set(int k) {
        if (!mgr || k == cur) return; cur = k;
        for (auto o : outs) {
            if (k >= 6500) { if (o->g) { zwlr_gamma_control_v1_destroy(o->g); o->g = nullptr; o->size = 0; o->failed = false; } continue; }   // labwc przywraca gammę monitora
            if (!o->g) control(o); else apply(o);
        }
        wl_display_flush(d);
    }
    void update(bool smooth) {
        int t = nightTarget(QDateTime::currentDateTime());
        if (!smooth || !animationsOn() || std::abs(t - cur) < 50) { anim.stop(); set(t); return; }
        from = cur; to = t; step = 0; anim.start();
    }
};
}

void applyNightLight() { Night::get().update(true); }

// ------------------------------------------------------------------ karta „Nocne światło” we Właściwościach ekranu
void nightLightToggle() {
    int m = cfg().value("nightlight/mode", 0).toInt();
    if (m) cfg().setValue("nightlight/last", m);
    cfg().setValue("nightlight/mode", m ? 0 : qBound(1, cfg().value("nightlight/last", 1).toInt(), 3)); cfg().sync();
}
void nightLightTab(QTabWidget *tabs, QSize size, std::function<void()> &save) {
    auto w = new QWidget; w->setFixedSize(size); tabs->addTab(w, TR("Nocne światło"));
    auto v = new QVBoxLayout(w); v->setContentsMargins(9, 9, 9, 9);
    auto info = new QLabel(TR("Nocne światło ociepla barwy ekranu (mniej światła niebieskiego), co wieczorem jest łagodniejsze dla oczu i snu.")); info->setWordWrap(true); v->addWidget(info);
    auto g = new QGroupBox(TR("Kiedy włączać")); auto gl = new QGridLayout(g); v->addWidget(g);
    auto r0 = new QRadioButton(TR("&Wyłączone")), r1 = new QRadioButton(TR("&Zawsze włączone")), r2 = new QRadioButton(TR("&Od godziny:")), r3 = new QRadioButton(TR("Od &zachodu do wschodu słońca"));
    auto fromE = new QTimeEdit(QTime::fromString(cfg().value("nightlight/from", "21:00").toString(), "HH:mm")), toE = new QTimeEdit(QTime::fromString(cfg().value("nightlight/to", "07:00").toString(), "HH:mm"));
    fromE->setDisplayFormat("HH:mm"); toE->setDisplayFormat("HH:mm");
    gl->addWidget(r0, 0, 0, 1, 4); gl->addWidget(r1, 1, 0, 1, 4); gl->addWidget(r2, 2, 0); gl->addWidget(fromE, 2, 1); gl->addWidget(new QLabel(TR("do:")), 2, 2); gl->addWidget(toE, 2, 3);
    gl->addWidget(r3, 3, 0, 1, 4); auto sun = new QLabel; sun->setIndent(20); gl->addWidget(sun, 4, 0, 1, 4);
    QPointF place = nightDefaultPlace();
    auto lat = new QDoubleSpinBox, lon = new QDoubleSpinBox; lat->setRange(-90, 90); lon->setRange(-180, 180); lat->setDecimals(2); lon->setDecimals(2);
    lat->setValue(cfg().value("nightlight/lat", place.x()).toDouble()); lon->setValue(cfg().value("nightlight/lon", place.y()).toDouble());
    auto pl = new QHBoxLayout; pl->addSpacing(20); pl->addWidget(new QLabel(TR("Szerokość:"))); pl->addWidget(lat); pl->addWidget(new QLabel(TR("Długość:"))); pl->addWidget(lon); pl->addStretch(); gl->addLayout(pl, 5, 0, 1, 4);
    gl->setColumnStretch(4, 1);
    QList<QRadioButton *> rs{r0, r1, r2, r3}; rs.value(qBound(0, cfg().value("nightlight/mode", 0).toInt(), 3))->setChecked(true);
    auto tg = new QGroupBox(TR("Barwa")); auto tl = new QGridLayout(tg); v->addWidget(tg);
    auto sl = new QSlider(Qt::Horizontal); sl->setRange(1900, 6000); sl->setSingleStep(100); sl->setPageStep(500); sl->setTickInterval(500); sl->setTickPosition(QSlider::TicksBelow);
    sl->setValue(qBound(1900, cfg().value("nightlight/temp", 4000).toInt(), 6000)); sl->setInvertedAppearance(true);
    auto kl = new QLabel, prev = new QLabel; prev->setFixedSize(48, 32); prev->setFrameShape(QFrame::Panel); prev->setFrameShadow(QFrame::Sunken); prev->setAutoFillBackground(true);
    tl->addWidget(new QLabel(TR("Chłodniej")), 0, 0); tl->addWidget(sl, 0, 1); tl->addWidget(new QLabel(TR("Cieplej")), 0, 2); tl->addWidget(prev, 0, 3, 2, 1); tl->addWidget(kl, 1, 1, Qt::AlignHCenter);
    v->addStretch();
    auto sync = [=] {
        fromE->setEnabled(r2->isChecked()); toE->setEnabled(r2->isChecked()); lat->setEnabled(r3->isChecked()); lon->setEnabled(r3->isChecked()); sl->setEnabled(!r0->isChecked());
        kl->setText(QString("%1 K").arg(sl->value())); QPalette p = prev->palette(); p.setColor(QPalette::Window, nightTint(sl->value())); prev->setPalette(p);
        // dzisiejsze godziny dla podanego położenia
        QVariant ml = cfg().value("nightlight/mode"), la = cfg().value("nightlight/lat"), lo = cfg().value("nightlight/lon");
        cfg().setValue("nightlight/mode", 3); cfg().setValue("nightlight/lat", lat->value()); cfg().setValue("nightlight/lon", lon->value());
        int f, t; nightWindow(QDate::currentDate(), f, t);
        auto put = [](const char *k, const QVariant &x) { if (x.isValid()) cfg().setValue(k, x); else cfg().remove(k); };
        put("nightlight/mode", ml); put("nightlight/lat", la); put("nightlight/lon", lo);
        sun->setText(TR("Dziś: od %1 do %2").arg(QTime(0, 0).addSecs(f * 60).toString("HH:mm"), QTime(0, 0).addSecs(t * 60).toString("HH:mm")));
    };
    for (auto r : rs) QObject::connect(r, &QRadioButton::toggled, w, sync);
    QObject::connect(sl, &QSlider::valueChanged, w, sync); QObject::connect(lat, &QDoubleSpinBox::valueChanged, w, sync); QObject::connect(lon, &QDoubleSpinBox::valueChanged, w, sync);
    sync();
    save = [=] {
        int m = 0; for (int k = 0; k < 4; k++) if (rs[k]->isChecked()) m = k;
        if (m) cfg().setValue("nightlight/last", m);
        cfg().setValue("nightlight/mode", m); cfg().setValue("nightlight/temp", sl->value());
        cfg().setValue("nightlight/from", fromE->time().toString("HH:mm")); cfg().setValue("nightlight/to", toE->time().toString("HH:mm"));
        if (std::abs(lat->value() - place.x()) > 0.005 || std::abs(lon->value() - place.y()) > 0.005) { cfg().setValue("nightlight/lat", lat->value()); cfg().setValue("nightlight/lon", lon->value()); }
        else { cfg().remove("nightlight/lat"); cfg().remove("nightlight/lon"); }
        cfg().sync();
    };
}
