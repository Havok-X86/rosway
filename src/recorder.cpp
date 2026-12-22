// Nagrywanie ekranu: cały ekran albo zaznaczony obszar, z dźwiękiem systemu i mikrofonem, do pliku MP4.
// rosway record [--full [--screen=NAZWA] | --region]; „--full” i „--region” w trakcie nagrywania kończą je.
// Obraz: ext-image-copy-capture-v1 (osobne połączenie z kompozytorem we własnym wątku), kodowanie: GStreamer ładowany w locie, jak w wallvideo.cpp.
#include "ros.h"
#include <LayerShellQt/Window>
#include <QLibrary>
#include <QSystemTrayIcon>
#include <atomic>
#include <csignal>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "ext-image-capture-source-v1-client-protocol.h"
#include "ext-image-copy-capture-v1-client-protocol.h"
using namespace ros;
using LW = LayerShellQt::Window;

// ---- stan dla powłoki (kafelek w szybkich ustawieniach): „pid czas” w katalogu sesji
static QString stateFile() { return qEnvironmentVariable("XDG_RUNTIME_DIR") + "/rosway-record"; }
static qint64 readState(qint64 *since) {
    QFile f(stateFile()); if (!f.open(QIODevice::ReadOnly)) return 0; auto l = f.readAll().trimmed().split(' '); const qint64 pid = l.value(0).toLongLong(); if (pid <= 1) return 0;
    QFile c(QString("/proc/%1/cmdline").arg(pid)); if (!c.open(QIODevice::ReadOnly)) return 0; const auto a = c.readAll().split('\0'); if (!a.value(0).endsWith("rosway") || a.value(1) != "record") return 0;   // numer mógł przejąć inny program
    if (since) *since = l.value(1).toLongLong(); return pid;
}
qint64 recordingSince() { qint64 s = 0; return readState(&s) ? s : 0; }
bool stopRecording() { const qint64 p = readState(nullptr); return p && !kill(pid_t(p), SIGUSR1); }
QString recordingTime(qint64 since) { const qint64 s = qMax<qint64>(0, QDateTime::currentMSecsSinceEpoch() - since) / 1000; return s >= 3600 ? QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) : QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')); }

namespace {
std::atomic<int> g_signal{0};   // SIGUSR1: koniec nagrania; SIGTERM: koniec i wyjście

using P = void *;
struct Gst {
    QLibrary core{"gstreamer-1.0", 0}, app{"gstapp-1.0", 0}, obj{"gobject-2.0", 0}; bool ok = false;
    bool (*init_check)(int *, char ***, P *); P (*parse_launch)(const char *, P *); P (*by_name)(P, const char *); int (*set_state)(P, int); P (*get_bus)(P); P (*pop)(P, quint64, int); void (*unref)(P); void (*obj_unref)(P);
    P (*find)(const char *); int (*send)(P, P); P (*eos)(); P (*alloc)(P, size_t, P); size_t (*fill)(P, size_t, const void *, size_t); int (*push)(P, P);
    template <class F> void get(QLibrary &l, F &f, const char *n) { f = reinterpret_cast<F>(l.resolve(n)); if (!f) { ok = false; qWarning("rosway record: brak %s", n); } }
    Gst() {
        if (!core.load() || !app.load() || !obj.load()) return; ok = true;
        get(core, init_check, "gst_init_check"); get(core, parse_launch, "gst_parse_launch"); get(core, by_name, "gst_bin_get_by_name"); get(core, set_state, "gst_element_set_state"); get(core, get_bus, "gst_element_get_bus"); get(core, pop, "gst_bus_timed_pop_filtered"); get(core, unref, "gst_mini_object_unref"); get(core, obj_unref, "gst_object_unref");
        get(core, find, "gst_element_factory_find"); get(core, send, "gst_element_send_event"); get(core, eos, "gst_event_new_eos"); get(core, alloc, "gst_buffer_new_allocate"); get(core, fill, "gst_buffer_fill"); get(app, push, "gst_app_src_push_buffer");
        if (ok) ok = init_check(nullptr, nullptr, nullptr);
    }
    bool has(const char *n) { P f = find(n); if (f) obj_unref(f); return f; }
};
Gst &gst() { static Gst g; return g; }
enum { Eos = 1, Error = 2, StNull = 1, StPlaying = 4 };

struct Job { QString screen, file; QRectF part{0, 0, 1, 1}; int fps = 30, sound = 1; bool cursor = true; };   // part: ułamek ekranu; sound: 1 system, 2 mikrofon, 3 oba

QString container() { auto &g = gst(); return g.ok && g.has("x264enc") && g.has("mp4mux") ? "mp4" : g.ok && g.has("vp8enc") && g.has("webmmux") ? "webm" : QString(); }

class Capture : public QThread {
    Q_OBJECT
public:
    Capture(const Job &j, QObject *p) : QThread(p), job(j) {}
    std::atomic<bool> stop{false}; QString error; QImage first; bool saved = false;
Q_SIGNALS: void started_();
private:
    struct Out { wl_output *o; uint32_t id; QString name; int transform = 0; };
    Job job; wl_display *dpy = nullptr; wl_shm *shm = nullptr; ext_output_image_capture_source_manager_v1 *srcs = nullptr; ext_image_copy_capture_manager_v1 *man = nullptr; QList<Out *> outs;
    ext_image_copy_capture_session_v1 *ses = nullptr; ext_image_copy_capture_frame_v1 *frame = nullptr; uint32_t w = 0, h = 0, fmt = 0, nw = 0, nh = 0, nfmt = 0; bool sized = false, over = false, ready = false, failed = false; int fails = 0;
    uchar *mem = nullptr; size_t len = 0; wl_buffer *buf = nullptr;

