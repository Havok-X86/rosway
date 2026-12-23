// Tapety wideo: osobny proces „rosway wallvideo” odtwarza film w pętli i bez dźwięku na warstwie tła, pod oknem pulpitu z ikonami.
// Dekoduje GStreamer wczytywany w trakcie działania (bez niego reszta RosWay działa dalej), a obraz skaluje i zamienia na RGB karta graficzna.
// Zasłonięta tapeta (zmaksymalizowane okno, zgaszony ekran) nie dostaje klatek od kompozytora i wtedy film się zatrzymuje.
#include "ros.h"
#include <LayerShellQt/Window>
#include <QLibrary>
#include <QMutex>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWindow>
#include <QSocketNotifier>
#include <QThread>
#include <unistd.h>
#include <atomic>
#include <csignal>
#include <sys/prctl.h>
using namespace ros;
using LW = LayerShellQt::Window;

bool isVideo(const QString &f) { return QStringList{"mp4", "m4v", "webm", "mkv", "mov"}.contains(QFileInfo(f).suffix().toLower()); }
static QString posterPath(const QString &f) {
    QFileInfo i(f); QString k = i.absoluteFilePath() + QString::number(i.size()) + QString::number(i.lastModified().toSecsSinceEpoch());
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/rosway/tapety/" + QCryptographicHash::hash(k.toUtf8(), QCryptographicHash::Sha1).toHex() + ".jpg";
}
QString videoPoster(const QString &f, bool make, int *code) {   // nieruchomy kadr: podgląd, rozmycie pod paskiem zadań i obraz do chwili, gdy ruszy film
    QString p = posterPath(f); if (code) *code = 0; if (QFile::exists(p)) return p; if (!make) return {};
    QProcess q; q.start(QCoreApplication::applicationFilePath(), {"wallvideo", "--poster", f}); const bool ok = q.waitForFinished(15000); if (!ok) { q.kill(); q.waitForFinished(1000); } if (code) *code = ok ? q.exitCode() : 4; return QFile::exists(p) ? p : QString();
}

