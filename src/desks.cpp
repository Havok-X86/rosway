// Pulpity wirtualne w stylu Mission Control z macOS: podgląd pod Win+Tab i w lewym górnym rogu ekranu, przełączanie Win+Ctrl+strzałki, a program w trybie pełnoekranowym dostaje własny pulpit.
// labwc ma stałą pulę pulpitów (miejsca 1–16 w rc.xml), a kolejność i to, które istnieją, zna powłoka, więc dodanie albo zamknięcie pulpitu nie wymaga wczytywania
// ustawień od nowa. Przełącza je ext-workspace-v1; okna przenoszą skróty dopisane do rc.xml, które wciska wtype (jak w dockapp.h), więc działa to też na zwykłym labwc.
// Protokół listy okien nie mówi, na którym pulpicie jest okno: powłoka pamięta to sama, a aktywne okno zawsze jest na aktywnym pulpicie.
#include "toplevels.h"
#include "ext-workspace-v1-client-protocol.h"
#include "ext-image-copy-capture-v1-client-protocol.h"
#include "ext-image-capture-source-v1-client-protocol.h"
#include <LayerShellQt/Window>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantAnimation>
#include <QWindow>
#include <cmath>
#include <sys/mman.h>
#include <unistd.h>
using namespace ros;
using LW = LayerShellQt::Window;