    static bool good(uint32_t f) { return f == WL_SHM_FORMAT_XRGB8888 || f == WL_SHM_FORMAT_ARGB8888 || f == WL_SHM_FORMAT_XBGR8888 || f == WL_SHM_FORMAT_ABGR8888; }
    bool connect_() {
        dpy = wl_display_connect(nullptr); if (!dpy) return false; auto reg = wl_display_get_registry(dpy);
        static const wl_registry_listener rl{[](void *d, wl_registry *r, uint32_t id, const char *i, uint32_t v) {
            auto t = static_cast<Capture *>(d); const QByteArray n(i);
            if (n == "wl_shm") t->shm = static_cast<wl_shm *>(wl_registry_bind(r, id, &wl_shm_interface, 1));
            else if (n == ext_output_image_capture_source_manager_v1_interface.name) t->srcs = static_cast<ext_output_image_capture_source_manager_v1 *>(wl_registry_bind(r, id, &ext_output_image_capture_source_manager_v1_interface, 1));
            else if (n == ext_image_copy_capture_manager_v1_interface.name) t->man = static_cast<ext_image_copy_capture_manager_v1 *>(wl_registry_bind(r, id, &ext_image_copy_capture_manager_v1_interface, 1));
            else if (n == "wl_output" && v >= 4) {
                auto o = new Out{static_cast<wl_output *>(wl_registry_bind(r, id, &wl_output_interface, 4)), id, {}}; t->outs << o;
                static const wl_output_listener ol{[](void *d, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t tr) { static_cast<Out *>(d)->transform = tr; }, [](void *, wl_output *, uint32_t, int32_t, int32_t, int32_t) {}, [](void *, wl_output *) {}, [](void *, wl_output *, int32_t) {}, [](void *d, wl_output *, const char *n) { static_cast<Out *>(d)->name = n; }, [](void *, wl_output *, const char *) {}};
                wl_output_add_listener(o->o, &ol, o);
            }
        }, [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(reg, &rl, this); wl_display_roundtrip(dpy); wl_display_roundtrip(dpy); return true;
    }
    void session(wl_output *o) {
        auto s = ext_output_image_capture_source_manager_v1_create_source(srcs, o); ses = ext_image_copy_capture_manager_v1_create_session(man, s, job.cursor ? EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS : 0); ext_image_capture_source_v1_destroy(s);
        static const ext_image_copy_capture_session_v1_listener l{
            [](void *d, ext_image_copy_capture_session_v1 *, uint32_t a, uint32_t b) { auto t = static_cast<Capture *>(d); t->nw = a; t->nh = b; t->nfmt = 0; },
            [](void *d, ext_image_copy_capture_session_v1 *, uint32_t f) { auto t = static_cast<Capture *>(d); if (good(f) && !good(t->nfmt)) t->nfmt = f; },
            [](void *, ext_image_copy_capture_session_v1 *, wl_array *) {}, [](void *, ext_image_copy_capture_session_v1 *, uint32_t, wl_array *) {},
            [](void *d, ext_image_copy_capture_session_v1 *) { static_cast<Capture *>(d)->sized = true; }, [](void *d, ext_image_copy_capture_session_v1 *) { static_cast<Capture *>(d)->over = true; }};
        ext_image_copy_capture_session_v1_add_listener(ses, &l, this);
    }
    bool memory() {
        w = nw; h = nh; fmt = nfmt; if (!w || !h || !good(fmt)) return false; len = size_t(w) * h * 4; const int fd = memfd_create("rosway-record", MFD_CLOEXEC); if (fd < 0 || ftruncate(fd, off_t(len))) { if (fd >= 0) ::close(fd); return false; }
        mem = static_cast<uchar *>(mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)); if (mem == MAP_FAILED) { mem = nullptr; ::close(fd); return false; }
        auto pool = wl_shm_create_pool(shm, fd, int(len)); buf = wl_shm_pool_create_buffer(pool, 0, int(w), int(h), int(w) * 4, fmt); wl_shm_pool_destroy(pool); ::close(fd); return true;
    }
    void ask() {
        ready = failed = false; frame = ext_image_copy_capture_session_v1_create_frame(ses);
        static const ext_image_copy_capture_frame_v1_listener l{[](void *, ext_image_copy_capture_frame_v1 *, uint32_t) {}, [](void *, ext_image_copy_capture_frame_v1 *, int32_t, int32_t, int32_t, int32_t) {}, [](void *, ext_image_copy_capture_frame_v1 *, uint32_t, uint32_t, uint32_t) {},
            [](void *d, ext_image_copy_capture_frame_v1 *) { static_cast<Capture *>(d)->ready = true; }, [](void *d, ext_image_copy_capture_frame_v1 *, uint32_t why) { auto t = static_cast<Capture *>(d); t->failed = true; if (why != EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN) t->over = true; }};
        ext_image_copy_capture_frame_v1_add_listener(frame, &l, this); ext_image_copy_capture_frame_v1_attach_buffer(frame, buf); ext_image_copy_capture_frame_v1_damage_buffer(frame, 0, 0, int(w), int(h)); ext_image_copy_capture_frame_v1_capture(frame);
    }
    void drop() { if (frame) ext_image_copy_capture_frame_v1_destroy(frame); frame = nullptr; }
    bool turn(int ms) {   // jedna porcja zdarzeń; false: kompozytor zniknął
        while (wl_display_prepare_read(dpy)) if (wl_display_dispatch_pending(dpy) < 0) return false;
        wl_display_flush(dpy); pollfd f{wl_display_get_fd(dpy), POLLIN, 0}; if (::poll(&f, 1, qMax(0, ms)) > 0 && (f.revents & POLLIN)) { if (wl_display_read_events(dpy) < 0) return false; } else { wl_display_cancel_read(dpy); if (f.revents & (POLLERR | POLLHUP)) return false; }
        return wl_display_dispatch_pending(dpy) >= 0;
    }
    template <class F> bool until(F done, int ms) { QElapsedTimer t; t.start(); while (!done()) if (stop || t.elapsed() > ms || !turn(50)) return false; return true; }

    void run() override { record(); if (dpy) { drop(); if (ses) ext_image_copy_capture_session_v1_destroy(ses); if (buf) wl_buffer_destroy(buf); wl_display_flush(dpy); wl_display_disconnect(dpy); } if (mem) munmap(mem, len); qDeleteAll(outs); }
    void record() {
        auto &g = gst(); const QString ext = container(); if (ext.isEmpty()) { error = TR("Brakuje pakietów GStreamera do zapisu filmu (gstreamer1.0-plugins-good i gstreamer1.0-plugins-ugly)."); return; }
        if (!connect_() || !shm || !srcs || !man) { error = TR("Ten kompozytor nie pozwala nagrywać ekranu."); return; }
        Out *o = nullptr; for (auto x : outs) if (!o || x->name == job.screen) o = x; if (!o) { error = TR("Nie znaleziono ekranu do nagrania."); return; }
        const QString bad = TR("Nie udało się pobrać obrazu ekranu."); session(o->o); if (!until([this] { return sized || over; }, 3000) || over || !memory()) { if (!stop) error = bad; return; }
        do { drop(); ask(); if (!until([this] { return ready || failed; }, 3000)) { if (!stop) error = bad; return; } } while (failed && !over && ++fails < 20); if (!ready) { error = bad; return; }

        // obrócony ekran przychodzi nieobrócony: wtedy cały obraz obraca i przycina GStreamer
        const int tr = o->transform; const bool side = tr & 1; const int fw = side ? h : w, fh = side ? w : h;
        QRect r(qRound(job.part.x() * fw), qRound(job.part.y() * fh), qRound(job.part.width() * fw), qRound(job.part.height() * fh)); r &= QRect(0, 0, fw, fh); r.setSize({r.width() & ~1, r.height() & ~1}); if (r.width() < 16 || r.height() < 16) { error = TR("Zaznaczony obszar jest za mały."); return; }
        const QRect cut = tr ? QRect(0, 0, int(w), int(h)) : r; QString fix; if (tr) { static const char *m[] = {"identity", "90r", "180", "90l", "horiz", "ur-ll", "vert", "ul-lr"}; fix = QString("videoflip video-direction=%1 ! videocrop left=%2 top=%3 right=%4 bottom=%5 ! ").arg(m[tr & 7]).arg(r.x()).arg(r.y()).arg(fw - r.x() - r.width()).arg(fh - r.y() - r.height()); }
        const bool bgr = fmt == WL_SHM_FORMAT_XRGB8888 || fmt == WL_SHM_FORMAT_ARGB8888, mp4 = ext == "mp4";
        QString s = QString("appsrc name=v is-live=true do-timestamp=true format=time max-bytes=0 caps=video/x-raw,format=%1,width=%2,height=%3,framerate=%4/1 ! queue leaky=downstream max-size-buffers=4 max-size-bytes=0 max-size-time=0 ! %5videoconvert n-threads=4 ! video/x-raw,format=I420 ! ").arg(bgr ? "BGRx" : "RGBx").arg(cut.width()).arg(cut.height()).arg(job.fps).arg(fix);
        const QString q = "queue max-size-buffers=0 max-size-bytes=0 max-size-time=0 ! ";
        s += mp4 ? QString("x264enc speed-preset=veryfast pass=qual quantizer=22 rc-lookahead=10 bframes=0 key-int-max=%1 ! video/x-h264,profile=high ! ").arg(job.fps * 4) : QString("vp8enc deadline=1 cpu-used=8 threads=4 end-usage=cq cq-level=12 target-bitrate=12000000 keyframe-max-dist=%1 ! ").arg(job.fps * 4);
        s += q + (mp4 ? "mp4mux name=m faststart=true" : "webmmux name=m") + " ! filesink name=f";
        if (job.sound && g.has("pulsesrc")) {
            const QString code = (mp4 && g.has("avenc_aac") ? QString("avenc_aac bitrate=160000") : QString("opusenc bitrate=128000")) + " ! " + q + "m. ", in = "pulsesrc device=%1 client-name=AtomDE ! " + q + "audioconvert ! audioresample ! audio/x-raw,rate=48000,channels=2 ! ", sys = in.arg("@DEFAULT_MONITOR@"), mic = in.arg("@DEFAULT_SOURCE@");
            if (job.sound == 3 && g.has("audiomixer")) s += " audiomixer name=a ! audioconvert ! " + code + sys + "a. " + mic + "a."; else s += " " + (job.sound == 2 ? mic : sys) + "audioconvert ! " + code;
        }
        P e = nullptr, pipe = g.parse_launch(s.toUtf8(), &e); if (!pipe || e) { qWarning("rosway record: nie da się zbudować: %s", qPrintable(s)); error = TR("Nie udało się uruchomić zapisu filmu."); if (pipe) g.obj_unref(pipe); return; }
        auto set = reinterpret_cast<void (*)(P, const char *, ...)>(g.obj.resolve("g_object_set")); P f = g.by_name(pipe, "f"), src = g.by_name(pipe, "v"), bus = g.get_bus(pipe); set(f, "location", QFile::encodeName(job.file).constData(), nullptr); g.obj_unref(f);

        QByteArray last(qsizetype(cut.width()) * cut.height() * 4, Qt::Uninitialized); auto grab = [&] { for (int y = 0; y < cut.height(); y++) memcpy(last.data() + qsizetype(y) * cut.width() * 4, mem + (qsizetype(cut.y() + y) * w + cut.x()) * 4, size_t(cut.width()) * 4); }; grab();
        first = QImage(reinterpret_cast<const uchar *>(last.constData()), cut.width(), cut.height(), bgr ? QImage::Format_RGB32 : QImage::Format_RGBX8888).copy();
        bool broken = !g.set_state(pipe, StPlaying); if (!broken) Q_EMIT started_();
        QElapsedTimer t; t.start(); qint64 n = 0; drop(); bool alive = true;
        while (!stop && !over && !broken && alive) {
            const qint64 due = n * 1000 / job.fps, now = t.elapsed(); if (now < due) { alive = turn(int(due - now)); }
            if (frame && (ready || failed)) { if (ready) grab(); drop(); }
            if (t.elapsed() < due) continue;
            if (!frame) ask();   // następna klatka przyjdzie dopiero, gdy na ekranie coś się zmieni; do tego czasu powtarzana jest poprzednia
            P b = g.alloc(nullptr, size_t(last.size()), nullptr); g.fill(b, 0, last.constData(), size_t(last.size())); g.push(src, b); n = qMax(n + 1, t.elapsed() * job.fps / 1000);   // spóźnione klatki są pomijane, nie nadrabiane
            if (P m = g.pop(bus, 0, Error)) { g.unref(m); broken = true; }
        }
        if (!broken) { g.send(pipe, g.eos()); P m = g.pop(bus, 60000000000ull, Eos | Error); if (m) { g.unref(m); saved = !g.pop(bus, 0, Error); } }
        g.set_state(pipe, StNull); g.obj_unref(src); g.obj_unref(bus); g.obj_unref(pipe); saved = saved && QFileInfo(job.file).size() > 0; if (!saved) error = TR("Nagrywanie zostało przerwane z powodu błędu zapisu albo dźwięku. Sprawdź wolne miejsce na dysku i wybrane źródło dźwięku.");
    }
};

LW *layer(QWidget *w, QScreen *s, const char *scope, bool keys) {
    w->setAttribute(Qt::WA_TranslucentBackground); w->setWindowFlag(Qt::FramelessWindowHint); w->winId(); w->windowHandle()->setScreen(s); w->resize(s->size()); auto l = LW::get(w->windowHandle()); l->setLayer(LW::LayerOverlay); l->setScope(scope);
    l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(keys ? LW::KeyboardInteractivityExclusive : LW::KeyboardInteractivityNone); return l;
}
// zaznaczanie obszaru na żywym obrazie, na każdym ekranie osobno
struct Pick : QWidget {
    QPoint a, b; bool drag = false; std::function<void(Pick *)> done;
    Pick(QScreen *s, bool keys) { setCursor(Qt::CrossCursor); layer(this, s, "record-region", keys); show(); }
    QRect sel() const { return QRect(a, b).normalized() & rect(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setCompositionMode(QPainter::CompositionMode_Source); p.fillRect(rect(), QColor(0, 0, 0, 120)); if (drag) p.fillRect(sel(), QColor(0, 0, 0, 1)); p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        if (!drag) { p.setPen(Qt::white); p.drawText(rect().adjusted(0, 40, 0, 0), Qt::AlignHCenter | Qt::AlignTop, TR("Przeciągnij myszą, aby zaznaczyć obszar do nagrania. Esc – anuluj.")); return; }
        const QRect r = sel(); p.setPen(QPen(Qt::white, 1, Qt::DashLine)); p.drawRect(r.adjusted(0, 0, -1, -1)); const double k = devicePixelRatioF(); const QString t = QString("%1 × %2").arg(qRound(r.width() * k)).arg(qRound(r.height() * k));
        QRect tr = p.fontMetrics().boundingRect(t).adjusted(-4, -2, 4, 2); tr.moveTopLeft(r.bottomLeft() + QPoint(0, 4)); if (tr.bottom() > height()) tr.moveBottomLeft(r.topLeft() - QPoint(0, 4)); if (tr.top() < 0) tr.moveTopLeft(r.topLeft() + QPoint(4, 4)); p.fillRect(tr, QColor(255, 255, 225)); p.setPen(Qt::black); p.drawText(tr, Qt::AlignCenter, t);
    }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::RightButton) return done(nullptr); a = b = e->position().toPoint(); drag = true; update(); }
    void mouseMoveEvent(QMouseEvent *e) override { if (drag) { b = e->position().toPoint(); update(); } }
    void mouseReleaseEvent(QMouseEvent *e) override { if (!drag || e->button() != Qt::LeftButton) return; b = e->position().toPoint(); if (sel().width() < 24 || sel().height() < 24) { drag = false; update(); return; } done(this); }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) done(nullptr); }
};
bool pickRegion(Job &j) {
    QEventLoop loop; QList<Pick *> all; bool ok = false; for (auto s : qApp->screens()) { all << new Pick(s, all.isEmpty()); all.last()->done = [&](Pick *p) { if (p) { const QRectF r = p->sel(); const double w = p->width(), h = p->height(); j.screen = p->screen()->name(); j.part = {r.x() / w, r.y() / h, r.width() / w, r.height() / h}; ok = true; } loop.quit(); }; }
    loop.exec(); for (auto p : all) { p->hide(); p->deleteLater(); } return ok;
}
struct Outline : QWidget {   // czerwona ramka tuż poza nagrywanym obszarem, przepuszcza kliknięcia
    QRectF part; Outline(QScreen *s, const QRectF &r) : part(r) { setWindowFlag(Qt::WindowTransparentForInput); layer(this, s, "record-outline", false); show(); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); const QRect r = QRectF(part.x() * width(), part.y() * height(), part.width() * width(), part.height() * height()).toAlignedRect(); p.setPen(Qt::NoPen); QRegion g = QRegion(r.adjusted(-4, -4, 4, 4)) - QRegion(r.adjusted(-1, -1, 1, 1)); for (auto &x : g) p.fillRect(x, QColor(0xe8, 0x11, 0x23)); }
};
QIcon dot() { QPixmap m(64, 64); m.fill(Qt::transparent); QPainter p(&m); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(Qt::white, 5)); p.setBrush(QColor(0xe8, 0x11, 0x23)); p.drawEllipse(QRectF(8, 8, 48, 48)); return QIcon(m); }
QString videosDir() { QString d = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation); if (d.isEmpty()) d = QDir::homePath(); QDir().mkpath(d); return d; }