namespace {
// ---- potrzebny fragment API GStreamera 1.x (stabilne ABI)
typedef void *P;
struct MapInfo { P memory; int flags; const uchar *data; size_t size, maxsize; P user[4], reserved[4]; };
struct Message { size_t gtype; int ref, lock; unsigned flags; P fn[3]; unsigned priv; P privp; int type; };   // GstMiniObject + typ
enum { Paused = 3, Playing = 4, Null = 1, Eos = 1, Error = 2, SegmentDone = 1 << 17, Flush = 1, Segment = 8, Time = 3 };
struct Gst {
    QLibrary core{"gstreamer-1.0", 0}, app{"gstapp-1.0", 0}, obj{"gobject-2.0", 0}; bool ok = false;
    bool (*init_check)(int *, char ***, P *); P (*parse_launch)(const char *, P *); P (*get_by_name)(P, const char *); int (*set_state)(P, int); int (*get_state)(P, int *, int *, quint64); P (*get_bus)(P); P (*pop)(P, quint64, int); void (*unref)(P); void (*obj_unref)(P);
    P (*get_buffer)(P); P (*get_caps)(P); P (*structure)(P, unsigned); int (*get_int)(P, const char *, int *); const char *(*get_string)(P, const char *); int (*map)(P, MapInfo *, int); void (*unmap)(P, MapInfo *); int (*seek)(P, double, int, int, int, qint64, int, qint64);
    P (*pull)(P, quint64); P (*preroll)(P, quint64); void (*set)(P, const char *, ...);
    template <class F> void get(QLibrary &l, F &f, const char *n) { f = reinterpret_cast<F>(l.resolve(n)); if (!f) ok = false; }
    Gst() {
        if (!core.load() || !app.load() || !obj.load()) return; ok = true;
        get(core, init_check, "gst_init_check"); get(core, parse_launch, "gst_parse_launch"); get(core, get_by_name, "gst_bin_get_by_name"); get(core, set_state, "gst_element_set_state"); get(core, get_state, "gst_element_get_state"); get(core, get_bus, "gst_element_get_bus"); get(core, pop, "gst_bus_timed_pop_filtered"); get(core, unref, "gst_mini_object_unref"); get(core, obj_unref, "gst_object_unref");
        get(core, get_buffer, "gst_sample_get_buffer"); get(core, get_caps, "gst_sample_get_caps"); get(core, structure, "gst_caps_get_structure"); get(core, get_int, "gst_structure_get_int"); get(core, get_string, "gst_structure_get_string"); get(core, map, "gst_buffer_map"); get(core, unmap, "gst_buffer_unmap"); get(core, seek, "gst_element_seek");
        get(app, pull, "gst_app_sink_try_pull_sample"); get(app, preroll, "gst_app_sink_try_pull_preroll"); get(obj, set, "g_object_set"); if (ok) ok = init_check(nullptr, nullptr, nullptr);
    }
    P open(const QString &file, const char *format, bool sync, P *sink) {
        P e = nullptr, p = parse_launch(QString("filesrc name=f ! decodebin ! videoconvert ! queue max-size-buffers=3 ! video/x-raw,format=%1 ! appsink name=s max-buffers=2 sync=%2").arg(format, sync ? "true" : "false").toUtf8(), &e); if (!p) return nullptr;
        P f = get_by_name(p, "f"); set(f, "location", QFile::encodeName(file).constData(), nullptr); obj_unref(f); *sink = get_by_name(p, "s"); return p;
    }
};
Gst &gst() { static Gst g; return g; }
struct Frame {   // zmapowana klatka
    P sample = nullptr, buffer = nullptr; MapInfo m{}; int w = 0, h = 0; bool nv12 = false; bool good = false;
    explicit Frame(P s) : sample(s) { auto &g = gst(); P st = g.structure(g.get_caps(s), 0); buffer = g.get_buffer(s); if (!st || !buffer || !g.get_int(st, "width", &w) || !g.get_int(st, "height", &h)) return; nv12 = QByteArray(g.get_string(st, "format")) == "NV12"; good = g.map(buffer, &m, 1); }
    ~Frame() { if (good) gst().unmap(buffer, &m); gst().unref(sample); }
};

int poster(const QString &file) {
    auto &g = gst(); if (!g.ok) return 3; P sink; P p = g.open(file, "RGB", false, &sink); if (!p) return 3;
    g.set_state(p, Paused); P s = g.preroll(sink, 10000000000ull); if (!s) { g.set_state(p, Null); return 4; }
    g.seek(p, 1.0, Time, Flush | 4, 1, 1000000000, 0, -1); if (P t = g.preroll(sink, 5000000000ull)) { g.unref(s); s = t; }   // pierwsza klatka bywa czarna; krótszy film zostaje przy niej
    int r = 4; { Frame f(s); const int st = (f.w * 3 + 3) & ~3; if (f.good && f.m.size >= size_t(st) * f.h) { QImage im = QImage(f.m.data, f.w, f.h, st, QImage::Format_RGB888).copy(); QString o = posterPath(file); QDir().mkpath(QFileInfo(o).path()); if (im.save(o, "JPG", 92)) r = 0; } }
    g.set_state(p, Null); return r;
}

class Player : public QThread {   // czeka na klatki w tempie filmu i pilnuje zapętlenia
public:
    P pipe, sink; std::function<void()> ready; std::atomic<bool> stop{false}; QMutex mx; std::shared_ptr<Frame> last;
    void run() override {
        auto &g = gst(); P bus = g.get_bus(pipe); int st = 0, pe = 0; g.set_state(pipe, Paused); g.get_state(pipe, &st, &pe, 10000000000ull);
        bool seg = g.seek(pipe, 1.0, Time, Flush | Segment, 1, 0, 0, -1); g.set_state(pipe, Playing); 
        while (!stop) {
            if (P s = g.pull(sink, 100000000ull)) { auto f = std::make_shared<Frame>(s); if (f->good) { { QMutexLocker l(&mx); last.swap(f); } ready(); } } else msleep(5);   // po błędzie i na końcu filmu odpowiedź przychodzi od razu
            if (P m = g.pop(bus, 0, SegmentDone | Eos | Error)) {   // jedno zapytanie: kolejka odrzuca komunikaty spoza maski
                const int t = static_cast<Message *>(m)->type; g.unref(m);
                if (t == SegmentDone) g.seek(pipe, 1.0, Time, Segment, 1, 0, 0, -1);   // bez opróżniania kolejek, więc bez przerwy
                else if (t == Eos) seg = g.seek(pipe, 1.0, Time, Flush | (seg ? Segment : 0), 1, 0, 0, -1); else break;   // po błędzie potok już nie ruszy: kończymy proces
            }
        }
        g.set_state(pipe, Null);
    }
};

class Window : public QOpenGLWindow, protected QOpenGLFunctions {
public:
    Player *pl; QString mode; QColor back; QOpenGLShaderProgram prog; GLuint tex[3] = {}; std::shared_ptr<Frame> cur; QSize size_[3]; double lean = 0; bool told = false, playing = true, covered = false;
    void initializeGL() override {
        initializeOpenGLFunctions(); glGenTextures(3, tex); for (auto t : tex) { glBindTexture(GL_TEXTURE_2D, t); for (auto [k, v] : {std::pair(GL_TEXTURE_MIN_FILTER, GL_LINEAR), std::pair(GL_TEXTURE_MAG_FILTER, GL_LINEAR), std::pair(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), std::pair(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE)}) glTexParameteri(GL_TEXTURE_2D, k, v); }
        prog.addShaderFromSourceCode(QOpenGLShader::Vertex, "attribute highp vec2 pos; attribute highp vec2 uv; varying highp vec2 t; void main() { gl_Position = vec4(pos, 0.0, 1.0); t = uv; }");
        prog.addShaderFromSourceCode(QOpenGLShader::Fragment, "varying highp vec2 t; uniform sampler2D y, u, v; uniform highp vec2 sy, sc; uniform bool nv, hd; void main() { highp vec2 a = t * sy, b = t * sc; mediump vec3 c; c.x = 1.1643 * (texture2D(y, a).r - 0.0627); if (nv) c.yz = texture2D(u, b).ra - 0.502; else c.yz = vec2(texture2D(u, b).r, texture2D(v, b).r) - 0.502;"
            " if (hd) gl_FragColor = vec4(c.x + 1.7927 * c.z, c.x - 0.2132 * c.y - 0.5329 * c.z, c.x + 2.1124 * c.y, 1.0); else gl_FragColor = vec4(c.x + 1.5960 * c.z, c.x - 0.3918 * c.y - 0.8130 * c.z, c.x + 2.0172 * c.y, 1.0); }");
        prog.bindAttributeLocation("pos", 0); prog.bindAttributeLocation("uv", 1); if (!prog.link()) qWarning("wallvideo: %s", qPrintable(prog.log()));
    }
    void up(int i, GLenum fmt, int w, int h, const uchar *d) {
        glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, tex[i]); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (size_[i] != QSize(w, h)) { glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, d); size_[i] = {w, h}; } else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, GL_UNSIGNED_BYTE, d);
    }
    void paintGL() override {
        const qreal r = devicePixelRatio(); const double W = width() * r, H = height() * r; glViewport(0, 0, W, H); glClearColor(back.redF(), back.greenF(), back.blueF(), 1); glClear(GL_COLOR_BUFFER_BIT);
        std::shared_ptr<Frame> f; { QMutexLocker l(&pl->mx); f = pl->last; } if (!f) return; const int w = f->w, h = f->h, sy = (w + 3) & ~3, h2 = (h + 1) & ~1, cw = (w + 1) / 2, sc = f->nv12 ? sy : (((w + 1) & ~1) / 2 + 3) & ~3;
        if (f != cur) { if (f->m.size < size_t(sy) * h2 * 3 / 2) return; const uchar *d = f->m.data, *c = d + size_t(sy) * h2; up(0, GL_LUMINANCE, sy, h, d); if (f->nv12) up(1, GL_LUMINANCE_ALPHA, sc / 2, h2 / 2, c); else { up(1, GL_LUMINANCE, sc, h2 / 2, c); up(2, GL_LUMINANCE, sc, h2 / 2, c + size_t(sc) * (h2 / 2)); } cur = f; }
        double x = 1, y = 1; const double k = (double(w) / h) / (W / H); if (mode == "center") { x = w / W; y = h / H; } else if (mode == "fit") { if (k > 1) y = 1 / k; else x = k; } else if (mode != "stretch") { if (k > 1) x = k; else y = 1 / k; }
        const double o = -2 * lean / qMax(1, width()); const GLfloat p[] = {GLfloat(o - x), GLfloat(-y), GLfloat(o + x), GLfloat(-y), GLfloat(o - x), GLfloat(y), GLfloat(o + x), GLfloat(y)}; static const GLfloat t[] = {0, 1, 1, 1, 0, 0, 1, 0};
        prog.bind(); for (int i = 0; i < 3; i++) { glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, tex[i]); } prog.setUniformValue("y", 0); prog.setUniformValue("u", 1); prog.setUniformValue("v", 2); prog.setUniformValue("nv", f->nv12); prog.setUniformValue("hd", h >= 720);
        prog.setUniformValue("sy", QVector2D(float(w) / sy, 1)); prog.setUniformValue("sc", QVector2D(float(cw) / (f->nv12 ? sc / 2 : sc), 1));
        prog.enableAttributeArray(0); prog.enableAttributeArray(1); prog.setAttributeArray(0, p, 2); prog.setAttributeArray(1, t, 2); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); prog.disableAttributeArray(0); prog.disableAttributeArray(1); prog.release();
        if (!told) { told = true; QTimer::singleShot(60, this, [] { puts("gotowe"); fflush(stdout); }); }
    }
    void exposeEvent(QExposeEvent *e) override { QOpenGLWindow::exposeEvent(e); check(); }
    void check() { const bool on = isExposed() && !covered; if (on != playing) { playing = on; gst().set_state(pl->pipe, playing ? Playing : Paused); } }
};
}