namespace {
bool corner();
const int kSlots = 16; const char *const kKeys = "0123456789ABCDEF";   // miejsce n → klawisz XF86Launch, którego nie ma na zwykłej klawiaturze
wl_display *display() { auto a = qApp->nativeInterface<QNativeInterface::QWaylandApplication>(); return a ? a->display() : nullptr; }

struct Space { int slot = 0; bool full = false; QPointer<Toplevel> win; int from = 0; };   // full: pulpit programu pełnoekranowego, from: skąd przyszedł

// ---- obraz pulpitu sprzed chwili. O pełnym ekranie wiadomo dopiero po fakcie, a program zdążył już pokazać na pulpicie swoje okno, więc gaśnie obraz sprzed 3 s: ostatnie obrazy czekają w pamięci (nigdy na dysku). Labwc oddaje nowy dopiero, gdy coś się zmieniło,
// i najwyżej raz na sekundę; przy programie na pełnym ekranie przechwytywanie jest wyłączone, bo blokowałoby wyświetlanie gry wprost na ekran.
struct Keep : QObject {
    static constexpr int Ago = 3000, Every = 1000, Count = Ago / Every + 2;   // jeden obraz właśnie powstaje, z pozostałych najstarszy ma co najmniej Ago
    struct Buf { wl_buffer *b = nullptr; uchar *mem = nullptr; size_t len = 0; qint64 at = -1; } buf[Count]; int cur = -1; uint32_t w = 0, h = 0, fmt = 0, nw = 0, nh = 0, nfmt = 0; bool tried = false; QElapsedTimer clock; qint64 seen = -1; QTimer again, begin;
    wl_shm *shm = nullptr; ext_output_image_capture_source_manager_v1 *srcs = nullptr; ext_image_copy_capture_manager_v1 *man = nullptr; ext_image_copy_capture_session_v1 *ses = nullptr; ext_image_copy_capture_frame_v1 *frame = nullptr;
    static bool good(uint32_t f) { return f == WL_SHM_FORMAT_XRGB8888 || f == WL_SHM_FORMAT_ARGB8888 || f == WL_SHM_FORMAT_XBGR8888 || f == WL_SHM_FORMAT_ABGR8888; }
    Keep() {
        clock.start(); again.setSingleShot(true); again.setInterval(Every); connect(&again, &QTimer::timeout, this, [this] { ask(); }); begin.setSingleShot(true); begin.setInterval(600); connect(&begin, &QTimer::timeout, this, [this] { open(); });   // po animacjach zmiany pulpitu
    }
    void run(bool on) { if (!on) { begin.stop(); stop(); } else if (!ses && !begin.isActive()) begin.start(); }
    void mark(bool full) { if (!full) seen = -1; else if (seen < 0) seen = clock.elapsed(); }
    QImage shot() const {   // najnowszy obraz sprzed co najmniej 3 s; gdy pulpit widać krócej, najstarszy
        const qint64 t = seen < 0 ? clock.elapsed() : seen; const Buf *b = nullptr, *old = nullptr; for (auto &x : buf) if (x.b && x.at >= 0) { if (x.at <= t - Ago && (!b || x.at > b->at)) b = &x; if (x.at <= t - 100 && (!old || x.at < old->at)) old = &x; }
        if (!b) b = old;
        return b ? QImage(b->mem, int(w), int(h), fmt == WL_SHM_FORMAT_XRGB8888 || fmt == WL_SHM_FORMAT_ARGB8888 ? QImage::Format_RGB32 : QImage::Format_RGBX8888).copy() : QImage();
    }
private:
    void drop() { if (frame) ext_image_copy_capture_frame_v1_destroy(frame); frame = nullptr; cur = -1; }
    void release() { drop(); for (auto &x : buf) { if (x.b) wl_buffer_destroy(x.b); if (x.mem) munmap(x.mem, x.len); x = {}; } w = h = 0; }
    void stop() { again.stop(); if (!ses) return; release(); ext_image_copy_capture_session_v1_destroy(ses); ses = nullptr; wl_display_flush(display()); }
    void open() {
        auto s = qApp->primaryScreen(); auto n = s ? s->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr; if (ses || !n || !display()) return;
        if (!tried) {
            tried = true; static const wl_registry_listener reg = {[](void *d, wl_registry *r, uint32_t id, const char *i, uint32_t) {
                auto k = static_cast<Keep *>(d); if (!strcmp(i, "wl_shm")) k->shm = static_cast<wl_shm *>(wl_registry_bind(r, id, &wl_shm_interface, 1));
                else if (!strcmp(i, ext_output_image_capture_source_manager_v1_interface.name)) k->srcs = static_cast<ext_output_image_capture_source_manager_v1 *>(wl_registry_bind(r, id, &ext_output_image_capture_source_manager_v1_interface, 1));
                else if (!strcmp(i, ext_image_copy_capture_manager_v1_interface.name)) k->man = static_cast<ext_image_copy_capture_manager_v1 *>(wl_registry_bind(r, id, &ext_image_copy_capture_manager_v1_interface, 1)); }, [](void *, wl_registry *, uint32_t) {}};
            wl_registry_add_listener(wl_display_get_registry(display()), &reg, this); wl_display_roundtrip(display());
        }
        if (!shm || !srcs || !man) return;
        auto src = ext_output_image_capture_source_manager_v1_create_source(srcs, n->output()); ses = ext_image_copy_capture_manager_v1_create_session(man, src, 0); ext_image_capture_source_v1_destroy(src);
        static const ext_image_copy_capture_session_v1_listener l = {
            [](void *d, ext_image_copy_capture_session_v1 *, uint32_t a, uint32_t b) { auto k = static_cast<Keep *>(d); k->nw = a; k->nh = b; k->nfmt = 0; },
            [](void *d, ext_image_copy_capture_session_v1 *, uint32_t f) { auto k = static_cast<Keep *>(d); if (good(f) && !good(k->nfmt)) k->nfmt = f; },
            [](void *, ext_image_copy_capture_session_v1 *, wl_array *) {}, [](void *, ext_image_copy_capture_session_v1 *, uint32_t, wl_array *) {},
            [](void *d, ext_image_copy_capture_session_v1 *) { auto k = static_cast<Keep *>(d); if (k->nw != k->w || k->nh != k->h || k->nfmt != k->fmt) { k->release(); k->w = k->nw; k->h = k->nh; k->fmt = k->nfmt; } k->ask(); },
            [](void *d, ext_image_copy_capture_session_v1 *) { static_cast<Keep *>(d)->stop(); }};
        ext_image_copy_capture_session_v1_add_listener(ses, &l, this); wl_display_flush(display());
    }
    bool memory(Buf &x) {
        if (x.b) return true; x.len = size_t(w) * h * 4; const int fd = memfd_create("rosway-desk", MFD_CLOEXEC); if (fd < 0) return false; if (ftruncate(fd, off_t(x.len))) { ::close(fd); return false; }
        auto m = mmap(nullptr, x.len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if (m == MAP_FAILED) { ::close(fd); return false; } x.mem = static_cast<uchar *>(m);
        auto pool = wl_shm_create_pool(shm, fd, int(x.len)); x.b = wl_shm_pool_create_buffer(pool, 0, int(w), int(h), int(w) * 4, fmt); wl_shm_pool_destroy(pool); ::close(fd); return true;
    }
    void ask() {
        if (!ses || frame || !w || !h || !good(fmt)) return; int i = 0; for (int k = 1; k < Count; k++) if (buf[k].at < buf[i].at) i = k; if (!memory(buf[i])) return; buf[i].at = -1; cur = i;   // najstarszy; nowsze zostają
        frame = ext_image_copy_capture_session_v1_create_frame(ses);
        static const ext_image_copy_capture_frame_v1_listener l = {[](void *, ext_image_copy_capture_frame_v1 *, uint32_t) {}, [](void *, ext_image_copy_capture_frame_v1 *, int32_t, int32_t, int32_t, int32_t) {}, [](void *, ext_image_copy_capture_frame_v1 *, uint32_t, uint32_t, uint32_t) {},
            [](void *d, ext_image_copy_capture_frame_v1 *) { auto k = static_cast<Keep *>(d); k->buf[k->cur].at = k->clock.elapsed(); k->drop(); k->again.start(); }, [](void *d, ext_image_copy_capture_frame_v1 *, uint32_t) { auto k = static_cast<Keep *>(d); k->drop(); k->again.start(); }};
        ext_image_copy_capture_frame_v1_add_listener(frame, &l, this); ext_image_copy_capture_frame_v1_attach_buffer(frame, buf[i].b); ext_image_copy_capture_frame_v1_damage_buffer(frame, 0, 0, int(w), int(h)); ext_image_copy_capture_frame_v1_capture(frame); wl_display_flush(display());
    }
};

// ---- przejście przez czerń, gdy program na pełnym ekranie dostaje własny pulpit i gdy wraca z niego do zwykłego okna: zastyga obraz sprzed zmiany, gaśnie, w ciemności zmienia się pulpit i wraca obraz
struct Dark : QWidget {
    QVariantAnimation a; double k = 0; bool armed = false, begun = false, lifting = false; QImage shot;
    Dark(QScreen *s) {   // czeka przezroczysta, żeby obraz pojawił się od razu, bez tworzenia powierzchni
        setAttribute(Qt::WA_DeleteOnClose); setAttribute(Qt::WA_TranslucentBackground); setWindowFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput); resize(s->size()); winId(); windowHandle()->setScreen(s); auto l = LW::get(windowHandle()); l->setLayer(LW::LayerOverlay); l->setScope("desk-dark");
        l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        connect(&a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { k = v.toDouble(); if (k >= 1) shot = {}; update(); }); connect(&a, &QVariantAnimation::finished, this, [this] { if (lifting) close(); });
        show();
    }
    void start(const QImage &i) { shot = i; armed = true; QTimer::singleShot(5000, this, [this] { lift(); }); if (isVisible() && windowHandle()->isExposed()) repaint(); else update(); }   // ekran nigdy nie zostaje czarny
    void run(double to, int ms, QEasingCurve::Type e) { a.stop(); a.setStartValue(k); a.setEndValue(to); a.setDuration(ms); a.setEasingCurve(e); a.start(); }
    void lift() { if (lifting) return; lifting = begun = true; run(0, 450, QEasingCurve::InOutQuad); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setCompositionMode(QPainter::CompositionMode_Source); if (!shot.isNull() && !lifting) { p.drawImage(rect(), shot); p.setCompositionMode(QPainter::CompositionMode_SourceOver); } p.fillRect(rect(), QColor(0, 0, 0, qRound(255 * k)));
        if (armed && !begun) { begun = true; QTimer::singleShot(0, this, [this] { if (!lifting) run(1, shot.isNull() ? 200 : 280, shot.isNull() ? QEasingCurve::OutQuad : QEasingCurve::InOutQuad); }); }   // dopiero gdy warstwa jest na ekranie
    }
};
QPointer<Dark> g_dark;

struct Desks : QObject {
    QList<Space> order; int active = 0; QHash<Toplevel *, int> at; QSet<Toplevel *> skip; std::function<void()> changed; std::function<QPixmap()> wall; QTimer settle; bool busy = false, ready = false; Keep keep;
    struct Ws { ext_workspace_handle_v1 *h; int slot = 0; bool on = false; }; QList<Ws *> ws; ext_workspace_manager_v1 *man = nullptr;

