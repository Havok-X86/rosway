// Blokada komputera w stylu ReactOS (msgina: IDD_LOCKED „Komputer zablokowany”, IDD_UNLOCK „Odblokowywanie komputera”).
// Ekran blokuje protokół ext-session-lock-v1: dopóki ten program nie odblokuje sesji, kompozytor nie pokaże niczego innego,
// także gdy program padnie. Okna Qt są rysowane poza ekranem (platforma offscreen) i kopiowane do buforów wl_shm.
#include "ros.h"
#include "ext-session-lock-v1-client-protocol.h"
#include <wayland-client.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon.h>
#include <security/pam_appl.h>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <pwd.h>
#include <thread>
#include <csignal>
#include <fcntl.h>
#include <QAbstractEventDispatcher>
#include <QSocketNotifier>
using namespace ros;

// ------------------------------------------------------------------ -f: rodzic kończy się dopiero po zablokowaniu ekranu
static int readyFd = -1;
static void signalReady() { if (readyFd >= 0) { char c = 'L'; (void)!write(readyFd, &c, 1); close(readyFd); readyFd = -1; } }
void lockPrefork(const QStringList &a) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    if (!a.contains("-f")) return;
    int p[2]; if (pipe(p)) return;
    pid_t pid = fork(); if (pid < 0) return;
    if (pid > 0) { close(p[1]); char c = 0; _exit(read(p[0], &c, 1) == 1 ? 0 : 1); }
    close(p[0]); readyFd = p[1]; setsid();
}

// ------------------------------------------------------------------ PAM
static int pamConv(int n, const pam_message **msg, pam_response **resp, void *data) {
    auto r = static_cast<pam_response *>(calloc(n, sizeof(pam_response))); if (!r) return PAM_BUF_ERR;
    for (int i = 0; i < n; i++) if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF || msg[i]->msg_style == PAM_PROMPT_ECHO_ON) r[i].resp = strdup(static_cast<const char *>(data));
    *resp = r; return PAM_SUCCESS;
}
static bool checkPassword(const QByteArray &user, QByteArray pw) {
    const char *svc = QFile::exists("/etc/pam.d/rosway-lock") ? "rosway-lock" : "login";
    pam_conv c{pamConv, pw.data()}; pam_handle_t *h = nullptr;
    bool ok = pam_start(svc, user.constData(), &c, &h) == PAM_SUCCESS && pam_authenticate(h, 0) == PAM_SUCCESS;
    if (h) pam_end(h, ok ? PAM_SUCCESS : PAM_AUTH_ERR);
    pw.fill(0); return ok;
}

namespace {
// Kilka buforów na ekran: kompozytor może trzymać ostatnio pokazany bufor aż do kolejnego (tak robi labwc na NVIDIA),
// więc z jednym buforem obraz zamarzał na pierwszej klatce i nie było widać wpisywanego hasła ani komunikatów.
struct Out;
struct Buf { Out *o = nullptr; wl_buffer *b = nullptr; uchar *mem = nullptr; size_t size = 0; bool busy = false; };
struct Out { Out(wl_output *o, uint32_t n) : o(o), name(n) {} wl_output *o; uint32_t name; wl_surface *s = nullptr; ext_session_lock_surface_v1 *ls = nullptr;
             int w = 0, h = 0; Buf bufs[3]; bool dirty = true; bool ready() const { return bufs[0].b; } };

class Locker : public QObject {
public:
    wl_display *d = nullptr; wl_compositor *comp = nullptr; wl_shm *shm = nullptr; wl_seat *seat = nullptr; ext_session_lock_manager_v1 *mgr = nullptr; ext_session_lock_v1 *lock = nullptr;
    wl_keyboard *kb = nullptr; wl_pointer *ptr = nullptr; wl_surface *cursorSurf = nullptr; wl_cursor_theme *ctheme = nullptr;
    xkb_context *xc = xkb_context_new(XKB_CONTEXT_NO_FLAGS); xkb_keymap *km = nullptr; xkb_state *xs = nullptr;
    QList<Out *> outs; Out *ptrOut = nullptr; QPoint ptrPos; Qt::MouseButtons buttons;
    QTimer repeat, blink, idle; uint32_t repKey = 0; int repRate = 25, repDelay = 600;
    Dialog *locked = nullptr, *unlock = nullptr; QWidget *msg = nullptr; QList<QWidget *> stack; QHash<QWidget *, QPoint> origin;
    QByteArray user; QString who; bool checking = false;