int wallVideoMain(const QStringList &a) {   // plik tryb strefa ekran kolor
    if (a.value(0) == "--poster") return poster(a.value(1)); prctl(PR_SET_PDEATHSIG, SIGTERM); QGuiApplication::setDesktopFileName("rosway-wallpaper");
    auto &g = gst(); if (!g.ok) return 3; Player pl; pl.pipe = g.open(a.value(0), "{I420,NV12}", true, &pl.sink); if (!pl.pipe) return 3;
    Window w; w.pl = &pl; w.mode = a.value(1); w.back = QColor(a.value(4, "#000000")); QSurfaceFormat f; f.setRenderableType(QSurfaceFormat::OpenGLES); f.setVersion(2, 0); f.setSwapInterval(0); f.setAlphaBufferSize(0); w.setFormat(f); w.setFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
    for (auto s : qApp->screens()) if (s->name() == a.value(3)) w.setScreen(s); w.resize(w.screen()->size());
    auto l = LW::get(&w); l->setLayer(LW::LayerBackground); l->setScope("wallpaper-video"); l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(a.value(2).toInt()); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
    QSocketNotifier in(0, QSocketNotifier::Read); QObject::connect(&in, &QSocketNotifier::activated, &w, [&w, &in, num = QByteArray(), shift = false]() mutable {   // powłoka: p = zatrzymaj, g = graj, s<dziesiąte piksela>\n = przesuń obraz w lewo
        char c[256]; const auto n = read(0, c, sizeof c); if (n <= 0) { in.setEnabled(false); return; }
        for (int i = 0; i < n; i++) { if (c[i] == 's') { shift = true; num.clear(); } else if (shift && c[i] == '\n') { shift = false; if (const double v = num.toInt() / 10.0; v != w.lean) { w.lean = v; w.update(); } } else if (shift) num += c[i]; else w.covered = c[i] == 'p'; }
        w.check();
    });
    pl.ready = [&w] { QMetaObject::invokeMethod(&w, [&w] { if (!w.isVisible()) w.show(); w.update(); }, Qt::QueuedConnection); }; QObject::connect(&pl, &QThread::finished, qApp, [] { qApp->exit(4); }); pl.start();   // okno dopiero z pierwszą klatką
    const int r = qApp->exec(); pl.stop = true; pl.wait(3000); return r;
}