    // ---- labwc
    static void state(void *d, ext_workspace_handle_v1 *, uint32_t s) { static_cast<Ws *>(d)->on = s & EXT_WORKSPACE_HANDLE_V1_STATE_ACTIVE; }
    static void name(void *d, ext_workspace_handle_v1 *, const char *n) { static const QRegularExpression r("(\\d+)$"); if (auto m = r.match(QString::fromUtf8(n)); m.hasMatch()) static_cast<Ws *>(d)->slot = m.captured(1).toInt(); }
    bool attach() {
        static const wl_registry_listener reg = {[](void *d, wl_registry *r, uint32_t n, const char *i, uint32_t) { if (!strcmp(i, ext_workspace_manager_v1_interface.name)) static_cast<Desks *>(d)->man = static_cast<ext_workspace_manager_v1 *>(wl_registry_bind(r, n, &ext_workspace_manager_v1_interface, 1)); }, [](void *, wl_registry *, uint32_t) {}};
        static const ext_workspace_group_handle_v1_listener grp = {[](void *, ext_workspace_group_handle_v1 *, uint32_t) {}, [](void *, ext_workspace_group_handle_v1 *, wl_output *) {}, [](void *, ext_workspace_group_handle_v1 *, wl_output *) {},
            [](void *, ext_workspace_group_handle_v1 *, ext_workspace_handle_v1 *) {}, [](void *, ext_workspace_group_handle_v1 *, ext_workspace_handle_v1 *) {}, [](void *, ext_workspace_group_handle_v1 *g) { ext_workspace_group_handle_v1_destroy(g); }};
        static const ext_workspace_handle_v1_listener one = {[](void *, ext_workspace_handle_v1 *, const char *) {}, name, [](void *, ext_workspace_handle_v1 *, wl_array *) {}, state, [](void *, ext_workspace_handle_v1 *, uint32_t) {},
            [](void *d, ext_workspace_handle_v1 *h) { auto w = static_cast<Ws *>(d); self->ws.removeAll(w); ext_workspace_handle_v1_destroy(h); delete w; }};
        static const ext_workspace_manager_v1_listener mgr = {[](void *, ext_workspace_manager_v1 *, ext_workspace_group_handle_v1 *g) { ext_workspace_group_handle_v1_add_listener(g, &grp, nullptr); },
            [](void *d, ext_workspace_manager_v1 *, ext_workspace_handle_v1 *h) { auto w = new Ws{h}; static_cast<Desks *>(d)->ws << w; ext_workspace_handle_v1_add_listener(h, &one, w); },
            [](void *d, ext_workspace_manager_v1 *) { static_cast<Desks *>(d)->done(); }, [](void *d, ext_workspace_manager_v1 *) { static_cast<Desks *>(d)->man = nullptr; }};
        if (!display()) return false; auto r = wl_display_get_registry(display()); wl_registry_add_listener(r, &reg, this); wl_display_roundtrip(display()); if (!man) return false;
        ext_workspace_manager_v1_add_listener(man, &mgr, this); wl_display_roundtrip(display()); return true;
    }
    static inline Desks *self = nullptr;
    void done() {
        int now = 0; for (auto w : ws) if (w->on) now = w->slot; if (!now || now == active) return; active = now;
        if (ready && index(now) < 0) order << Space{now};   // pulpit wybrany poza powłoką
        if (ready) { save(); if (changed) changed(); settle.start(120); }
    }
    void go(int slot) { if (!man) return; for (auto w : ws) if (w->slot == slot) { ext_workspace_handle_v1_activate(w->h); ext_workspace_manager_v1_commit(man); wl_display_flush(display()); return; } }
    // aktywne okno na miejsce n (i za nim, gdy follow) albo wszystkie okna bieżącego pulpitu na miejsce n
    enum Key { Follow, Leave, All };
    static void press(Key k, int n) {
        QStringList a{"-M", "logo", "-M", "ctrl", "-M", "alt"}; if (k != Follow) a << "-M" << "shift"; a << "-k" << (k == All ? "Greek_" + greek(n) : QString("XF86Launch%1").arg(QChar(kKeys[n - 1])));
        if (k != Follow) a << "-m" << "shift"; QProcess::startDetached("wtype", a << "-m" << "alt" << "-m" << "ctrl" << "-m" << "logo");
    }
    static QString greek(int n) { static const char *g[] = {"alpha", "beta", "gamma", "delta", "epsilon", "zeta", "eta", "theta", "iota", "kappa", "lamda", "mu", "nu", "xi", "omicron", "pi"}; return g[n - 1]; }
    static void configure() {
        QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return; QString s = f.readAll(); f.close(); const QString was = s;
        s.replace("<desktops number=\"1\"/>", QString("<desktops number=\"%1\"><popupTime>0</popupTime></desktops>").arg(kSlots));   // własny wpis użytkownika zostaje
        s.replace(QRegularExpression("<keybind key=\"A-Super_L\"><action name=\"Execute\" command=\"rosway desks\"/></keybind>\\s*<keybind key=\"W-Alt_L\">(<action name=\"Execute\" command=\"rosway desks\"/></keybind>)"), "<keybind key=\"W-Tab\">\\1");   // pierwszy skrót podglądu
        const int at = s.lastIndexOf("</keyboard>"); if (at >= 0 && !s.contains("\"rosway desks\"")) {
            auto exec = [](const char *k, const char *c) { return QString("\n    <keybind key=\"%1\"><action name=\"Execute\" command=\"rosway %2\"/></keybind>").arg(k, c); };
            QString k = exec("W-Tab", "desks") + exec("W-C-Left", "desk-prev") + exec("W-C-Right", "desk-next");
            for (int n = 1; n <= kSlots; n++) k += QString("\n    <keybind key=\"W-C-A-XF86Launch%1\" overrideInhibition=\"yes\"><action name=\"SendToDesktop\" to=\"%2\" follow=\"yes\"/></keybind><keybind key=\"W-C-A-S-XF86Launch%1\"><action name=\"SendToDesktop\" to=\"%2\" follow=\"no\"/></keybind>"
                "<keybind key=\"W-C-A-S-Greek_%3\" overrideInhibition=\"yes\"><action name=\"ForEach\"><query desktop=\"current\"/><then><action name=\"SendToDesktop\" to=\"%2\" follow=\"no\"/></then></action></keybind>").arg(QChar(kKeys[n - 1])).arg(n).arg(greek(n));
            int b = at; while (b > 0 && s[b - 1].isSpace()) b--; s.insert(b, k);
        }
        if (s == was) return; QSaveFile o(f.fileName()); if (!o.open(QIODevice::WriteOnly)) return; o.write(s.toUtf8()); if (o.commit()) QProcess::startDetached("labwc", {"--reconfigure"});
    }

    // ---- stan
    int index(int slot) const { for (int i = 0; i < order.size(); i++) if (order[i].slot == slot) return i; return -1; }
    int freeSlot() const { for (auto w : ws) if (w->slot && w->slot <= kSlots && index(w->slot) < 0 && std::find(at.cbegin(), at.cend(), w->slot) == at.cend()) return w->slot; return 0; }
    int home(int want, int but) const { if (int i = index(want); i >= 0 && want != but && !order[i].full) return want; int k = index(but); for (int d = 1; d < order.size() + 1; d++) for (int i : {k - d, k + d}) if (i >= 0 && i < order.size() && !order[i].full) return order[i].slot; return 0; }
    QString title(int i) const { if (order[i].full) return order[i].win ? order[i].win->title : QString(); int n = 0; for (int k = 0; k <= i; k++) n += !order[k].full; return TR("Pulpit %1").arg(n); }
    int of(Toplevel *t) const { return at.value(t, active); }