class Recorder : public QMainWindow {
    QLabel *view; QComboBox *mode, *sound, *delay; QList<QAction *> need; QAction *smooth, *cursor; Capture *cap = nullptr; Outline *frame = nullptr; QSystemTrayIcon *tray = nullptr; QTimer tick; qint64 since = 0; QString saved; QImage pic; bool quit = false, busy = false;
public:
    Recorder() {
        setWindowTitle(TR("Nagrywanie ekranu")); setWindowIcon(dot()); auto tb = addToolBar(TR("Narzędzia")); tb->setMovable(false); tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->addAction(dot(), TR("&Nagraj"), this, [this] { begin(mode->currentIndex() == mode->count() - 1, {}); }); tb->addSeparator();
        mode = new QComboBox; const auto sc = qApp->screens(); if (sc.size() < 2) mode->addItem(TR("Cały ekran")); else for (auto s : sc) mode->addItem(TR("Ekran %1").arg(s->name()), s->name()); mode->addItem(TR("Zaznaczony obszar")); if (cfg().value("record/region", false).toBool()) mode->setCurrentIndex(mode->count() - 1);
        sound = new QComboBox; sound->addItems({TR("Bez dźwięku"), TR("Dźwięk komputera"), TR("Mikrofon"), TR("Komputer i mikrofon")}); sound->setCurrentIndex(qBound(0, cfg().value("record/sound", 1).toInt(), 3)); delay = new QComboBox; delay->addItems({TR("Bez opóźnienia"), TR("Za 3 s"), TR("Za 5 s"), TR("Za 10 s")});
        for (auto c : {mode, sound, delay}) { tb->addWidget(c); c->ensurePolished(); c->setMinimumWidth(c->sizeHint().width() + 18); tb->addWidget(new QLabel(" ")); } mode->setAccessibleName(TR("Tryb")); sound->setAccessibleName(TR("Dźwięk")); delay->setAccessibleName(TR("Opóźnienie"));
        connect(mode, &QComboBox::activated, this, [this](int i) { put("region", i == mode->count() - 1); }); connect(sound, &QComboBox::activated, this, [this](int i) { put("sound", i); });
        auto m = menuBar()->addMenu(TR("&Plik")); m->addAction(TR("&Nowe nagranie"), QKeySequence::New, this, [this] { begin(mode->currentIndex() == mode->count() - 1, {}); });
        need << m->addAction(TR("&Odtwórz"), QKeySequence::Open, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(saved)); }); need << m->addAction(TR("Pokaż w &folderze"), this, [this] { QProcess::startDetached("explorer", {QFileInfo(saved).path()}); }); need << m->addAction(TR("&Usuń nagranie"), this, [this] { discard(); }); m->addSeparator(); m->addAction(TR("Za&kończ"), this, &QWidget::close);
        auto o = menuBar()->addMenu(TR("&Opcje")); smooth = o->addAction(TR("&Płynniejszy obraz (60 klatek na sekundę)")); cursor = o->addAction(TR("Nagrywaj &wskaźnik myszy")); for (auto a : {smooth, cursor}) a->setCheckable(true); smooth->setChecked(cfg().value("record/fps", 30).toInt() >= 60); cursor->setChecked(cfg().value("record/cursor", true).toBool());
        connect(smooth, &QAction::toggled, this, [this](bool b) { put("fps", b ? 60 : 30); }); connect(cursor, &QAction::toggled, this, [this](bool b) { put("cursor", b); }); menuBar()->addMenu(TR("Pomo&c"))->addAction(TR("Nagrywanie ekranu – &informacje"), this, [this] { about(this, TR("Nagrywanie ekranu"), dot()); });
        view = new QLabel(TR("Kliknij „Nagraj”, aby rozpocząć.\n\nNagranie zakończysz czerwoną ikoną obok zegara albo kafelkiem „Nagraj ekran” w szybkich ustawieniach.")); view->setAlignment(Qt::AlignCenter); view->setWordWrap(true); view->setMargin(12); view->setMinimumSize(200, 120); setCentralWidget(view);
        auto row = new QWidget; auto h = new QHBoxLayout(row); h->setContentsMargins(0, 0, 0, 0); for (auto [t, i] : {std::pair(TR("Odtwórz"), 0), std::pair(TR("Pokaż w folderze"), 1)}) { auto b = new QPushButton(t); h->addWidget(b); connect(b, &QPushButton::clicked, need[i], &QAction::trigger); connect(need[i], &QAction::enabledChanged, b, &QWidget::setEnabled); b->setEnabled(false); } statusBar()->addPermanentWidget(row);
        for (auto a : need) a->setEnabled(false); statusBar()->showMessage(TR("Gotowy")); resize(640, 440); tick.setInterval(200); connect(&tick, &QTimer::timeout, this, [this] { step(); }); tick.start();
    }
    static void put(const char *k, const QVariant &v) { cfg().setValue(QString("record/") + k, v); cfg().sync(); }
    void begin(bool region, const QString &screen) {
        if (busy) return; if (recordingSince()) { QMessageBox::information(this, windowTitle(), TR("Nagrywanie już trwa.")); return; }
        busy = true; hide(); Job j; j.screen = !screen.isEmpty() ? screen : mode->currentData().toString(); if (j.screen.isEmpty()) j.screen = qApp->primaryScreen()->name(); j.sound = sound->currentIndex(); j.fps = smooth->isChecked() ? 60 : 30; j.cursor = cursor->isChecked();
        if (region && !pickRegion(j)) return back(); { QEventLoop l; QTimer::singleShot(QList<int>{0, 3, 5, 10}.value(delay->currentIndex()) * 1000 + 350, &l, &QEventLoop::quit); l.exec(); } if (g_signal) { busy = false; return; }
        QString ext = container(); if (ext.isEmpty()) ext = "mp4"; j.file = videosDir() + "/" + TR("Nagranie") + " " + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss") + "." + ext;
        if (region) for (auto s : qApp->screens()) if (s->name() == j.screen) frame = new Outline(s, j.part);
        cap = new Capture(j, this); connect(cap, &Capture::started_, this, [this] {
            since = QDateTime::currentMSecsSinceEpoch(); QSaveFile f(stateFile()); if (f.open(QIODevice::WriteOnly)) { f.write(QString("%1 %2").arg(getpid()).arg(since).toUtf8()); f.commit(); }
            tray = new QSystemTrayIcon(dot(), this); auto m = new QMenu(this); m->addAction(TR("&Zakończ nagrywanie"), this, [this] { finish(); }); tray->setContextMenu(m); connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) { if (r != QSystemTrayIcon::Context) finish(); }); tray->setToolTip(TR("Nagrywanie ekranu – kliknij, aby zakończyć")); tray->show();
        }); connect(cap, &QThread::finished, this, [this, file = j.file] { ended(file); }); cap->start();
    }
    void finish() { if (cap) cap->stop = true; }
    void step() { if (const int s = g_signal) { if (s == SIGTERM) quit = true; if (cap) finish(); else if (quit) qApp->quit(); if (cap || quit) return; g_signal = 0; } }
    void back() { busy = false; if (quit) return qApp->quit(); show(); raise(); activateWindow(); }
    void ended(const QString &file) {
        const qint64 ms = since ? QDateTime::currentMSecsSinceEpoch() - since : 0; if (since) QFile::remove(stateFile()); g_signal = 0; delete tray; tray = nullptr; delete frame; frame = nullptr; auto c = cap; cap = nullptr; c->deleteLater(); const QString err = c->error;
        if (c->saved) { saved = file; pic = c->first; for (auto a : need) a->setEnabled(true); preview(); statusBar()->showMessage(TR("Zapisano: %1 (%2, %3)").arg(QFileInfo(file).fileName(), recordingTime(QDateTime::currentMSecsSinceEpoch() - ms), locale().formattedDataSize(QFileInfo(file).size(), 1))); if (!quit) playSound("ReactOS_Notify.wav"); }
        else if (QFileInfo(file).exists() && !QFileInfo(file).size()) QFile::remove(file);
        since = 0; back(); if (!err.isEmpty() && !quit) QMessageBox::warning(this, windowTitle(), err);
    }
    void preview() { if (!pic.isNull()) view->setPixmap(QPixmap::fromImage(pic.scaled((view->size() - QSize(24, 24)) * devicePixelRatioF(), Qt::KeepAspectRatio, Qt::SmoothTransformation))); }
    void discard() { if (QMessageBox::question(this, windowTitle(), TR("Przenieść to nagranie do Kosza?")) != QMessageBox::Yes) return; if (!QFile::moveToTrash(saved)) { QMessageBox::warning(this, windowTitle(), TR("Nie udało się przenieść pliku do Kosza.")); return; } for (auto a : need) a->setEnabled(false); pic = {}; view->setPixmap({}); view->setText(TR("Nagranie przeniesiono do Kosza.")); statusBar()->showMessage(TR("Gotowy")); }
    void resizeEvent(QResizeEvent *e) override { QMainWindow::resizeEvent(e); preview(); }
    void closeEvent(QCloseEvent *) override { if (!busy) qApp->quit(); }
};
}

int recordMain(const QStringList &a) {
    const bool full = a.contains("--full"), region = a.contains("--region"); if ((full || region) && recordingSince()) return stopRecording() ? 0 : 1;
    qApp->setQuitOnLastWindowClosed(false); for (int s : {SIGUSR1, SIGTERM, SIGINT}) std::signal(s, [](int x) { if (x != SIGUSR1) g_signal = SIGTERM; else if (g_signal != SIGTERM) g_signal = SIGUSR1; });
    Recorder w; QString screen; for (auto &x : a) if (x.startsWith("--screen=")) screen = x.mid(9); if (full || region) QTimer::singleShot(0, &w, [&] { w.begin(region, screen); }); else w.show(); return qApp->exec();
}
#include "recorder.moc"