// ---- mały podgląd filmu w oknie programu
struct VideoView::Data { Player *pl = nullptr; QImage im; std::shared_ptr<std::atomic<bool>> wait = std::make_shared<std::atomic<bool>>(false); };
VideoView::VideoView(QWidget *p) : QWidget(p), d(new Data) {}
VideoView::~VideoView() { stop(); delete d; }
void VideoView::stop() { if (!d->pl) return; d->pl->stop = true; d->pl->wait(); gst().obj_unref(d->pl->pipe); delete d->pl; d->pl = nullptr; }
void VideoView::show(const QImage &im) { stop(); d->im = im; update(); }
void VideoView::play(const QString &file) {
    stop(); auto &g = gst(); if (!g.ok) return; P sink, pipe = g.open(file, "RGB", true, &sink); if (!pipe) return; auto pl = new Player; pl->pipe = pipe; pl->sink = sink; d->pl = pl; *d->wait = false;
    pl->ready = [this, pl, w = d->wait] { if (w->exchange(true)) return; QMetaObject::invokeMethod(this, [this, pl, w] {   // najwyżej jedna klatka w kolejce okna
        *w = false; if (d->pl != pl) return; std::shared_ptr<Frame> f; { QMutexLocker l(&pl->mx); f = pl->last; } const int st = f ? (f->w * 3 + 3) & ~3 : 0;
        if (f && f->m.size >= size_t(st) * f->h) { d->im = QImage(f->m.data, f->w, f->h, st, QImage::Format_RGB888).copy(); update(); } }, Qt::QueuedConnection); };
    pl->start();
}
void VideoView::paintEvent(QPaintEvent *) {
    QPainter p(this); p.fillRect(rect(), Qt::black); if (d->im.isNull()) return; p.setRenderHint(QPainter::SmoothPixmapTransform); const QSize s = d->im.size().scaled(size(), Qt::KeepAspectRatio); p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), d->im);
}