    // powłoka bywa uruchamiana ponownie w trakcie sesji: układ czeka w katalogu sesji, a okna rozpoznaje po programie i tytule
    static QString path() { return qEnvironmentVariable("XDG_RUNTIME_DIR") + "/rosway-desks-" + qEnvironmentVariable("LABWC_PID"); }
    QByteArray last;
    void save() {
        if (!ready || !Toplevels::first) return; QJsonArray o, w; for (auto &s : order) { QJsonObject j{{"slot", s.slot}, {"full", s.full}, {"from", s.from}}; if (s.win) j["win"] = int(Toplevels::first->list.indexOf(s.win)); o << j; }
        for (auto t : Toplevels::first->list) w << QJsonObject{{"app", t->appId}, {"title", t->title}, {"slot", of(t)}};
        const QByteArray b = QJsonDocument(QJsonObject{{"order", o}, {"windows", w}}).toJson(QJsonDocument::Compact); if (b == last) return; last = b; QSaveFile f(path()); if (f.open(QIODevice::WriteOnly)) { f.write(b); f.commit(); }
    }
    void load() {
        QFile f(path()); QJsonObject j; if (f.open(QIODevice::ReadOnly)) j = QJsonDocument::fromJson(f.readAll()).object(); auto w = j["windows"].toArray(); QHash<int, Toplevel *> old; auto l = Toplevels::first->list;
        for (int pass = 0; pass < 2; pass++) for (int i = w.size() - 1; i >= 0; i--) { if (old.contains(i)) continue; auto o = w[i].toObject(); for (auto t : l) if (!at.contains(t) && t->appId == o["app"].toString() && (pass || t->title == o["title"].toString())) { at[t] = o["slot"].toInt(); old[i] = t; break; } }
        for (auto v : j["order"].toArray()) { auto o = v.toObject(); Space s{o["slot"].toInt(), o["full"].toBool(), old.value(o["win"].toInt(-1)), o["from"].toInt()}; if (s.slot && index(s.slot) < 0) order << s; }
        if (index(active) < 0) order << Space{active}; bool any = false; for (auto &s : order) any |= !s.full; if (!any) order.prepend(Space{freeSlot()});
    }

    // ---- kolejne kroki przenoszenia: każdy czeka na warunek (albo upływ czasu) i dopiero wtedy rusza następny
    struct Step { std::function<void()> act; std::function<bool()> until; int ms; }; QList<Step> steps; QTimer pump; QElapsedTimer since; bool acted = false;
    void add(std::function<void()> a, int ms, std::function<bool()> u = {}) { steps << Step{a, u, ms}; busy = true; if (!pump.isActive()) { acted = false; pump.start(10); } }
    void tick() {
        while (!steps.isEmpty()) {
            if (!acted) { acted = true; since.start(); auto a = steps[0].act; if (a) a(); if (steps.isEmpty()) break; }
            if (!(steps[0].until ? steps[0].until() || since.elapsed() > steps[0].ms : since.elapsed() >= steps[0].ms)) return; steps.removeFirst(); acted = false;
        }
        pump.stop(); busy = false; save(); settle.start(120); if (changed) changed();
    }

    // ---- pełny ekran
    static bool separate() { return cfg().value("desks/fullscreen", true).toBool() && qApp->screens().size() == 1; }   // pulpit labwc obejmuje wszystkie ekrany: przy kilku zniknęłyby okna z pozostałych
    Toplevel *fresh() const {   // program na pełnym ekranie, który nie ma jeszcze swojego pulpitu
        if (ready && separate()) for (auto t : Toplevels::first->list) if (t->ready && t->full && t->active && !t->minimized && !t->child && !skip.contains(t) && !isDocked(t) && std::none_of(order.begin(), order.end(), [&](const Space &s) { return s.win == t; })) return t;
        return nullptr;
    }
    void watch() { bool any = false; if (Toplevels::first) for (auto t : Toplevels::first->list) any |= t->full && !t->minimized && (isDocked(t) || of(t) == active); const bool on = ready && man && separate() && animationsOn() && !any; keep.run(on);
        if (g_dark && !g_dark->armed && !on) g_dark->close(); else if (on && !g_dark && qApp->primaryScreen()) g_dark = new Dark(qApp->primaryScreen()); }
    void look() {
        if (!ready || !Toplevels::first) return; if (busy) return; auto &l = Toplevels::first->list;
        at.removeIf([&](auto i) { return !l.contains(i.key()); }); skip.removeIf([&](Toplevel *t) { return !l.contains(t) || !t->full; });
        for (auto t : l) if (t->ready && (!at.contains(t) || (t->active && !t->minimized && !isDocked(t)))) at[t] = active;
        for (auto &s : order) if (s.full && (!s.win || !s.win->full)) {
            if (s.slot != active) { if (!s.win && std::find(at.cbegin(), at.cend(), s.slot) == at.cend()) { order.removeAt(index(s.slot)); if (changed) changed(); return look(); } continue; }   // okno w tle poczeka, aż ktoś do niego wróci
            return leave(s);
        }
        for (auto &s : order) if (s.full && s.win && s.win->minimized && s.slot == active) { go(home(s.from, s.slot)); break; }   // po zminimalizowaniu nie zostaje pusty pulpit
        if (auto t = fresh()) return enter(t);
        watch();   // dopiero teraz: przed przeniesieniem programu obraz jest jeszcze potrzebny
        save();
    }
    bool shrunk() const { for (auto &s : order) if (s.full && s.slot == active && s.win && !s.win->full) return true; return false; }   // program właśnie wyszedł z pełnego ekranu
    bool darken(const QImage &shot = {}) { if (!animationsOn() || !qApp->primaryScreen()) return false; add([shot] { if (g_dark && (g_dark->armed || g_dark->lifting)) g_dark->close(); if (!g_dark || g_dark->armed || g_dark->lifting) g_dark = new Dark(qApp->primaryScreen()); g_dark->start(shot); }, 700, [] { return !g_dark || g_dark->k >= 1; }); return true; }
    void lighten() { add([this] { if (g_dark) g_dark->lift(); QTimer::singleShot(700, this, [this] { if (!busy) watch(); }); }, 0); }   // potem czeka już następna warstwa
    void enter(Toplevel *w) {
        const int n = freeSlot(), from = active; if (!n) { skip << w; return; } QPointer<Toplevel> t = w; order.insert(index(active) + 1, Space{n, true, t, from});
        const bool dark = darken(keep.shot());
        if (dark) add([this, t, n] { if (!t || !t->full) { steps.clear(); order.removeAt(index(n)); if (g_dark) g_dark->lift(); } }, 0);   // jednak nie został na pełnym ekranie
        add([n] { press(Follow, n); }, 900, [this, n] { return active == n; });
        add([this, t, n] { if (active != n) { order.removeAt(index(n)); if (t) skip << t; } else if (t) at[t] = n; }, dark ? 250 : 0);   // w ciemności program rysuje się już na swoim pulpicie
        if (dark) lighten(); tick();
    }
    void leave(const Space &s) {
        const int n = s.slot, to = home(s.from, n); QPointer<Toplevel> t = s.win; if (!to) { order[index(n)].full = false; return; }
        const bool dark = t && !t->minimized && darken(); if (dark) add([this, t] { if (t && t->full) { steps.clear(); if (g_dark) g_dark->lift(); } }, 0);   // zdążył wrócić na pełny ekran (gra zmienia rozdzielczość): zostaje u siebie
        const bool any = std::find(at.cbegin(), at.cend(), n) != at.cend(); if (any) add([to] { press(All, to); }, 130);
        add([this, t, n, to] { for (auto &v : at) if (v == n) v = to; if (t && !t->minimized) t->raise(); else go(to); }, 500, [this, to] { return active == to; });
        add([this, n, to] { if (active != to) go(to); if (int i = index(n); i >= 0) order.removeAt(i); }, dark ? 200 : 60); if (dark) lighten();
    }