    void start() {
        passwd *pw = getpwuid(getuid()); user = pw ? QByteArray(pw->pw_name) : qgetenv("USER");
        who = pw && pw->pw_gecos && *pw->pw_gecos ? QString::fromLocal8Bit(pw->pw_gecos).section(',', 0, 0) : QString::fromLocal8Bit(user); if (who.isEmpty()) who = user;
        buildDialogs();
        d = wl_display_connect(nullptr); if (!d) { qWarning("rosway lock: brak połączenia z Wayland"); QTimer::singleShot(0, [] { qApp->exit(1); }); return; }
        static const wl_registry_listener rl = { [](void *t, wl_registry *r, uint32_t n, const char *i, uint32_t v) { static_cast<Locker *>(t)->global(r, n, i, v); },
                                                 [](void *t, wl_registry *, uint32_t n) { static_cast<Locker *>(t)->globalRemove(n); } };
        wl_registry_add_listener(wl_display_get_registry(d), &rl, this); wl_display_roundtrip(d);
        if (!mgr || !comp || !shm) { qWarning("rosway lock: kompozytor nie obsługuje ext-session-lock-v1"); signalReady(); QTimer::singleShot(0, [] { qApp->exit(1); }); return; }
        lock = ext_session_lock_manager_v1_lock(mgr);
        static const ext_session_lock_v1_listener ll = { [](void *t, ext_session_lock_v1 *) { signalReady(); Q_UNUSED(t) },
                                                         [](void *, ext_session_lock_v1 *) { signalReady(); qApp->exit(0); } };   // finished: inna blokada już działa
        ext_session_lock_v1_add_listener(lock, &ll, this);
        for (auto o : outs) makeSurface(o);
        QByteArray ct = qgetenv("XCURSOR_THEME"); ctheme = wl_cursor_theme_load(ct.isEmpty() ? "ReactOS" : ct.constData(), qMax(24, qEnvironmentVariableIntValue("XCURSOR_SIZE")), shm); cursorSurf = wl_compositor_create_surface(comp);
        auto sn = new QSocketNotifier(wl_display_get_fd(d), QSocketNotifier::Read, this);
        connect(sn, &QSocketNotifier::activated, this, [this] { if (wl_display_dispatch(d) < 0) qApp->exit(1); });
        connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::aboutToBlock, this, [this] { wl_display_dispatch_pending(d); wl_display_flush(d); });
        repeat.setSingleShot(false); connect(&repeat, &QTimer::timeout, this, [this] { repeat.setInterval(1000 / qMax(1, repRate)); key(repKey, true); });
        connect(&blink, &QTimer::timeout, this, &Locker::redraw); blink.start(500);   // kursor tekstowy
        idle.setSingleShot(true); idle.setInterval(60000); connect(&idle, &QTimer::timeout, this, [this] { showLocked(); });
        showLocked();
    }
    // ------------------------------------------------------------ okna
    void banner(Dialog *w) {
        QPixmap logo = bmp("msginareactos").scaledToWidth(w->width(), Qt::SmoothTransformation);
        if (auto l = w->get<QLabel>("IDC_ROSLOGO")) { l->setPixmap(logo); l->setGeometry(0, 0, logo.width(), logo.height()); }
        for (auto l : w->findChildren<QLabel *>()) if (l->size() == QSize(32, 32) || l->text() == "IDI_LOCKICON") { l->setPixmap(icon("msgina115").pixmap(32)); l->setFixedSize(32, 32); }
    }
    void buildDialogs() {
        QString lm = str("msgina", "IDS_LOCKMSG").replace("%s", who);
        locked = new Dialog("msgina", "IDD_LOCKED"); banner(locked);
        if (auto l = locked->get<QLabel>("IDC_LOCKED_MESSAGE")) { l->setText(lm); l->setWordWrap(true); }
        for (auto l : locked->findChildren<QLabel *>()) if (l->text().contains("Ctrl-Alt-Del")) l->setText(TR("Naciśnij dowolny klawisz, aby odblokować ten komputer."));
        unlock = new Dialog("msgina", "IDD_UNLOCK"); banner(unlock);
        if (auto l = unlock->get<QLabel>("IDC_UNLOCK_MESSAGE")) { l->setText(lm); l->setWordWrap(true); }
        auto u = unlock->get<QLineEdit>("IDC_UNLOCK_USERNAME"); u->setText(QString::fromLocal8Bit(user)); u->setReadOnly(true); u->setFocusPolicy(Qt::NoFocus);
        auto p = unlock->get<QLineEdit>("IDC_UNLOCK_PASSWORD"); p->setEchoMode(QLineEdit::Password);
        if (auto ok = unlock->get<QPushButton>("IDOK")) ok->setDefault(true);
        unlock->press("IDOK", [this] { tryUnlock(); }); unlock->press("IDCANCEL", [this] { showLocked(); });
        QObject::connect(unlock, &QDialog::rejected, this, [this] { showLocked(); });
        for (auto w : {(QWidget *)locked, (QWidget *)unlock}) { w->setAttribute(Qt::WA_DontShowOnScreen); w->ensurePolished(); w->adjustSize(); }
    }
    void setStack(QList<QWidget *> l) {
        for (auto w : stack) if (!l.contains(w)) w->hide();
        stack = l; for (auto w : stack) { w->show(); w->activateWindow(); } redraw();
    }
    void showLocked() { if (checking) return; unlock->get<QLineEdit>("IDC_UNLOCK_PASSWORD")->clear(); if (msg) { msg->deleteLater(); msg = nullptr; } idle.stop(); setStack({locked}); }
    void showUnlock() { setStack({unlock}); unlock->get<QLineEdit>("IDC_UNLOCK_USERNAME")->deselect(); auto p = unlock->get<QLineEdit>("IDC_UNLOCK_PASSWORD"); p->setFocus(); idle.start(); }
    void tryUnlock() {
        if (checking) return; checking = true; unlock->setEnabled(false); redraw();
        QByteArray pw = unlock->get<QLineEdit>("IDC_UNLOCK_PASSWORD")->text().toUtf8();
        if (qEnvironmentVariableIsSet("ROSWAY_LOCK_DEBUG")) qWarning("rosway lock: sprawdzam hasło, %d znaków", int(pw.size()));   // tylko długość
        std::thread([this, pw, u = user] { bool ok = checkPassword(u, pw); QMetaObject::invokeMethod(this, [this, ok] { done(ok); }, Qt::QueuedConnection); }).detach();
    }
    void done(bool ok) {
        checking = false; unlock->setEnabled(true);
        if (ok && !lock) { qApp->exit(0); return; }
        if (ok) {
            ext_session_lock_v1_unlock_and_destroy(lock); lock = nullptr; wl_display_roundtrip(d);
            playSound("ReactOS_Logon"); qApp->exit(0); return;
        }
        auto m = new QMessageBox(QMessageBox::Information, str("msgina", "IDS_COMPUTERLOCKED"), str("msgina", "IDS_LOCKEDWRONGPASSWORD"), QMessageBox::Ok);
        m->setAttribute(Qt::WA_DontShowOnScreen); msg = m;
        connect(m, &QMessageBox::finished, this, [this, m] { if (msg == m) msg = nullptr; m->deleteLater(); auto p = unlock->get<QLineEdit>("IDC_UNLOCK_PASSWORD"); p->clear(); setStack({unlock}); p->setFocus(); });
        m->show(); m->ensurePolished(); m->adjustSize(); setStack({unlock, m});
    }
    // ------------------------------------------------------------ rysowanie
    void redraw() { for (auto o : outs) paint(o); }
    QRect frameOf(QWidget *w, const QSize &screen) { QSize s = w->size() + QSize(8, 28); return QRect(QPoint((screen.width() - s.width()) / 2, (screen.height() - s.height()) / 2), s); }
    void paint(Out *o) {
        if (!o->ready()) return;
        Buf *bf = nullptr; for (auto &b : o->bufs) if (b.b && !b.busy) { bf = &b; break; }
        if (!bf) { o->dirty = true; return; }   // wszystkie u kompozytora: narysujemy po zwolnieniu któregoś
        QImage img(bf->mem, o->w, o->h, o->w * 4, QImage::Format_RGB32); QPainter p(&img); p.fillRect(img.rect(), logonBackground());
        if (o == outs.first()) {
            const Theme &t = Theme::get();
            for (auto w : stack) {
                QRect r = frameOf(w, img.size()); if (w != stack.first()) r.translate(0, 0);
                p.fillRect(r, t.sys("btnface", QColor(212, 208, 200)));
                t.draw(&p, {r.x(), r.y(), r.width(), 24}, "Window.Caption", 1);
                t.draw(&p, {r.x(), r.y() + 24, 4, r.height() - 24}, "Window.FrameLeft", 1); t.draw(&p, {r.right() - 3, r.y() + 24, 4, r.height() - 24}, "Window.FrameRight", 1); t.draw(&p, {r.x(), r.bottom() - 3, r.width(), 4}, "Window.FrameBottom", 1);
                p.setPen(t.sys("captiontext", Qt::white)); p.setFont(t.font("sysmetrics", "captionfont")); p.drawText(QRect(r.x() + 8, r.y(), r.width() - 16, 24), Qt::AlignVCenter, w->windowTitle());
                origin[w] = r.topLeft() + QPoint(4, 24); w->render(&p, origin[w]);
            }
        }
        p.end();
        wl_surface_attach(o->s, bf->b, 0, 0); wl_surface_damage_buffer(o->s, 0, 0, o->w, o->h); wl_surface_commit(o->s); bf->busy = true; o->dirty = false;
    }
    void makeBuffer(Out *o) {
        freeBuffers(o);
        for (auto &b : o->bufs) {
            b.o = o; b.size = size_t(o->w) * o->h * 4; int fd = memfd_create("rosway-lock", MFD_CLOEXEC); if (fd < 0 || ftruncate(fd, b.size)) { if (fd >= 0) close(fd); return; }
            b.mem = static_cast<uchar *>(mmap(nullptr, b.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)); if (b.mem == MAP_FAILED) { b.mem = nullptr; close(fd); return; }
            wl_shm_pool *pool = wl_shm_create_pool(shm, fd, b.size); b.b = wl_shm_pool_create_buffer(pool, 0, o->w, o->h, o->w * 4, WL_SHM_FORMAT_XRGB8888); wl_shm_pool_destroy(pool); close(fd);
            static const wl_buffer_listener bl = { [](void *t, wl_buffer *) { auto b = static_cast<Buf *>(t); b->busy = false; if (b->o->dirty && locker) locker->paint(b->o); } };
            wl_buffer_add_listener(b.b, &bl, &b); b.busy = false;
        }
    }
    void freeBuffers(Out *o) {
        for (auto &b : o->bufs) { if (b.b) wl_buffer_destroy(b.b); if (b.mem) munmap(b.mem, b.size); b = Buf(); }
    }
    void makeSurface(Out *o) {
        if (!lock || o->s) return;
        o->s = wl_compositor_create_surface(comp); o->ls = ext_session_lock_v1_get_lock_surface(lock, o->s, o->o);
        static const ext_session_lock_surface_v1_listener sl = { [](void *t, ext_session_lock_surface_v1 *ls, uint32_t serial, uint32_t w, uint32_t h) {
            auto o = static_cast<Out *>(t); ext_session_lock_surface_v1_ack_configure(ls, serial);
            if (int(w) != o->w || int(h) != o->h || !o->ready()) { o->w = w; o->h = h; locker->makeBuffer(o); }
            locker->paint(o); } };
        ext_session_lock_surface_v1_add_listener(o->ls, &sl, o);
    }
    // ------------------------------------------------------------ Wayland
    void global(wl_registry *r, uint32_t n, const char *i, uint32_t v) {
        QByteArray in(i);
        if (in == wl_compositor_interface.name) comp = static_cast<wl_compositor *>(wl_registry_bind(r, n, &wl_compositor_interface, qMin(v, 4u)));
        else if (in == wl_shm_interface.name) shm = static_cast<wl_shm *>(wl_registry_bind(r, n, &wl_shm_interface, 1));
        else if (in == ext_session_lock_manager_v1_interface.name) mgr = static_cast<ext_session_lock_manager_v1 *>(wl_registry_bind(r, n, &ext_session_lock_manager_v1_interface, 1));
        else if (in == wl_output_interface.name) { auto o = new Out(static_cast<wl_output *>(wl_registry_bind(r, n, &wl_output_interface, qMin(v, 3u))), n); outs << o; makeSurface(o); }
        else if (in == wl_seat_interface.name && !seat) {
            seat = static_cast<wl_seat *>(wl_registry_bind(r, n, &wl_seat_interface, qMin(v, 4u))   /* v4: repeat_info, bez nowych zdarzeń wskaźnika */);
            static const wl_seat_listener sl = { [](void *t, wl_seat *, uint32_t caps) { static_cast<Locker *>(t)->caps(caps); }, [](void *, wl_seat *, const char *) {} };
            wl_seat_add_listener(seat, &sl, this);
        }
    }
    void globalRemove(uint32_t n) {
        for (auto o : outs) if (o->name == n) {
            if (o->ls) ext_session_lock_surface_v1_destroy(o->ls); if (o->s) wl_surface_destroy(o->s); freeBuffers(o);
            outs.removeOne(o); if (ptrOut == o) ptrOut = nullptr; delete o; redraw(); return;
        }
    }
    void caps(uint32_t c) {
        if ((c & WL_SEAT_CAPABILITY_KEYBOARD) && !kb) {
            kb = wl_seat_get_keyboard(seat);
            static const wl_keyboard_listener kl = {
                [](void *t, wl_keyboard *, uint32_t fmt, int32_t fd, uint32_t size) { static_cast<Locker *>(t)->keymap(fmt, fd, size); },
                [](void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {},
                [](void *t, wl_keyboard *, uint32_t, wl_surface *) { static_cast<Locker *>(t)->repeat.stop(); },
                [](void *t, wl_keyboard *, uint32_t, uint32_t, uint32_t k, uint32_t st) { static_cast<Locker *>(t)->keyEvent(k, st == WL_KEYBOARD_KEY_STATE_PRESSED); },
                [](void *t, wl_keyboard *, uint32_t, uint32_t dep, uint32_t lat, uint32_t lock, uint32_t grp) { auto l = static_cast<Locker *>(t); if (l->xs) xkb_state_update_mask(l->xs, dep, lat, lock, 0, 0, grp); },
                [](void *t, wl_keyboard *, int32_t rate, int32_t delay) { auto l = static_cast<Locker *>(t); l->repRate = rate; l->repDelay = delay; } };
            wl_keyboard_add_listener(kb, &kl, this);
        }
        if ((c & WL_SEAT_CAPABILITY_POINTER) && !ptr) {
            ptr = wl_seat_get_pointer(seat);
            static const wl_pointer_listener pl = {
                [](void *t, wl_pointer *, uint32_t serial, wl_surface *s, wl_fixed_t x, wl_fixed_t y) { static_cast<Locker *>(t)->enter(serial, s, x, y); },
                [](void *, wl_pointer *, uint32_t, wl_surface *) {},
                [](void *t, wl_pointer *, uint32_t, wl_fixed_t x, wl_fixed_t y) { auto l = static_cast<Locker *>(t); l->ptrPos = QPoint(wl_fixed_to_int(x), wl_fixed_to_int(y)); l->mouse(QEvent::MouseMove, Qt::NoButton); },
                [](void *t, wl_pointer *, uint32_t, uint32_t, uint32_t b, uint32_t st) { auto l = static_cast<Locker *>(t); Qt::MouseButton qb = b == BTN_LEFT ? Qt::LeftButton : b == BTN_RIGHT ? Qt::RightButton : Qt::MiddleButton;
                    if (st == WL_POINTER_BUTTON_STATE_PRESSED) l->buttons |= qb; else l->buttons &= ~qb; l->mouse(st == WL_POINTER_BUTTON_STATE_PRESSED ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, qb); },
                [](void *, wl_pointer *, uint32_t, uint32_t, wl_fixed_t) {} };
            wl_pointer_add_listener(ptr, &pl, this);
        }
    }
    void enter(uint32_t serial, wl_surface *s, wl_fixed_t x, wl_fixed_t y) {
        ptrOut = nullptr; for (auto o : outs) if (o->s == s) ptrOut = o; ptrPos = QPoint(wl_fixed_to_int(x), wl_fixed_to_int(y));
        wl_cursor *c = ctheme ? wl_cursor_theme_get_cursor(ctheme, "left_ptr") : nullptr; if (!c) { wl_pointer_set_cursor(ptr, serial, nullptr, 0, 0); return; }
        wl_cursor_image *im = c->images[0]; wl_surface_attach(cursorSurf, wl_cursor_image_get_buffer(im), 0, 0); wl_surface_damage(cursorSurf, 0, 0, im->width, im->height); wl_surface_commit(cursorSurf);
        wl_pointer_set_cursor(ptr, serial, cursorSurf, im->hotspot_x, im->hotspot_y);
    }
    void keymap(uint32_t fmt, int fd, uint32_t size) {
        if (fmt != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) { close(fd); return; }
        char *m = static_cast<char *>(mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0)); close(fd); if (m == MAP_FAILED) return;
        xkb_keymap *k = xkb_keymap_new_from_string(xc, m, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS); munmap(m, size); if (!k) return;
        if (xs) xkb_state_unref(xs); if (km) xkb_keymap_unref(km); km = k; xs = xkb_state_new(km);
    }
    void keyEvent(uint32_t k, bool down) {
        if (!xs) return;
        if (down && xkb_keymap_key_repeats(km, k + 8) && repRate > 0) { repKey = k; repeat.start(repDelay); } else if (!down && k == repKey) repeat.stop();
        key(k, down);
    }
    void key(uint32_t k, bool down) {
        xkb_keysym_t sym = xkb_state_key_get_one_sym(xs, k + 8); char buf[16] = {}; xkb_state_key_get_utf8(xs, k + 8, buf, sizeof buf);
        Qt::KeyboardModifiers mods; if (xkb_state_mod_name_is_active(xs, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0) mods |= Qt::ShiftModifier;
        if (xkb_state_mod_name_is_active(xs, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0) mods |= Qt::ControlModifier; if (xkb_state_mod_name_is_active(xs, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0) mods |= Qt::AltModifier;
        static const QHash<xkb_keysym_t, int> map = { {XKB_KEY_Return, Qt::Key_Return}, {XKB_KEY_KP_Enter, Qt::Key_Enter}, {XKB_KEY_Escape, Qt::Key_Escape}, {XKB_KEY_BackSpace, Qt::Key_Backspace},
            {XKB_KEY_Delete, Qt::Key_Delete}, {XKB_KEY_Left, Qt::Key_Left}, {XKB_KEY_Right, Qt::Key_Right}, {XKB_KEY_Up, Qt::Key_Up}, {XKB_KEY_Down, Qt::Key_Down}, {XKB_KEY_Home, Qt::Key_Home},
            {XKB_KEY_End, Qt::Key_End}, {XKB_KEY_Tab, Qt::Key_Tab}, {XKB_KEY_ISO_Left_Tab, Qt::Key_Backtab}, {XKB_KEY_space, Qt::Key_Space},
            {XKB_KEY_Shift_L, Qt::Key_Shift}, {XKB_KEY_Shift_R, Qt::Key_Shift}, {XKB_KEY_Control_L, Qt::Key_Control}, {XKB_KEY_Control_R, Qt::Key_Control},
            {XKB_KEY_Alt_L, Qt::Key_Alt}, {XKB_KEY_Alt_R, Qt::Key_Alt}, {XKB_KEY_ISO_Level3_Shift, Qt::Key_AltGr}, {XKB_KEY_Super_L, Qt::Key_Meta}, {XKB_KEY_Super_R, Qt::Key_Meta}, {XKB_KEY_Caps_Lock, Qt::Key_CapsLock} };
        QString text = QString::fromUtf8(buf); if (text.size() == 1 && text[0].unicode() < 32) text.clear();
        int qk = map.value(sym, text.isEmpty() ? Qt::Key_unknown : text.toUpper()[0].unicode());
        if (stack.isEmpty()) return;
        bool modOnly = qk == Qt::Key_Shift || qk == Qt::Key_Control || qk == Qt::Key_Alt || qk == Qt::Key_AltGr || qk == Qt::Key_Meta || qk == Qt::Key_CapsLock;
        if (stack.last() == locked) {   // jak na ekranie powitalnym: dowolny klawisz zamiast Ctrl-Alt-Del; znak od razu trafia do pola hasła
            if (!down || modOnly) return; showUnlock();
            if (text.isEmpty() || qk == Qt::Key_Return || qk == Qt::Key_Enter || qk == Qt::Key_Escape) return;
        }
        // komunikat o złym haśle: Enter/Esc/spacja go zamykają; zwykły znak też, i trafia już do pola hasła
        if (msg && stack.last() == msg && down && !text.isEmpty() && qk != Qt::Key_Return && qk != Qt::Key_Enter && qk != Qt::Key_Space) {
            static_cast<QMessageBox *>(msg)->done(0);
        }
        if (stack.last() == unlock) idle.start();
        QWidget *top = stack.last(), *f = top->focusWidget() ? top->focusWidget() : top;
        QKeyEvent e(down ? QEvent::KeyPress : QEvent::KeyRelease, qk, mods, down ? text : QString()); QApplication::sendEvent(f, &e); redraw();
    }
    void mouse(QEvent::Type type, Qt::MouseButton b) {
        if (stack.isEmpty() || ptrOut != outs.value(0)) return;
        if (stack.last() == locked) { if (type == QEvent::MouseButtonPress) showUnlock(); return; }
        idle.start(); QWidget *top = stack.last(); QPoint lp = ptrPos - origin.value(top); QWidget *c = top->childAt(lp); if (!c) c = top;
        if (!c->isEnabled() && type != QEvent::MouseMove) return;
        QPoint cp = c->mapFrom(top, lp);
        if (type == QEvent::MouseButtonPress && c->focusPolicy() & Qt::ClickFocus) c->setFocus(Qt::MouseFocusReason);
        QMouseEvent e(type, cp, QPointF(ptrPos), b, buttons, Qt::NoModifier); QApplication::sendEvent(c, &e); redraw();
    }
    static inline Locker *locker = nullptr;
};
}

// awaryjne odblokowanie jak w swaylock: SIGUSR1 (np. przez „loginctl unlock-session” → swayidle → pkill -USR1)
static int sigPipe[2] = {-1, -1};
int lockMain(const QStringList &) {
    QCoreApplication::setApplicationName("rosway-lock");
    Locker l; Locker::locker = &l;
    if (pipe2(sigPipe, O_CLOEXEC | O_NONBLOCK) == 0) {
        signal(SIGUSR1, [](int) { char c = 1; (void)!write(sigPipe[1], &c, 1); });
        auto sn = new QSocketNotifier(sigPipe[0], QSocketNotifier::Read, &l);
        QObject::connect(sn, &QSocketNotifier::activated, &l, [&l] { char c; while (read(sigPipe[0], &c, 1) > 0) {} l.checking = false; l.done(true); });
    }
    l.start();
    int r = qApp->exec(); signalReady(); return r;
}