    // ---- polecenia
    int create() { const int n = freeSlot(); if (n) { order << Space{n}; save(); if (changed) changed(); } return n; }
    void close(int slot) {
        const int i = index(slot), to = home(0, slot), was = active; if (busy || i < 0 || order[i].full || !to) return; const bool any = std::find(at.cbegin(), at.cend(), slot) != at.cend();
        if (any) { if (active != slot) add([this, slot] { go(slot); }, 400, [this, slot] { return active == slot; }); add([to] { press(All, to); }, 130); }
        add([this, slot, to, was] { for (auto &v : at) if (v == slot) v = to; order.removeAt(index(slot)); go(was == slot ? to : was); }, 400, [this, slot] { return active != slot; });
    }
    void send(Toplevel *w, int slot) {   // okno z bieżącego pulpitu; wołający oddał już klawiaturę
        QPointer<Toplevel> t = w; if (busy || !t || of(w) == slot) return; add([t] { if (t) t->raise(); }, 500, [t] { return !t || t->active; });
        add([t, slot] { if (t && t->active) press(Leave, slot); }, 130); add([this, t, slot] { if (t && !t->active) at[t] = slot; }, 0);
    }
    void step(int d);

    Desks() {
        self = this; settle.setSingleShot(true); settle.setInterval(120); connect(&settle, &QTimer::timeout, this, [this] { look(); }); connect(&pump, &QTimer::timeout, this, [this] { tick(); });
        if (!attach()) return; configure();
        // połączone przed paskiem zadań: liczy się każda klatka, zanim program pokaże się na pełnym ekranie
        if (Toplevels::first) connect(Toplevels::first, &Toplevels::changed, this, [this] { if (!ready) return; const bool f = fresh(); keep.mark(f); if (f && !busy) { settle.stop(); return look(); } settle.start(!busy && shrunk() ? 30 : 120); });
        auto begin = [this] { if (ready || !Toplevels::first || !active) return; load(); ready = true; look(); if (changed) changed(); };
        QTimer::singleShot(700, this, begin);   // lista okien i pula pulpitów z rc.xml są już na miejscu
    }
};
Desks *g = nullptr;

double ease(double t) { t = qBound(0., t, 1.); return 1 - std::pow(1 - t, 4); }

QElapsedTimer g_quiet;   // podgląd zniknął, a wskaźnik stoi w rogu: bez ponownego otwierania
bool corner() { return cfg().value("desks/corner", true).toBool(); }

// ---- podgląd
struct Overview : QWidget {
    struct Win { QPointer<Toplevel> t; int slot; QImage img; QPixmap pic; QSize size; QRectF from, to, now; bool asked = false; double seen = 0; };
    QList<Win> wins; QPixmap wall; LW *ls; QElapsedTimer moving, opening; double open = 0, base = 0; bool closing = false; int round, liveAt = 0; QTimer live; static inline int rounds = 0;
    QPointF mouse{-1, -1}, grabAt; int held = -1, hot = -1; bool dragging = false; QPointer<Toplevel> chosen; std::function<void()> after; QFont fn;

    Overview(QScreen *s) : fn(font()) {
        setAttribute(Qt::WA_DeleteOnClose); setAttribute(Qt::WA_TranslucentBackground); setWindowFlag(Qt::FramelessWindowHint); setMouseTracking(true); setWindowTitle(TR("Pulpity")); resize(s->size()); winId(); windowHandle()->setScreen(s);
        ls = LW::get(windowHandle()); ls->setLayer(LW::LayerOverlay); ls->setScope("desks"); ls->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); ls->setExclusiveZone(-1); ls->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
        fn.setPixelSize(13); wall = g->wall ? g->wall() : QPixmap(); round = 0x80000 | (++rounds & 0x7ffff);
        thumbSink([this](uint32_t n, QImage im) { got(n, im); }); gather(); opening.start(); live.setInterval(80); connect(&live, &QTimer::timeout, this, [this] { if (closing || wins.isEmpty()) return; liveAt = (liveAt + 1) % wins.size(); ask(liveAt); }); live.start(); show();
    }
    ~Overview() override { thumbSink({}); g_quiet.start(); }

    // ---- układ
    QRectF area() const { const double t = strip().bottom() + 34; return QRectF(50, t, width() - 100, height() - t - 56); }
    double thumbH() const { const double w = width(), r = w / qMax(1, height()); const int n = g->order.size(); double h = qBound(54., height() * .115, 150.); return qMin(h, (w - 220 - (n - 1) * 22.) / n / r); }
    QRectF strip() const { return QRectF(0, 0, width(), 26 + thumbH() + 38); }
    QRectF desk(int i) const { const int n = g->order.size(); const double h = thumbH(), w = h * width() / qMax(1, height()), x = (width() - n * w - (n - 1) * 22) / 2; return QRectF(x + i * (w + 22), 24, w, h); }
    QRectF plus() const { const double z = 44; return QRectF(width() - z - 30, 24 + thumbH() / 2 - z / 2, z, z); }
    QRectF cross(int i) const { const QRectF d = desk(i); return QRectF(d.x() - 9, d.y() - 9, 22, 22); }
    // okna w rzędach, w jednej skali: wybierana jest liczba rzędów, przy której są największe
    static QList<QRectF> spread(const QList<QSizeF> &z, QRectF a, double gap, double most) {
        QList<QRectF> best; double top = 0; const int n = z.size(); if (!n) return best;
        for (int rows = 1; rows <= n; rows++) {
            const int per = (n + rows - 1) / rows; if (per * (rows - 1) >= n) continue; double k = most, sum = 0; QList<double> W, H;
            for (int r = 0; r < rows; r++) { double w = 0, h = 0; int c = 0; for (int i = r * per; i < qMin(n, (r + 1) * per); i++, c++) { w += z[i].width(); h = qMax(h, z[i].height()); } W << w; H << h; sum += h; if (w > 0) k = qMin(k, (a.width() - (c - 1) * gap) / w); }
            if (sum > 0) k = qMin(k, (a.height() - (rows - 1) * gap) / sum); if (k <= top) continue; top = k; best.clear(); double y = a.y() + (a.height() - sum * k - (rows - 1) * gap) / 2;
            for (int r = 0; r < rows; r++) { const int c = qMin(n, (r + 1) * per) - r * per; double x = a.x() + (a.width() - W[r] * k - (c - 1) * gap) / 2; for (int i = r * per; i < r * per + c; i++) { best << QRectF(x, y + (H[r] - z[i].height()) * k / 2, z[i].width() * k, z[i].height() * k); x += z[i].width() * k + gap; } y += H[r] * k + gap; }
        }
        return best;
    }
    static QSizeF sizeOf(const Win &w, QSize scr) { return w.size.isEmpty() ? QSizeF(scr) * .5 : QSizeF(w.size); }
    void gather() {
        QList<Win> l; for (auto t : Toplevels::first->list) {
            if (!t->ready || t->minimized || t->child || isDocked(t)) continue; Win w{t, g->of(t)}; for (auto &o : wins) if (o.t == t) { w = o; w.slot = g->of(t); if (w.slot != g->active) w.now = {}; } l << w; }
        wins = l; for (int i = 0; i < wins.size(); i++) if (wins[i].img.isNull()) { wins[i].asked = false; ask(i); } place();
    }
    void place() {
        QList<int> id; QList<QSizeF> z; for (int i = 0; i < wins.size(); i++) if (wins[i].slot == g->active) { id << i; z << sizeOf(wins[i], size()); }
        auto r = spread(z, area(), 34, .92); for (int k = 0; k < id.size(); k++) { auto &w = wins[id[k]]; const QRectF big(r[k].center() - QPointF(r[k].width(), r[k].height()) * .56, r[k].size() * 1.12); w.from = w.now.isNull() ? big : w.now; if (w.now.isNull()) w.seen = 0; w.to = r[k]; w.now = w.from; }
        moving.start(); hover(); update();
    }
    void ask(int i) {
        auto &w = wins[i]; if (w.asked || !w.t) return; const qreal d = devicePixelRatioF(); const QSize z = w.size.isEmpty() ? QSize(2048, 2048) : (w.slot == g->active ? w.to.size() * d : QSizeF(480, 480)).toSize().expandedTo({64, 64});   // pierwszy obraz pełny, bo z niego wynika rozmiar okna
        w.asked = thumbAsk(w.t, uint32_t(round) << 12 | uint32_t(Toplevels::first->list.indexOf(w.t) & 0xfff), z);
    }
    void got(uint32_t n, QImage im) {
        if (int(n >> 12) != round) return; auto t = Toplevels::first->list.value(n & 0xfff); for (auto &w : wins) if (w.t == t) { w.asked = false; if (im.isNull()) return; const bool first = w.size.isEmpty(); if (first) w.size = im.size(); w.img = im; w.pic = QPixmap::fromImage(im); if (first) place(); update(); return; }
    }

    // ---- rysowanie
    static void shadow(QPainter &p, const QRectF &r, double rad, double a) { p.setPen(Qt::NoPen); for (int i = 5; i > 0; i--) { p.setBrush(QColor(0, 0, 0, qRound(a * 11))); p.drawRoundedRect(r.adjusted(-i * 3, -i * 3 + 5, i * 3, i * 3 + 5), rad + i * 3, rad + i * 3); } }
    void face(QPainter &p, const Win &w, const QRectF &r) {
        if (!w.pic.isNull()) { p.drawPixmap(r, w.pic, w.pic.rect()); return; } QPainterPath b; b.addRoundedRect(r, 8, 8); p.fillPath(b, Theme::get().sys("window")); const double z = qMin(64., qMin(r.width(), r.height()) * .5); if (w.t) w.t->icon().paint(&p, QRectF(r.center() - QPointF(z, z) / 2, QSizeF(z, z)).toRect());   // labwc bez łatki AtomDE nie daje obrazów okien
    }
    void mini(QPainter &p, int i) {
        const auto &s = g->order[i]; const QRectF r = desk(i); const bool on = s.slot == g->active, over = r.contains(mouse); QPainterPath c; c.addRoundedRect(r, 9, 9); shadow(p, r, 9, .8); p.save(); p.setClipPath(c); p.fillRect(r, Qt::black); if (!wall.isNull()) p.drawPixmap(r, wall, wall.rect());
        QList<int> id; QList<QSizeF> z; for (int k = 0; k < wins.size(); k++) if (wins[k].slot == s.slot && !(dragging && k == held)) { id << k; z << sizeOf(wins[k], size()); }
        if (s.full) { for (int k : id) if (wins[k].t == s.win) face(p, wins[k], r); } else { auto q = spread(z, r.adjusted(8, 8, -8, -8), 5, r.width() / qMax(1, width()) * 1.0); for (int k = 0; k < id.size(); k++) face(p, wins[id[k]], q[k]); }
        p.restore(); const bool drop = dragging && over && !s.full; p.setBrush(Qt::NoBrush); if (on || drop) { p.setPen(QPen(drop ? QColor(0x4c, 0xc2, 0xff) : QColor(Qt::white), 3)); p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), 11, 11); } else { p.setPen(QPen(QColor(255, 255, 255, over ? 150 : 60), 1)); p.drawRoundedRect(r, 9, 9); }
        QFont f = fn; f.setWeight(on ? QFont::DemiBold : QFont::Normal); p.setFont(f); p.setPen(QColor(255, 255, 255, on ? 255 : 210)); p.drawText(QRectF(r.x() - 8, r.bottom() + 7, r.width() + 16, 20), Qt::AlignCenter | Qt::TextSingleLine, QFontMetrics(f).elidedText(g->title(i), Qt::ElideRight, int(r.width() + 16)));
        if (closable(i) && !dragging && r.adjusted(-12, -12, 4, 4).contains(mouse)) { const QRectF x = cross(i); p.setPen(QPen(QColor(255, 255, 255, 90), 1)); p.setBrush(x.contains(mouse) ? QColor(90, 90, 96) : QColor(50, 50, 54)); p.drawEllipse(x); p.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap)); const QPointF m = x.center(); p.drawLine(m - QPointF(3.5, 3.5), m + QPointF(3.5, 3.5)); p.drawLine(m - QPointF(3.5, -3.5), m + QPointF(3.5, -3.5)); }
    }
    bool closable(int i) const { int n = 0; for (auto &s : g->order) n += !s.full; return n > 1 && !g->order[i].full; }
    void paintEvent(QPaintEvent *) override {
        const bool anim = animationsOn(); const double t = anim ? opening.elapsed() / (closing ? 220. : 300.) : 1, k = ease(t), m = anim ? ease(moving.elapsed() / 320.) : 1; open = closing ? base * (1 - k) : base + (1 - base) * k;
        QPainter p(this); p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform); p.setCompositionMode(QPainter::CompositionMode_Source); p.fillRect(rect(), Qt::transparent); p.setCompositionMode(QPainter::CompositionMode_SourceOver); p.setOpacity(open);
        if (wall.isNull()) p.fillRect(rect(), QColor(30, 34, 42)); else p.drawPixmap(rect(), wall); p.fillRect(rect(), QColor(0, 0, 0, 70));
        for (int i = 0; i < wins.size(); i++) if (wins[i].slot == g->active && !(dragging && i == held)) {
            auto &w = wins[i]; w.now = QRectF(w.from.topLeft() + (w.to.topLeft() - w.from.topLeft()) * m, w.from.size() + (w.to.size() - w.from.size()) * m); w.seen = qMax(w.seen, m); QRectF r = w.now; p.setOpacity(open * w.seen);
            if (closing && w.t == chosen && w.t && (w.t->maximized || w.t->full)) { const QRectF all = rect(); r = QRectF(w.to.topLeft() + (all.topLeft() - w.to.topLeft()) * k, w.to.size() + (all.size() - w.to.size()) * k); }
            shadow(p, r, 10, 1); face(p, w, r);
            if (i == hot && !closing) { p.setBrush(Qt::NoBrush); p.setPen(QPen(QColor(0x4c, 0xc2, 0xff), 4)); p.drawRoundedRect(r.adjusted(-5, -5, 5, 5), 14, 14); label(p, w, r); }
        }
        p.setOpacity(open); p.translate(0, -(1 - open) * 60); { QLinearGradient sh(0, 0, 0, strip().height()); sh.setColorAt(0, QColor(0, 0, 0, 120)); sh.setColorAt(1, QColor(0, 0, 0, 60)); p.fillRect(strip(), sh); p.fillRect(QRectF(0, strip().bottom(), width(), 1), QColor(255, 255, 255, 28)); }
        for (int i = 0; i < g->order.size(); i++) mini(p, i);
        { const QRectF r = plus(); const bool o = r.contains(mouse); QLinearGradient gl(r.topLeft(), r.bottomLeft()); gl.setColorAt(0, QColor(255, 255, 255, o ? 110 : 70)); gl.setColorAt(1, QColor(255, 255, 255, o ? 70 : 34)); p.setBrush(gl); p.setPen(QPen(dragging && o ? QColor(0x4c, 0xc2, 0xff) : QColor(255, 255, 255, 120), dragging && o ? 3 : 1)); p.drawEllipse(r); p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap)); const QPointF c = r.center(); p.drawLine(c - QPointF(8, 0), c + QPointF(8, 0)); p.drawLine(c - QPointF(0, 8), c + QPointF(0, 8)); }
        p.resetTransform(); if (dragging && held >= 0) { auto &w = wins[held]; const double q = qBound(.16, (mouse.y() - 24) / qMax(1., area().y() + 60), 1.); const QSizeF z = w.to.size() * q; const QRectF r(mouse - QPointF(grabAt.x() * z.width(), grabAt.y() * z.height()), z); w.now = r; p.setOpacity(.93); shadow(p, r, 10, 1.4); face(p, w, r); }
        if (t < 1 || m < 1) update(); else if (closing && !ended) { ended = true; QTimer::singleShot(0, this, [this] { hide(); if (after) after(); QWidget::close(); }); }
    }
    bool ended = false;
    void label(QPainter &p, const Win &w, const QRectF &r) {
        if (!w.t) return; QFont f = fn; f.setPixelSize(14); f.setWeight(QFont::DemiBold); p.setFont(f); const QString s = QFontMetrics(f).elidedText(w.t->title, Qt::ElideRight, 420); const double tw = QFontMetrics(f).horizontalAdvance(s) + 54; QRectF b(r.center().x() - tw / 2, r.bottom() - 18, tw, 36); b.moveLeft(qBound(8., b.x(), qMax(8., width() - tw - 8))); b.moveBottom(qMin(b.bottom(), height() - 8.));
        p.setPen(QPen(QColor(255, 255, 255, 60), 1)); p.setBrush(QColor(28, 28, 32, 225)); p.drawRoundedRect(b, 18, 18); w.t->icon().paint(&p, QRectF(b.x() + 10, b.y() + 7, 22, 22).toRect()); p.setPen(Qt::white); p.drawText(b.adjusted(40, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, s);
    }

    // ---- obsługa
    void hover() { hot = -1; if (!closing && !dragging) for (int i = 0; i < wins.size(); i++) if (wins[i].slot == g->active && wins[i].to.contains(mouse)) hot = i; }
    void finish(std::function<void()> f = {}) { if (closing) return; closing = true; after = f; base = open; opening.start(); ls->setKeyboardInteractivity(LW::KeyboardInteractivityNone); update(); }
    void pick(Toplevel *w) { QPointer<Toplevel> t = w; chosen = t; ls->setKeyboardInteractivity(LW::KeyboardInteractivityNone); finish(); QTimer::singleShot(30, qApp, [t] { if (t) t->raise(); }); }
    void visit(int i) { if (i < 0 || i >= g->order.size()) return; const int s = g->order[i].slot; g->go(s); finish(); }
    void drop() {
        const int h = held; held = -1; dragging = false; if (h < 0 || h >= wins.size() || !wins[h].t) return place(); int to = 0; if (plus().adjusted(-14, -14, 14, 14).contains(mouse)) to = g->create(); else for (int i = 0; i < g->order.size(); i++) if (desk(i).adjusted(-8, -8, 8, 8).contains(mouse) && !g->order[i].full) to = g->order[i].slot;
        if (!to || to == g->active || g->order[g->index(g->active)].full) return place(); wins[h].slot = to; place(); ls->setKeyboardInteractivity(LW::KeyboardInteractivityNone); QPointer<Toplevel> t = wins[h].t;   // skrót przenosi aktywne okno, więc na chwilę oddajemy mu klawiaturę
        QTimer::singleShot(60, this, [this, t, to] { if (t) g->send(t, to); g->add([this, self = QPointer<Overview>(this)] { if (self && !closing) ls->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive); }, 0); });
    }
    void mousePressEvent(QMouseEvent *e) override {
        mouse = e->position(); if (closing || e->button() != Qt::LeftButton) return; hover(); if (hot >= 0) { held = hot; const QRectF r = wins[hot].to; grabAt = QPointF((mouse.x() - r.x()) / r.width(), (mouse.y() - r.y()) / r.height()); from = mouse; return; }
        for (int i = 0; i < g->order.size(); i++) if (closable(i) && cross(i).contains(mouse)) { g->close(g->order[i].slot); return; }
        for (int i = 0; i < g->order.size(); i++) if (desk(i).contains(mouse)) return visit(i);
        if (plus().contains(mouse)) { g->create(); return; } if (!strip().contains(mouse)) finish();
    }
    QPointF from;
    bool away = false;   // drugie dotknięcie rogu zamyka podgląd, ale dopiero po odsunięciu od niego wskaźnika
    void mouseMoveEvent(QMouseEvent *e) override { mouse = e->position(); if (mouse.x() > 40 || mouse.y() > 40) away = true; else if (away && held < 0 && mouse.x() < 2 && mouse.y() < 2 && corner()) return finish(); if (held >= 0 && !dragging && !g->busy && (mouse - from).manhattanLength() > 8) dragging = true; hover(); update(); }
    void mouseReleaseEvent(QMouseEvent *e) override { mouse = e->position(); if (closing || e->button() != Qt::LeftButton || held < 0) return; if (dragging) return drop(); auto t = wins.value(held).t; held = -1; if (t) pick(t); }
    void leaveEvent(QEvent *) override { if (!dragging) { mouse = {-1, -1}; hover(); update(); } }
    void wheelEvent(QWheelEvent *e) override { static QElapsedTimer t; if (t.isValid() && t.elapsed() < 250) return; const int d = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x(); if (qAbs(d) < 30) return; t.start(); shift(d < 0 ? 1 : -1); }
    void shift(int d) { const int i = g->index(g->active) + d; if (!dragging && !g->busy && i >= 0 && i < g->order.size()) g->go(g->order[i].slot); }   // podgląd zostaje i pokazuje okna sąsiedniego pulpitu
    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) { case Qt::Key_Escape: if (dragging) { dragging = false; held = -1; place(); } else finish(); break; case Qt::Key_Return: case Qt::Key_Enter: finish(); break; case Qt::Key_Left: shift(-1); break; case Qt::Key_Right: shift(1); break;
        default: if (e->key() >= Qt::Key_1 && e->key() <= Qt::Key_9) visit(e->key() - Qt::Key_1); }
    }
};
QPointer<Overview> g_view;

// ---- lewy górny róg jak w KDE. Warstwa Top leży pod oknami na pełnym ekranie, więc w grach i filmach róg nie działa.
QElapsedTimer g_drag;   // okno przeciągane za belkę: puszczone w rogu przyciąga się do niego i nie otwiera podglądu
struct Corner : QWidget {
    QTimer dwell; QScreen *scr;
    Corner(QScreen *s) : scr(s) {
        setAttribute(Qt::WA_TranslucentBackground); setWindowFlag(Qt::FramelessWindowHint); setFixedSize(2, 2); winId(); windowHandle()->setScreen(s); auto l = LW::get(windowHandle()); l->setLayer(LW::LayerTop); l->setScope("desks-corner"); l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorLeft)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        dwell.setSingleShot(true); dwell.setInterval(120); connect(&dwell, &QTimer::timeout, this, [] { if (corner() && !g_view) desksCommand("desks"); }); show();
    }
    void enterEvent(QEnterEvent *) override { if (g_quiet.isValid() && g_quiet.elapsed() < 600) return; if (g_drag.isValid()) { const bool now = g_drag.elapsed() < 20000; g_drag.invalidate(); if (now) return; } dwell.start(); }
    void leaveEvent(QEvent *) override { dwell.stop(); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), QColor(0, 0, 0, 1)); }
};

// ---- przejście Win+Ctrl+strzałka: obraz opuszczanego pulpitu odsuwa się i odsłania nowy; pasek zadań stoi w miejscu
struct Slide : QWidget {
    QPixmap shot; QRegion keep; int dir; QVariantAnimation a; double k = 0;
    Slide(QScreen *s, const QPixmap &p, const QRegion &bar, int d) : shot(p), keep(bar), dir(d) {
        setAttribute(Qt::WA_DeleteOnClose); setAttribute(Qt::WA_TranslucentBackground); setWindowFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput); resize(s->size()); winId(); windowHandle()->setScreen(s); auto l = LW::get(windowHandle()); l->setLayer(LW::LayerOverlay); l->setScope("desk-slide");
        l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        a.setStartValue(0.); a.setEndValue(1.); a.setDuration(380); a.setEasingCurve(QEasingCurve::InOutCubic); connect(&a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { k = v.toDouble(); update(); }); connect(&a, &QVariantAnimation::finished, this, [this] { close(); }); show();
    }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.setCompositionMode(QPainter::CompositionMode_Source); p.fillRect(rect(), Qt::transparent); p.setClipRegion(QRegion(rect()) - keep); const int x = -dir * qRound(k * width()); p.drawPixmap(QRect(QPoint(x, 0), size()), shot); p.setCompositionMode(QPainter::CompositionMode_SourceOver); for (int i = 0; i < 24; i++) p.fillRect(dir > 0 ? x + width() + i : x - 1 - i, 0, 1, height(), QColor(0, 0, 0, 70 - i * 3)); }
};
QPointer<Slide> g_slide; bool g_shooting = false;

void Desks::step(int d) {
    const int i = index(active) + d; if (busy || i < 0 || i >= order.size()) return; const int to = order[i].slot; auto s = qApp->primaryScreen(); if (!animationsOn() || g_slide || g_shooting || !s) return go(to);
    auto dir = std::make_shared<QTemporaryDir>(qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/rosway-slide-XXXXXX"); const QString f = dir->filePath("a.ppm"); const bool full = order[i].full || order[index(active)].full; auto p = new QProcess(this); g_shooting = true;
    auto end = [=, this](bool ok) { if (!g_shooting) return; g_shooting = false; QPixmap m; if (ok) m.load(f); p->deleteLater(); if (m.isNull()) return go(to); g_slide = new Slide(s, m, full ? QRegion() : barRegion(s), d); Q_UNUSED(dir); QTimer::singleShot(60, this, [=, this] { go(to); }); QTimer::singleShot(110, g_slide, [] { if (g_slide) g_slide->a.start(); }); };
    connect(p, &QProcess::finished, this, [end](int c) { end(!c); }); connect(p, &QProcess::errorOccurred, this, [end] { end(false); }); p->start("grim", {"-t", "ppm", "-o", s->name(), f});
}
}

// przeciąganie okna: początek (rc.xml: „rosway drag”) i koniec, jeśli warstwa panelu bocznego go zauważyła (tylko poza rogiem)
void deskDrag(bool on) { if (on) g_drag.start(); else g_drag.invalidate(); }
void deskCorner() { if (g && g->ready) g->watch();   // powierzchnia rogu istnieje tylko przy włączonej opcji
    static QHash<QScreen *, Corner *> all; for (auto s : all.keys()) if (!corner() || !qApp->screens().contains(s)) delete all.take(s);
    g_quiet.start(); for (auto c : all) { c->hide(); c->show(); }   // pokazany na nowo leży nad paskiem zadań
    if (corner() && g && g->man) for (auto s : qApp->screens()) if (!s->name().isEmpty() && !all.contains(s)) all[s] = new Corner(s);
}
bool onDesk(Toplevel *t) { return !g || !g->ready || isDocked(t) || g->of(t) == g->active; }
void startDesks(std::function<QPixmap()> wall, std::function<void()> changed) {
    if (g) return; g = new Desks; g->wall = wall; g->changed = [changed] { if (changed) changed(); if (g_view && !g_view->closing && !g->busy) g_view->gather(); }; QObject::connect(qApp, &QGuiApplication::screenAdded, g, [] { deskCorner(); }); QObject::connect(qApp, &QGuiApplication::screenRemoved, g, [] { deskCorner(); });
}
void desksCommand(const QByteArray &c) {
    if (!g || !g->ready || g->ws.size() < 2) return; if (c != "desks") { if (g_view) g_view->shift(c == "desk-next" ? 1 : -1); else g->step(c == "desk-next" ? 1 : -1); return; }
    if (g_view) { g_view->finish(); return; } if (g->busy) { QTimer::singleShot(150, qApp, [] { if (!g_view && !g->busy) desksCommand("desks"); }); return; } g->look(); if (g->busy) return desksCommand(c); if (auto s = qApp->primaryScreen()) g_view = new Overview(s);
}
