// Terminal w układzie Windows Terminal (github.com/microsoft/terminal, MIT): karty w belce, panele, schematy kolorów i skróty. Sam Windows Terminal działa tylko w Windows
// (WinUI, DirectX); tu odtwarzamy jego wygląd i domyślne ustawienia, a terminalem jest vt.h. „cmd” otwiera to okno albo Wiersz poleceń (foot), zależnie od „Wyboru stylu”.
#include "ros.h"
#include "tabwin.h"
#include "vt.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QFontDatabase>
#include <QInputDialog>
#include <QInputMethodEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QScrollArea>
#include <QSocketNotifier>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolTip>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <pty.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
using namespace ros;
namespace {
using namespace files;
template <class T> QList<T *> kids(const QWidget *w) { QList<T *> l; for (auto c : w->findChildren<QWidget *>()) if (auto x = dynamic_cast<T *>(c)) l << x; return l; }
struct Scheme { const char *name; QRgb fg, bg, cursor, sel, c[16]; };
const Scheme kSchemes[] = {   // schematy z defaults.json programu Windows Terminal
    {"Dimidium", 0xbab7b6, 0x141414, 0x37e57b, 0x8db8e5, {0x000000, 0xcf494c, 0x60b442, 0xdb9c11, 0x0575d8, 0xaf5ed2, 0x1db6bb, 0xbab7b6, 0x817e7e, 0xff643b, 0x37e57b, 0xfccd1a, 0x688dfd, 0xed6fe9, 0x32e0fb, 0xdee3e4}},
    {"Ottosson", 0xbebebe, 0x000000, 0xffffff, 0x92a4fd, {0x000000, 0xbe2c21, 0x3fae3a, 0xbe9a4a, 0x204dbe, 0xbb54be, 0x00a7b2, 0xbebebe, 0x808080, 0xff3e30, 0x58ea51, 0xffc944, 0x2f6aff, 0xfc74ff, 0x00e1f0, 0xffffff}},
    {"Campbell", 0xcccccc, 0x0c0c0c, 0xffffff, 0xffffff, {0x0c0c0c, 0xc50f1f, 0x13a10e, 0xc19c00, 0x0037da, 0x881798, 0x3a96dd, 0xcccccc, 0x767676, 0xe74856, 0x16c60c, 0xf9f1a5, 0x3b78ff, 0xb4009e, 0x61d6d6, 0xf2f2f2}},
    {"Campbell Powershell", 0xcccccc, 0x012456, 0xffffff, 0xffffff, {0x0c0c0c, 0xc50f1f, 0x13a10e, 0xc19c00, 0x0037da, 0x881798, 0x3a96dd, 0xcccccc, 0x767676, 0xe74856, 0x16c60c, 0xf9f1a5, 0x3b78ff, 0xb4009e, 0x61d6d6, 0xf2f2f2}},
    {"Vintage", 0xc0c0c0, 0x000000, 0xffffff, 0xffffff, {0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xc0c0c0, 0x808080, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xffffff}},
    {"One Half Dark", 0xdcdfe4, 0x282c34, 0xffffff, 0xffffff, {0x282c34, 0xe06c75, 0x98c379, 0xe5c07b, 0x61afef, 0xc678dd, 0x56b6c2, 0xdcdfe4, 0x5a6374, 0xe06c75, 0x98c379, 0xe5c07b, 0x61afef, 0xc678dd, 0x56b6c2, 0xdcdfe4}},
    {"One Half Light", 0x383a42, 0xfafafa, 0x4f525d, 0x383a42, {0x383a42, 0xe45649, 0x50a14f, 0xc18301, 0x0184bc, 0xa626a4, 0x0997b3, 0xfafafa, 0x4f525d, 0xdf6c75, 0x98c379, 0xe4c07a, 0x61afef, 0xc577dd, 0x56b5c1, 0xffffff}},
    {"Solarized Dark", 0x839496, 0x002b36, 0xffffff, 0xffffff, {0x002b36, 0xdc322f, 0x859900, 0xb58900, 0x268bd2, 0xd33682, 0x2aa198, 0xeee8d5, 0x073642, 0xcb4b16, 0x586e75, 0x657b83, 0x839496, 0x6c71c4, 0x93a1a1, 0xfdf6e3}},
    {"Solarized Light", 0x657b83, 0xfdf6e3, 0x002b36, 0x2c4d57, {0x002b36, 0xdc322f, 0x859900, 0xb58900, 0x268bd2, 0xd33682, 0x2aa198, 0xeee8d5, 0x073642, 0xcb4b16, 0x586e75, 0x657b83, 0x839496, 0x6c71c4, 0x93a1a1, 0xfdf6e3}},
    {"Tango Dark", 0xd3d7cf, 0x000000, 0xffffff, 0xffffff, {0x000000, 0xcc0000, 0x4e9a06, 0xc4a000, 0x3465a4, 0x75507b, 0x06989a, 0xd3d7cf, 0x555753, 0xef2929, 0x8ae234, 0xfce94f, 0x729fcf, 0xad7fa8, 0x34e2e2, 0xeeeeec}},
    {"Tango Light", 0x555753, 0xffffff, 0x000000, 0x141414, {0x000000, 0xcc0000, 0x4e9a06, 0xc4a000, 0x3465a4, 0x75507b, 0x06989a, 0xd3d7cf, 0x555753, 0xef2929, 0x8ae234, 0xfce94f, 0x729fcf, 0xad7fa8, 0x34e2e2, 0xeeeeec}},
    {"Dark+", 0xcccccc, 0x1e1e1e, 0x808080, 0xffffff, {0x000000, 0xcd3131, 0x0dbc79, 0xe5e510, 0x2472c8, 0xbc3fbc, 0x11a8cd, 0xe5e5e5, 0x666666, 0xf14c4c, 0x23d18b, 0xf5f543, 0x3b8eea, 0xd670d6, 0x29b8db, 0xe5e5e5}},
    {"VSCode Dark Modern", 0xcccccc, 0x1f1f1f, 0xffffff, 0x264f78, {0x000000, 0xcd3131, 0x0dbc79, 0xe5e510, 0x2472c8, 0xbc3fbc, 0x11a8cd, 0xe5e5e5, 0x666666, 0xf14c4c, 0x23d18b, 0xf5f543, 0x3b8eea, 0xd670d6, 0x29b8db, 0xe5e5e5}},
    {"VSCode Light Modern", 0x3b3b3b, 0xffffff, 0x000000, 0xadd6ff, {0x000000, 0xcd3131, 0x00bc00, 0x949800, 0x0451a5, 0xbc05bc, 0x0598bc, 0x555555, 0x666666, 0xcd3131, 0x14ce14, 0xb5ba00, 0x0451a5, 0xbc05bc, 0x0598bc, 0xa5a5a5}},
    {"CGA", 0xaaaaaa, 0x000000, 0x00aa00, 0xffffff, {0x000000, 0xaa0000, 0x00aa00, 0xaa5500, 0x0000aa, 0xaa00aa, 0x00aaaa, 0xaaaaaa, 0x555555, 0xff5555, 0x55ff55, 0xffff55, 0x5555ff, 0xff55ff, 0x55ffff, 0xffffff}},
    {"IBM 5153", 0xaaaaaa, 0x000000, 0x00aa00, 0xffffff, {0x000000, 0xaa0000, 0x00aa00, 0xc47e00, 0x0000aa, 0xaa00aa, 0x00aaaa, 0xaaaaaa, 0x555555, 0xff5555, 0x55ff55, 0xffff55, 0x5555ff, 0xff55ff, 0x55ffff, 0xffffff}},
};
const quint16 kBox[128] = {   // ramki U+2500–257F: lewo, prawo, góra, dół; 1 cienka, 2 gruba, 3 podwójna
    0x1100, 0x2200, 0x0011, 0x0022, 0x1100, 0x2200, 0x0011, 0x0022, 0x1100, 0x2200, 0x0011, 0x0022, 0x0101, 0x0201, 0x0102, 0x0202,
    0x1001, 0x2001, 0x1002, 0x2002, 0x0110, 0x0210, 0x0120, 0x0220, 0x1010, 0x2010, 0x1020, 0x2020, 0x0111, 0x0211, 0x0121, 0x0112,
    0x0122, 0x0221, 0x0212, 0x0222, 0x1011, 0x2011, 0x1021, 0x1012, 0x1022, 0x2021, 0x2012, 0x2022, 0x1101, 0x2101, 0x1201, 0x2201,
    0x1102, 0x2102, 0x1202, 0x2202, 0x1110, 0x2110, 0x1210, 0x2210, 0x1120, 0x2120, 0x1220, 0x2220, 0x1111, 0x2111, 0x1211, 0x2211,
    0x1121, 0x1112, 0x1122, 0x2121, 0x1221, 0x2112, 0x1212, 0x2221, 0x2212, 0x2122, 0x1222, 0x2222, 0x1100, 0x2200, 0x0011, 0x0022,
    0x3300, 0x0033, 0x0301, 0x0103, 0x0303, 0x3001, 0x1003, 0x3003, 0x0310, 0x0130, 0x0330, 0x3010, 0x1030, 0x3030, 0x0311, 0x0133,
    0x0333, 0x3011, 0x1033, 0x3033, 0x3301, 0x1103, 0x3303, 0x3310, 0x1130, 0x3330, 0x3311, 0x1133, 0x3333, 0x0000, 0x0000, 0x0000,
    0x0000, 0x0000, 0x0000, 0x0000, 0x1000, 0x0010, 0x0100, 0x0001, 0x2000, 0x0020, 0x0200, 0x0002, 0x1200, 0x0012, 0x2100, 0x0021,
};
QVariant opt(const char *k, const QVariant &d) { return cfg().value(QString("terminal/") + k, d); }
const Scheme &scheme() { const QString n = opt("scheme", "Campbell").toString(); for (auto &s : kSchemes) if (n == s.name) return s; return kSchemes[2]; }
QString family() {
    const QString f = opt("font", "").toString(); if (!f.isEmpty() && QFontDatabase::hasFamily(f)) return f;
    for (auto n : {"Cascadia Mono", "Cascadia Code", "Ubuntu Sans Mono", "Noto Sans Mono", "DejaVu Sans Mono", "Liberation Mono"}) if (QFontDatabase::hasFamily(n)) return n; return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
}
struct Profile { QString name, exe; };
QList<Profile> profiles() {   // powłoki z /etc/shells, domyślna pierwsza
    static const QHash<QString, QString> nice{{"bash", "Bash"}, {"zsh", "Zsh"}, {"fish", "Fish"}, {"pwsh", "PowerShell"}, {"nu", "Nushell"}, {"ksh", "Ksh"}, {"tcsh", "Tcsh"}, {"sh", "sh"}}; QList<Profile> l; auto add = [&](const QString &p) { const QString b = QFileInfo(p).fileName(); if (!QFileInfo(p).isExecutable()) return; for (auto &q : l) if (QFileInfo(q.exe).fileName() == b) return; l << Profile{nice.value(b, b), p}; };
    add(opt("profile", "").toString()); if (auto w = getpwuid(getuid())) add(QString::fromLocal8Bit(w->pw_shell)); QFile f("/etc/shells"); if (f.open(QIODevice::ReadOnly)) for (auto &s : QString(f.readAll()).split('\n')) if (const QString p = s.trimmed(); p.startsWith('/') && !QStringList{"sh", "dash", "rbash", "rzsh", "tmux", "screen", "nologin", "git-shell"}.contains(QFileInfo(p).fileName())) add(p);
    if (l.isEmpty()) add("/bin/sh"); return l;
}

// ---- znaki ramek, bloków i strzałek Powerline rysowane co do piksela, żeby sąsiednie komórki się stykały
bool drawn(char32_t c) { return (c >= 0x2500 && c <= 0x259f) || (c >= 0xe0b0 && c <= 0xe0b3); }
void drawGlyph(QPainter &p, const QRect &r, char32_t c, const QColor &k) {
    const int w = r.width(), h = r.height(), t = qMax(1, qRound(w / 8.0)); p.save(); p.setClipRect(r, Qt::IntersectClip);
    if (c >= 0xe0b0) { const bool left = c >= 0xe0b2; QPolygonF q{{left ? r.x() + w * 1.0 : r.x(), r.y() * 1.0}, {left ? r.x() : r.x() + w * 1.0, r.y() + h / 2.0}, {left ? r.x() + w * 1.0 : r.x(), r.y() + h * 1.0}}; p.setRenderHint(QPainter::Antialiasing); if (c % 2) { p.setPen(QPen(k, t)); p.setBrush(Qt::NoBrush); p.drawPolyline(q); } else { p.setPen(Qt::NoPen); p.setBrush(k); p.drawPolygon(q); } }
    else if (c >= 0x2580) {
        auto part = [&](double x, double y, double a, double b) { const int x0 = r.x() + qRound(w * x), y0 = r.y() + qRound(h * y); p.fillRect(QRect(x0, y0, r.x() + qRound(w * (x + a)) - x0, r.y() + qRound(h * (y + b)) - y0), k); };
        if (c == 0x2580) part(0, 0, 1, .5); else if (c <= 0x2588) { const double n = (c - 0x2580) / 8.0; part(0, 1 - n, 1, n); } else if (c <= 0x258f) part(0, 0, (0x2590 - c) / 8.0, 1); else if (c == 0x2590) part(.5, 0, .5, 1); else if (c <= 0x2593) { QColor q = k; q.setAlphaF(k.alphaF() * (c - 0x2590) / 4.0); p.fillRect(r, q); } else if (c == 0x2594) part(0, 0, 1, .125); else if (c == 0x2595) part(.875, 0, .125, 1);
        else { static const int q[] = {4, 8, 1, 13, 9, 7, 11, 2, 6, 14}; const int m = q[c - 0x2596]; for (int i = 0; i < 4; i++) if (m >> i & 1) part(i % 2 * .5, i / 2 * .5, .5, .5); }   // bity: lewa góra, prawa góra, lewy dół, prawy dół
    } else {
        const int v = kBox[c - 0x2500], L = v >> 12, R = v >> 8 & 15, U = v >> 4 & 15, D = v & 15, cx = r.x() + w / 2, cy = r.y() + h / 2, x1 = r.x() + w, y1 = r.y() + h, o = qMax(1, t);
        if (c >= 0x256d && c <= 0x2570) { const bool right = c == 0x256d || c == 0x2570, down = c <= 0x256e; const double mx = cx - t / 2 + t / 2.0, my = cy - t / 2 + t / 2.0, q = qMin(w, h) / 2.0, sx = right ? 1 : -1, sy = down ? 1 : -1; QPainterPath a; a.moveTo(right ? x1 : r.x(), my); a.lineTo(mx + sx * q, my); a.quadTo(mx, my, mx, my + sy * q); a.lineTo(mx, down ? y1 : r.y()); p.setRenderHint(QPainter::Antialiasing); p.setBrush(Qt::NoBrush); p.setPen(QPen(k, t)); p.drawPath(a); }
        else if (c >= 0x2571 && c <= 0x2573) { p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(k, t)); if (c != 0x2572) p.drawLine(QPointF(x1, r.y()), QPointF(r.x(), y1)); if (c != 0x2571) p.drawLine(QPointF(r.x(), r.y()), QPointF(x1, y1)); }
        else {
            const int dash = (c >= 0x2504 && c <= 0x2507) ? 3 : (c >= 0x2508 && c <= 0x250b) ? 4 : (c >= 0x254c && c <= 0x254f) ? 2 : 0;
            if (dash) { const int n = L == 2 || U == 2 ? 2 * t : t; for (int i = 0; i < dash; i++) if (L) { const int a = r.x() + w * i / dash, b = r.x() + w * (i + 1) / dash; p.fillRect(a, cy - n / 2, qMax(1, (b - a) * 2 / 3), n, k); } else { const int a = r.y() + h * i / dash, b = r.y() + h * (i + 1) / dash; p.fillRect(cx - n / 2, a, n, qMax(1, (b - a) * 2 / 3), k); } }
            else {
                // ramię od środka do krawędzi; podwójne to dwie kreski, a każda zaczyna się tam, gdzie spotyka kreski prostopadłe
                auto arm = [&](int kind, int opp, int s1, int s2, bool hor, int dir) {   // s1, s2: ramiona prostopadłe (góra/lewo, dół/prawo)
                    if (!kind) return; const int mid = hor ? cx : cy, end = hor ? dir > 0 ? x1 : r.x() + w : dir > 0 ? y1 : 0, across = hor ? cy : cx; Q_UNUSED(end); auto line = [&](int at, int th, int from) { const int a = dir > 0 ? mid + from - th / 2 : (hor ? r.x() : r.y()), b = dir > 0 ? (hor ? x1 : y1) : mid - from - th / 2 + th; if (hor) p.fillRect(QRect(a, at, b - a, th), k); else p.fillRect(QRect(at, a, th, b - a), k); };
                    if (kind < 3) { const int th = kind == 2 ? 2 * t : t; line(across - th / 2, th, opp ? 0 : s1 == 3 && s2 == 3 ? o + t / 2 : s1 == 3 || s2 == 3 ? -o : 0); return; }
                    for (int side : {-1, 1}) { const int near = side < 0 ? s1 : s2, far = side < 0 ? s2 : s1; line(across + side * (o + t / 2) - t / 2, t, near == 3 ? o + t / 2 : far == 3 ? -(o + t / 2) : 0); }
                };
                arm(L, R, U, D, true, -1); arm(R, L, U, D, true, 1); arm(U, D, L, R, false, -1); arm(D, U, L, R, false, 1);
            }
        }
    }
    p.restore();
}

// ---- jeden terminal: pseudoterminal z programem, ekran, historia i zaznaczenie
struct View : QAbstractScrollArea {
    struct Pos { qint64 l; int c; bool operator<(const Pos &o) const { return l != o.l ? l < o.l : c < o.c; } bool operator==(const Pos &o) const { return l == o.l && c == o.c; } };
    static constexpr int Pad = 8; vt::Term t{120, 30}; Profile prof; QStringList run; QString dir, given; QFont font[4]; int cw = 9, ch = 18, base = 14, zoom = 0; int fd = -1, pidfd = -1; pid_t pid = 0; QByteArray out; QSocketNotifier *in = nullptr, *wr = nullptr; QElapsedTimer age; bool dead = false, once = false, many = false;
    Pos a{0, 0}, b{0, 0}, from{0, 0}; int kind = 0; bool drag = false, lit = true, held = false; int button = -1; QPoint lastCell{-1, -1}; Pos ha{0, 0}, hb{0, 0}; QString hover; QTimer blink, soon, edge, stuck; QPoint mouse; int clicks = 0; QElapsedTimer clicked; int wheel = 0;
    std::function<bool(QKeyEvent *)> hot; std::function<void()> titled, gone, focused; std::function<void(int)> zoomed;

    View(const Profile &p, const QStringList &cmd, const QString &d) : prof(p), run(cmd), dir(d), once(!cmd.isEmpty()) {
        setFrameShape(NoFrame); setFocusPolicy(Qt::StrongFocus); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn); setAttribute(Qt::WA_InputMethodEnabled); viewport()->setMouseTracking(true); viewport()->setCursor(Qt::IBeamCursor); setAcceptDrops(true); viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
        t.reply = [this](const QByteArray &r) { send(r); }; t.title = [this](const QString &) { if (titled) titled(); }; t.clip = [this](const QString &s) { if (hasFocus()) QGuiApplication::clipboard()->setText(s); }; t.color = [this](int i) { return quint32(tone(i < 256 ? vt::Idx | quint32(i) : 0, i != 257, i).rgb() & 0xffffff); };
        blink.setInterval(530); connect(&blink, &QTimer::timeout, this, [this] { lit = !lit; viewport()->update(cursorRect()); }); soon.setSingleShot(true); soon.setInterval(6); connect(&soon, &QTimer::timeout, this, [this] { refresh(); }); stuck.setSingleShot(true); stuck.setInterval(150); connect(&stuck, &QTimer::timeout, this, [this] { t.sync = false; refresh(); });
        edge.setInterval(40); connect(&edge, &QTimer::timeout, this, [this] { const int y = mouse.y(), d = y < 0 ? -1 : y > viewport()->height() ? 1 : 0; if (d && drag) { verticalScrollBar()->setValue(verticalScrollBar()->value() + d * (1 + qMax(-y, y - viewport()->height()) / 40)); stretch(); } }); connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { viewport()->update(); }); look();
    }
    ~View() override { for (auto n : {in, wr}) if (n) n->setEnabled(false); if (fd >= 0) ::close(fd); if (pidfd >= 0) ::close(pidfd); if (pid > 0) { kill(pid, SIGHUP); waitpid(pid, nullptr, WNOHANG); } }

    void look() {   // po zmianie czcionki, kolorów albo powiększenia
        t.limit = qBound(0, opt("history", 9001).toInt(), 200000); const int px = qBound(6, qRound(qBound(5, opt("size", 12).toInt() + zoom, 72) * 96 / 72.0), 96);
        for (int i = 0; i < 4; i++) { QFont f(family()); f.setPixelSize(px); f.setStyleHint(QFont::Monospace); f.setBold(i & 1); f.setItalic(i & 2); f.setKerning(false); font[i] = f; } QFontMetricsF m(font[0]); cw = qMax(3, qRound(m.horizontalAdvance('M'))); ch = qMax(6, qCeil(m.height())); base = qRound(m.ascent());
        for (auto &f : font) { const double d = cw - QFontMetricsF(f).horizontalAdvance('M'); if (std::abs(d) > .001) f.setLetterSpacing(QFont::AbsoluteSpacing, d); }
        const QColor g = tone(0, false), k = tone(0, true); verticalScrollBar()->setStyleSheet(QString("QScrollBar:vertical{background:%1;width:12px;margin:0;border:none}QScrollBar::handle:vertical{background:rgba(%2,90);min-height:28px;margin:3px 3px 3px 5px;border-radius:2px;border:none}QScrollBar::handle:vertical:hover{background:rgba(%2,170);margin:3px 2px 3px 3px}QScrollBar::add-line,QScrollBar::sub-line{height:0;border:none;background:none}QScrollBar::add-page,QScrollBar::sub-page{background:none}").arg(g.name(), QString("%1,%2,%3").arg(k.red()).arg(k.green()).arg(k.blue())));
        setStyleSheet("QAbstractScrollArea{border:none}"); fit(); viewport()->update();
    }
    QColor tone(quint32 c, bool fg, int special = 0) const {
        auto &s = scheme(); if (special >= 256) { if (t.pal.contains(special)) return QColor(t.pal[special]); return QColor(special == 256 ? s.fg : special == 257 ? s.bg : s.cursor); } if (!c) return tone(0, fg, fg ? 256 : 257); if (c & vt::Rgb) return QColor(QRgb(c & 0xffffff)); const int i = c & 255; if (t.pal.contains(i)) return QColor(t.pal[i]);
        if (i < 16) return QColor(s.c[i]); if (i < 232) { auto v = [](int q) { return q ? 55 + 40 * q : 0; }; const int k = i - 16; return QColor(v(k / 36), v(k / 6 % 6), v(k % 6)); } const int g = 8 + 10 * (i - 232); return QColor(g, g, g);
    }

    // ---- program
    void start() {
        winsize ws{ushort(t.H), ushort(t.W), 0, 0}; QList<QByteArray> av, ev; if (run.isEmpty()) av << QFile::encodeName(prof.exe); else for (auto &s : run) av << s.toLocal8Bit();
        auto env = QProcessEnvironment::systemEnvironment(); for (auto k : {"COLUMNS", "LINES", "TERMCAP", "WINDOWID", "TERM_PROGRAM", "TERM_PROGRAM_VERSION", "VTE_VERSION"}) env.remove(k); env.insert("TERM", "xterm-256color"); env.insert("COLORTERM", "truecolor"); if (run.isEmpty()) env.insert("SHELL", prof.exe); for (auto &k : env.toStringList()) ev << k.toLocal8Bit();
        QList<char *> ap, ep; for (auto &x : av) ap << x.data(); ap << nullptr; for (auto &x : ev) ep << x.data(); ep << nullptr; const QByteArray d = QFile::encodeName(dir.isEmpty() ? QDir::currentPath() : dir), h = QFile::encodeName(QDir::homePath()); dead = false; age.start();
        pid = forkpty(&fd, nullptr, nullptr, &ws); if (pid < 0) { pid = 0; fd = -1; note(TR("Nie można uruchomić programu")); return; }
        if (!pid) { for (int i = 1; i < 32; i++) signal(i, SIG_DFL); sigset_t none; sigemptyset(&none); sigprocmask(SIG_SETMASK, &none, nullptr); syscall(SYS_close_range, 3u, ~0u, 0u); if (chdir(d.constData()) && chdir(h.constData())) {} execvpe(ap[0], ap.data(), ep.data()); const char *e = strerror(errno); if (write(2, ap[0], strlen(ap[0])) < 0 || write(2, ": ", 2) < 0 || write(2, e, strlen(e)) < 0 || write(2, "\r\n", 2) < 0) {} _exit(127); }
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK); fcntl(fd, F_SETFD, FD_CLOEXEC); in = new QSocketNotifier(fd, QSocketNotifier::Read, this); connect(in, &QSocketNotifier::activated, this, [this] { pull(); }); wr = new QSocketNotifier(fd, QSocketNotifier::Write, this); wr->setEnabled(false); connect(wr, &QSocketNotifier::activated, this, [this] { push(); });
        pidfd = int(syscall(SYS_pidfd_open, pid, 0)); if (pidfd >= 0) { fcntl(pidfd, F_SETFD, FD_CLOEXEC); auto n = new QSocketNotifier(pidfd, QSocketNotifier::Read, this); connect(n, &QSocketNotifier::activated, this, [this, n] { n->setEnabled(false); n->deleteLater(); QTimer::singleShot(20, this, [this] { for (int i = 0; i < 64 && pull(); i++) {} ended(); }); }); }
    }
    bool pull() {
        if (fd < 0) return false; char s[65536]; const ssize_t n = ::read(fd, s, sizeof s); if (n <= 0) { if (n == 0 || (errno != EAGAIN && errno != EINTR)) in->setEnabled(false); return false; }
        const qint64 d = t.dropped; auto bar = verticalScrollBar(); const int up = bar->maximum() - bar->value(); held = up > 0; const bool alt = t.alt; t.feed(s, int(n)); if (t.alt != alt) { a = b; ha = hb; } if (held && t.dropped != d) { const QSignalBlocker q(bar); bar->setValue(int(bar->value() - (t.dropped - d))); }
        if (!soon.isActive()) soon.start(); return true;
    }
    void refresh() {
        if (t.sync) { if (!stuck.isActive()) stuck.start(); return; } stuck.stop(); auto bar = verticalScrollBar(); { const QSignalBlocker q(bar); const bool low = bar->value() >= bar->maximum(); const int m = t.alt ? 0 : int(t.hist.size()); bar->setRange(0, m); bar->setPageStep(t.H); if (low || t.alt) bar->setValue(m); }
        lit = true; if (blink.isActive()) blink.start(); viewport()->setCursor(t.mouse ? Qt::ArrowCursor : Qt::IBeamCursor); viewport()->update(); if (hasFocus()) updateMicroFocus();
    }
    void send(const QByteArray &s) { if (fd < 0 || dead || s.isEmpty() || out.size() > 64 << 20) return; out += s; push(); }
    void push() { while (!out.isEmpty() && fd >= 0) { const ssize_t n = ::write(fd, out.constData(), size_t(out.size())); if (n <= 0) { if (n < 0 && errno == EINTR) continue; if (errno != EAGAIN) out.clear(); break; } out.remove(0, n); } if (wr) wr->setEnabled(!out.isEmpty()); }
    void type(const QByteArray &s) { if (s.isEmpty()) return; send(s); clearSel(); auto b = verticalScrollBar(); b->setValue(b->maximum()); }
    void note(const QString &s) { const QByteArray b = "\033[0m\r\n" + s.toUtf8().replace('\n', "\r\n"); t.feed(b.data(), int(b.size())); refresh(); }
    void ended() {
        int st = 0; if (dead || !pid) return; waitpid(pid, &st, 0); pid = 0; dead = true; for (auto n : {&in, &wr}) if (*n) { (*n)->setEnabled(false); (*n)->deleteLater(); *n = nullptr; } ::close(fd); fd = -1; if (pidfd >= 0) { ::close(pidfd); pidfd = -1; } out.clear();
        const int code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st); if (once || (WIFEXITED(st) && (!code || age.elapsed() > 1500))) { if (gone) gone(); return; }   // program, który od razu padł, zostawia okno z powodem
        t.soft(); t.mouse = 0; t.toAlt(false, false); note(TR("[proces zakończył się z kodem %1]\nCtrl+D zamyka to okno, a Enter uruchamia program ponownie.").arg(code));
    }
    QString cwd() const { const QString d = pid > 0 ? QFile::symLinkTarget(QString("/proc/%1/cwd").arg(pid)) : QString(); return QFileInfo(d).isDir() ? d : dir; }
    QString label() const { return !given.isEmpty() ? given : !t.name.isEmpty() ? t.name : run.isEmpty() ? prof.name : QFileInfo(run[0]).fileName(); }
    bool busy() const { return pid > 0 && fd >= 0 && tcgetpgrp(fd) != pid; }   // na pierwszym planie działa coś poza powłoką

    // ---- rozmiar
    QSize ideal(int w, int h) const { return {w * cw + 2 * Pad + 12, h * ch + 2 * Pad}; }
    void fit() { const int w = (viewport()->width() - Pad - 2) / cw, h = (viewport()->height() - Pad - 2) / ch; if (w < 2 || h < 1 || !isVisible()) return; if (w != t.W || h != t.H) { a = b; ha = hb; t.resize(w, h); if (fd >= 0) { winsize s{ushort(h), ushort(w), 0, 0}; ioctl(fd, TIOCSWINSZ, &s); } refresh(); } if (!pid && !dead) start(); }
    void resizeEvent(QResizeEvent *) override { fit(); } void showEvent(QShowEvent *e) override { QAbstractScrollArea::showEvent(e); QTimer::singleShot(0, this, [this] { fit(); }); }
    int first() const { return t.alt ? int(t.hist.size()) : qBound(0, verticalScrollBar()->value(), int(t.hist.size())); }
    QRect cellRect(int r, int c, int n = 1) const { return {Pad + c * cw, Pad + r * ch, n * cw, ch}; }
    QRect cursorRect() const { return cellRect(int(t.hist.size()) - first() + t.y, t.x, 2).adjusted(-1, -1, 1, 1); }

    // ---- rysowanie
    void paintEvent(QPaintEvent *e) override {
        QPainter p(viewport()); const QColor ground = tone(0, t.rev); p.fillRect(e->rect(), ground); const int f = first(), H = int(t.hist.size()), r0 = qMax(0, (e->rect().top() - Pad) / ch), r1 = qMin((e->rect().bottom() - Pad) / ch, t.H - 1); Pos s0 = a, s1 = b; if (s1 < s0) std::swap(s0, s1); const QColor sel(scheme().sel), over = sel.lightnessF() > .5 ? QColor(0, 0, 0) : QColor(255, 255, 255);
        for (int r = r0; r <= r1; r++) {
            const int i = f + r; if (i >= t.rows()) break; auto &l = t.line(i).c; const qint64 abs = t.dropped + i; const int n = qMin(int(l.size()), t.W), sa = !(s0 < s1) || abs < s0.l || abs > s1.l ? 0 : abs == s0.l ? s0.c : 0, sb = !(s0 < s1) || abs < s0.l || abs > s1.l ? 0 : abs == s1.l ? s1.c : t.W;
            auto inks = [&](int x, QColor *k, QColor *g) { const vt::Cell c = x < n ? l[x] : vt::Cell(); quint32 fg = c.fg; if (c.a & vt::Bold && fg & vt::Idx && (fg & 255) < 8) fg += 8; *k = tone(fg, true); *g = tone(c.bg, false); if (bool(c.a & vt::Rev) != t.rev) std::swap(*k, *g); if (c.a & vt::Dim) *k = mix(*k, *g, .45); if (c.a & vt::Hide) *k = *g; if (x >= sa && x < sb) { *k = over; *g = sel; } };
            QColor k, g; for (int x = 0; x < qMax(n, sb);) { inks(x, &k, &g); int e2 = x + 1; QColor k2, g2; while (e2 < qMax(n, sb) && (inks(e2, &k2, &g2), g2 == g)) e2++; if (g != ground) p.fillRect(cellRect(r, x, e2 - x), g); x = e2; }
            for (int x = 0; x < n;) {
                const auto &c = l[x]; if (c.a & vt::Tail) { x++; continue; } inks(x, &k, &g); const int look = c.a & ~(vt::Wide | vt::Tail); auto plain = [&](const vt::Cell &q) { return (!q.c || (q.c >= 0x20 && q.c < 0x7f) || (q.c > 0xa0 && q.c < 0x180)) && !q.m[0]; }; int e2 = x + (c.a & vt::Wide ? 2 : 1); QString s; bool any = false;
                if (plain(c)) { e2 = x; QColor k2, g2; while (e2 < n && plain(l[e2]) && (l[e2].a & ~(vt::Wide | vt::Tail)) == look && l[e2].link == c.link && (inks(e2, &k2, &g2), k2 == k)) { s += QChar(l[e2].c ? char16_t(l[e2].c) : u' '); any |= l[e2].c > ' '; e2++; } }
                else { any = true; s = QString::fromUcs4(&c.c, 1); for (auto m : c.m) if (m) s += QString::fromUcs4(&m, 1); }
                const QRect q = cellRect(r, x, e2 - x); if (any && !(c.a & vt::Hide)) { if (!plain(c) && drawn(c.c)) drawGlyph(p, q, c.c, k); else { p.setPen(k); p.setFont(font[(c.a & vt::Bold ? 1 : 0) | (c.a & vt::Italic ? 2 : 0)]); p.drawText(QPointF(q.x(), q.y() + base), s); } }
                const int th = qMax(1, ch / 16), uy = q.y() + qMin(base + 2, ch - 2 * th); if (c.a & (vt::Under | vt::Under2)) p.fillRect(q.x(), uy, q.width(), th, k); if (c.a & vt::Under2) p.fillRect(q.x(), uy - 2 * th, q.width(), th, k); if (c.a & vt::Strike) p.fillRect(q.x(), q.y() + base - ch / 4, q.width(), th, k); if (c.a & vt::Over) p.fillRect(q.x(), q.y(), q.width(), th, k);
                if (c.a & vt::Curly) { p.setRenderHint(QPainter::Antialiasing); QPainterPath w; w.moveTo(q.x(), uy); const double d = qMax(2.0, cw / 4.0); int m = 0; for (double z = q.x(); z < q.right(); z += 2 * d) w.quadTo(z + d, uy + (m++ % 2 ? 2 * d : -2 * d) * .6, z + 2 * d, uy); p.setPen(QPen(k, th)); p.setBrush(Qt::NoBrush); p.setClipRect(q); p.drawPath(w); p.setClipping(false); p.setRenderHint(QPainter::Antialiasing, false); }
                if (c.link && !(c.a & (vt::Under | vt::Under2 | vt::Curly))) for (int z = q.x(); z < q.right(); z += 4) p.fillRect(z, uy, 2, 1, k); x = e2;
            }
            if (ha < hb && abs >= ha.l && abs <= hb.l) { const int x0 = abs == ha.l ? ha.c : 0, x1 = abs == hb.l ? hb.c : t.W; p.fillRect(Pad + x0 * cw, Pad + r * ch + qMin(base + 2, ch - 2), (x1 - x0) * cw, 1, tone(0, true)); }
        }
        if (const int r = H - f + t.y; t.show && r >= 0 && r < t.H && !dead) {
            auto &l = t.line(H + t.y).c; const vt::Cell c = t.x < l.size() ? l[t.x] : vt::Cell(); QRect q = cellRect(r, t.x, c.a & vt::Wide ? 2 : 1); const QColor k = tone(0, true, 258); const int own = opt("cursor", 0).toInt(), shape = t.cursor ? t.cursor <= 2 ? 1 : t.cursor <= 4 ? 2 : 0 : own; const bool steady = t.cursor && t.cursor % 2 == 0;   // 0 kreska, 1 prostokąt, 2 podkreślenie
            if (!hasFocus()) { p.setPen(k); p.setBrush(Qt::NoBrush); p.drawRect(q.adjusted(0, 0, -1, -1)); }
            else if (lit || steady) { if (shape == 0) p.fillRect(q.x(), q.y(), qMax(1, cw / 8 + 1), ch, k); else if (shape == 2) p.fillRect(q.x(), q.bottom() - qMax(2, ch / 8) + 1, q.width(), qMax(2, ch / 8), k); else { p.fillRect(q, k); if (c.c > ' ') { const QColor i = k.lightnessF() > .5 ? QColor(0, 0, 0) : QColor(255, 255, 255); if (drawn(c.c)) drawGlyph(p, q, c.c, i); else { p.setPen(i); p.setFont(font[c.a & vt::Bold ? 1 : 0]); p.drawText(QPointF(q.x(), q.y() + base), QString::fromUcs4(&c.c, 1)); } } } }
        }
        if (many && hasFocus()) { p.setPen(accent()); p.setBrush(Qt::NoBrush); p.drawRect(viewport()->rect().adjusted(0, 0, -1, -1)); }
    }

    // ---- zaznaczenie i schowek
    void clearSel() { if (a == b) return; a = b; viewport()->update(); }
    Pos posAt(QPoint q, bool half) const { const int c = half ? (q.x() - Pad + cw / 2) : (q.x() - Pad), r = (q.y() - Pad) < 0 ? 0 : (q.y() - Pad) / ch; return {t.dropped + qMin(first() + qMin(r, t.H - 1), t.rows() - 1), qBound(0, c < 0 ? 0 : c / cw, half ? t.W : t.W - 1)}; }
    const vt::Line *lineAt(qint64 l) const { const qint64 i = l - t.dropped; return i < 0 || i >= t.rows() ? nullptr : &t.line(int(i)); }
    char32_t charAt(qint64 l, int c) const { auto q = lineAt(l); if (!q || c >= q->c.size()) return ' '; if (q->c[c].a & vt::Tail && c) c--; return q->c[c].c ? q->c[c].c : ' '; }
    static int sort(char32_t c) { static const QString w = " /\\()\"'-.,:;<>~!@#$%^&*|+=[]{}~?│"; return c == ' ' || !c ? 0 : c < 0x10000 && w.contains(QChar(char16_t(c))) ? 1 : 2; }   // granice słów jak w Windows Terminal
    void grow(Pos *s, Pos *e) const { if (kind == 2) { const int k = sort(charAt(s->l, s->c)), m = sort(charAt(e->l, qMin(e->c, t.W - 1))); while (s->c > 0 && sort(charAt(s->l, s->c - 1)) == k) s->c--; while (e->c < t.W && sort(charAt(e->l, e->c)) == m) e->c++; } if (kind == 3) { s->c = 0; e->c = t.W; while (auto q = lineAt(s->l - 1)) { if (!q->wrap) break; s->l--; } while (auto q = lineAt(e->l)) { if (!q->wrap) break; e->l++; } } }
    void stretch() { Pos s = from, e = posAt(mouse, kind == 1); if (e < s) std::swap(s, e); grow(&s, &e); a = s; b = e; viewport()->update(); }
    QString picked(Pos s, Pos e) const {
        if (e < s) std::swap(s, e); QString o; for (qint64 l = s.l; l <= e.l; l++) { auto q = lineAt(l); if (!q) continue; const int x0 = l == s.l ? s.c : 0, x1 = qMin(l == e.l ? e.c : t.W, int(q->c.size())); QString r; for (int x = x0; x < x1; x++) { auto &c = q->c[x]; if (c.a & vt::Tail) continue; const char32_t k = c.c ? c.c : ' '; r += QString::fromUcs4(&k, 1); for (auto m : c.m) if (m) r += QString::fromUcs4(&m, 1); }
            const bool more = q->wrap && l < e.l; if (!more) while (r.endsWith(' ')) r.chop(1); o += r; if (l < e.l && !more) o += '\n'; } return o;
    }
    bool copy() { if (a == b) return false; QGuiApplication::clipboard()->setText(picked(a, b)); clearSel(); return true; }
    void paste(QString s) {
        s.replace("\r\n", "\n").replace('\r', '\n'); QString o; for (QChar c : s) if (c == '\n' || c == '\t' || (c >= u' ' && c != QChar(0x7f) && !(c >= QChar(0x80) && c < QChar(0xa0)))) o += c; if (o.count('\n') == 1 && o.endsWith('\n') && !t.paste) o.chop(1); if (o.isEmpty()) return;   // znaki sterujące ze schowka nie trafiają do programu
        if (o.contains('\n') && !t.paste && QMessageBox::warning(window(), TR("Terminal"), TR("Wklejany tekst ma kilka wierszy. Program może od razu wykonać je jako polecenia. Wkleić mimo to?"), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
        QByteArray d = o.replace('\n', '\r').toUtf8(); if (t.paste) d = "\033[200~" + d + "\033[201~"; type(d);
    }
    void paste() { paste(QGuiApplication::clipboard()->text()); }

    // ---- szukanie: dalej w górę albo w dół od zaznaczenia
    bool find(const QString &s, bool up, bool cs) {
        if (s.isEmpty()) { clearSel(); return true; } const auto how = cs ? Qt::CaseSensitive : Qt::CaseInsensitive; const int n = t.rows(); Pos s0 = a, s1 = b; if (s1 < s0) std::swap(s0, s1); const bool have = !(a == b); const int at = have ? int((up ? s0 : s1).l - t.dropped) : up ? n - 1 : 0;
        for (int k = 0; k <= n; k++) { const int i = ((at + (up ? -k : k)) % n + n) % n; QString r; QList<int> col; auto &l = t.line(i).c; for (int x = 0; x < l.size(); x++) { if (l[x].a & vt::Tail) continue; const char32_t c = l[x].c ? l[x].c : ' '; const QString q = QString::fromUcs4(&c, 1); for (int z = 0; z < q.size(); z++) col << x; r += q; } col << int(l.size()); int j;
            if (up) { int lim = r.size(); if (k == 0 && have) { lim = 0; while (lim < col.size() && col[lim] < s0.c) lim++; if (lim < s.size() && lim == 0) continue; j = r.lastIndexOf(s, qMax(-1, lim - 1), how); if (lim == 0) j = -1; } else j = r.lastIndexOf(s, -1, how); } else { int beg = 0; if (k == 0 && have) while (beg < col.size() && col[beg] < s1.c) beg++; j = r.indexOf(s, beg, how); }
            if (j < 0) continue; a = {t.dropped + i, col[j]}; b = {t.dropped + i, col[qMin(j + int(s.size()), int(col.size()) - 1)]}; auto bar = verticalScrollBar(); if (i < first() || i >= first() + t.H) bar->setValue(i - t.H / 2); viewport()->update(); return true; }
        clearSel(); return false;
    }

    // ---- adresy: OSC 8 albo tekst wyglądający na adres
    QString linkAt(Pos q, Pos *s, Pos *e) const {
        auto l = lineAt(q.l); if (!l || q.c >= l->c.size()) return {}; if (const int k = l->c[q.c].link) { *s = *e = q; while (s->c > 0 && l->c[s->c - 1].link == k) s->c--; while (e->c < l->c.size() && l->c[e->c].link == k) e->c++; return t.links.value(k - 1); }
        qint64 top = q.l; while (auto p = lineAt(top - 1)) { if (!p->wrap || q.l - top > 20) break; top--; } qint64 end = q.l; while (auto p = lineAt(end)) { if (!p->wrap || end - q.l > 20) break; end++; } QString r; for (qint64 i = top; i <= end; i++) for (int x = 0; x < t.W; x++) { const char32_t c = charAt(i, x); r += c < 0x10000 ? QChar(char16_t(c)) : QChar('?'); }
        static const QRegularExpression re("\\b(?:https?|ftp)://[^\\s\"'<>`|\\\\^{}]+"); const int at = int(q.l - top) * t.W + q.c; for (auto i = re.globalMatch(r); i.hasNext();) { auto m = i.next(); QString u = m.captured(); while (!u.isEmpty() && (QString(".,;:!?…").contains(u.back()) || (u.back() == ')' && u.count('(') < u.count(')')) || (u.back() == ']' && u.count('[') < u.count(']')))) u.chop(1); const int x = int(m.capturedStart()), y = x + int(u.size()); if (at >= x && at < y) { *s = {top + x / t.W, x % t.W}; *e = {top + y / t.W, y % t.W}; return u; } } return {};
    }
    void aim(Qt::KeyboardModifiers m) {   // Ctrl nad adresem podkreśla go i pokazuje, dokąd prowadzi
        Pos s{0, 0}, e{0, 0}; QString u = m & Qt::ControlModifier && viewport()->rect().contains(mouse) ? linkAt(posAt(mouse, false), &s, &e) : QString(); if (u == hover && s == ha && e == hb) return; if (u.isEmpty()) s = e = {0, 0}; ha = s; hb = e; if (u != hover) { hover = u; if (u.isEmpty()) QToolTip::hideText(); else QToolTip::showText(viewport()->mapToGlobal(mouse + QPoint(0, 12)), u.toHtmlEscaped(), viewport()); } viewport()->setCursor(!u.isEmpty() ? Qt::PointingHandCursor : t.mouse ? Qt::ArrowCursor : Qt::IBeamCursor); viewport()->update();
    }
    static void open(const QString &u) { const QUrl q(u, QUrl::StrictMode); if (q.isValid() && QStringList{"http", "https", "ftp", "mailto"}.contains(q.scheme().toLower())) QProcess::startDetached("xdg-open", {q.toString(QUrl::FullyEncoded)}); }

    // ---- mysz
    bool report(int code, QPoint q, bool up, Qt::KeyboardModifiers m) {
        if (!t.mouse || m & Qt::ShiftModifier) return false; const int x = qBound(0, (q.x() - Pad) / cw, t.W - 1), y = qBound(0, (q.y() - Pad) / ch, t.H - 1); if (m & Qt::AltModifier) code += 8; if (m & Qt::ControlModifier) code += 16;
        if (t.sgr) send(QString("\033[<%1;%2;%3%4").arg(code).arg(x + 1).arg(y + 1).arg(up ? 'm' : 'M').toLatin1()); else if (x < 223 && y < 223) { if (up) code = (code & ~3) | 3; send(QByteArray("\033[M") + char(32 + code) + char(33 + x) + char(33 + y)); } return true;
    }
    static int code(Qt::MouseButton b) { return b == Qt::LeftButton ? 0 : b == Qt::MiddleButton ? 1 : b == Qt::RightButton ? 2 : -1; }
    void mousePressEvent(QMouseEvent *e) override {
        mouse = e->pos(); if (e->button() == Qt::LeftButton && !hover.isEmpty()) { open(hover); return; } if (const int c = code(e->button()); c >= 0 && t.mouse && report(c, e->pos(), false, e->modifiers())) { button = c; lastCell = {-1, -1}; return; }
        if (e->button() == Qt::MiddleButton) { auto c = QGuiApplication::clipboard(); if (c->supportsSelection()) paste(c->text(QClipboard::Selection)); return; } if (e->button() == Qt::RightButton) { if (!copy()) paste(); return; } if (e->button() != Qt::LeftButton) return;
        if (e->modifiers() & Qt::ShiftModifier && !(a == b)) { drag = true; stretch(); return; } clicks = clicked.isValid() && clicked.elapsed() < QGuiApplication::styleHints()->mouseDoubleClickInterval() && (e->pos() - lastCell).manhattanLength() < 6 ? clicks % 3 + 1 : 1; clicked.start(); lastCell = e->pos(); kind = clicks; from = posAt(e->pos(), kind == 1); a = b = from; drag = true; edge.start(); if (kind > 1) stretch(); viewport()->update();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override { mousePressEvent(e); }
    void mouseMoveEvent(QMouseEvent *e) override {
        mouse = e->pos(); if (drag) { stretch(); return; } aim(e->modifiers()); if (t.mouse >= 1002 && (button >= 0 || t.mouse == 1003)) { const QPoint c((e->pos().x() - Pad) / cw, (e->pos().y() - Pad) / ch); if (c != lastCell) { lastCell = c; report(32 + (button < 0 ? 3 : button), e->pos(), false, e->modifiers()); } }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (button >= 0 && code(e->button()) == button) { report(button, e->pos(), true, e->modifiers()); button = -1; return; } if (e->button() != Qt::LeftButton || !drag) return; drag = false; edge.stop(); if (a == b) return; auto c = QGuiApplication::clipboard(); if (c->supportsSelection()) c->setText(picked(a, b), QClipboard::Selection); if (opt("copy", false).toBool()) c->setText(picked(a, b));
    }
    void leaveEvent(QEvent *) override { mouse = {-1, -1}; aim({}); }
    void wheelEvent(QWheelEvent *e) override {
        if (e->modifiers() & Qt::ControlModifier) { wheel += e->angleDelta().y(); if (const int n = wheel / 120) { wheel -= n * 120; if (zoomed) zoomed(n); } return; } int n = 0; const int d = e->pixelDelta().isNull() ? 0 : e->pixelDelta().y(); wheel += d ? d * 120 / (3 * ch) : e->angleDelta().y(); n = wheel / 40; wheel -= n * 40; if (!n) return;   // jeden ząbek kółka: trzy wiersze
        if (t.mouse && !(e->modifiers() & Qt::ShiftModifier)) { for (int i = 0; i < qMax(1, qAbs(n) / 3); i++) report(n > 0 ? 64 : 65, e->position().toPoint(), false, e->modifiers()); return; } if (t.alt) { if (t.altScroll) for (int i = 0; i < qAbs(n); i++) send(QByteArray(t.appCur ? "\033O" : "\033[") + (n > 0 ? 'A' : 'B')); return; } auto b = verticalScrollBar(); b->setValue(b->value() - n);
    }
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls() || e->mimeData()->hasText()) e->acceptProposedAction(); } void dragMoveEvent(QDragMoveEvent *e) override { e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override { QStringList l; for (auto &u : e->mimeData()->urls()) if (u.isLocalFile()) l << '\'' + u.toLocalFile().replace('\'', "'\\''") + '\''; paste(l.isEmpty() ? e->mimeData()->text() : l.join(' ')); e->acceptProposedAction(); setFocus(); }

    // ---- klawiatura
    QByteArray encode(QKeyEvent *e) const {
        const auto m = e->modifiers(); const bool sh = m & Qt::ShiftModifier, ct = m & Qt::ControlModifier, al = m & Qt::AltModifier; const int k = e->key(), mod = 1 + sh + 2 * al + 4 * ct; const QByteArray esc = al ? "\033" : "", ms = QByteArray::number(mod);
        auto arrow = [&](char f) { return mod > 1 ? "\033[1;" + ms + f : QByteArray(t.appCur ? "\033O" : "\033[") + f; }; auto til = [&](int n) { return "\033[" + QByteArray::number(n) + (mod > 1 ? ';' + ms : QByteArray()) + '~'; };
        switch (k) {
        case Qt::Key_Up: return arrow('A'); case Qt::Key_Down: return arrow('B'); case Qt::Key_Right: return arrow('C'); case Qt::Key_Left: return arrow('D'); case Qt::Key_Home: return arrow('H'); case Qt::Key_End: return arrow('F'); case Qt::Key_Insert: return til(2); case Qt::Key_Delete: return til(3); case Qt::Key_PageUp: return til(5); case Qt::Key_PageDown: return til(6);
        case Qt::Key_F1: case Qt::Key_F2: case Qt::Key_F3: case Qt::Key_F4: { const char f = char('P' + k - Qt::Key_F1); return mod > 1 ? "\033[1;" + ms + f : QByteArray("\033O") + f; } case Qt::Key_F5: return til(15); case Qt::Key_F6: case Qt::Key_F7: case Qt::Key_F8: case Qt::Key_F9: case Qt::Key_F10: return til(17 + k - Qt::Key_F6); case Qt::Key_F11: case Qt::Key_F12: return til(23 + k - Qt::Key_F11);
        case Qt::Key_Backspace: return esc + (ct ? "\b" : "\x7f"); case Qt::Key_Tab: return sh ? QByteArray("\033[Z") : esc + "\t"; case Qt::Key_Backtab: return "\033[Z"; case Qt::Key_Return: case Qt::Key_Enter: return esc + "\r"; case Qt::Key_Escape: return esc + "\033"; }
        if (ct) { if (k >= Qt::Key_A && k <= Qt::Key_Z) return esc + char(k - 64); switch (k) { case Qt::Key_Space: case Qt::Key_At: case Qt::Key_2: return esc + QByteArray(1, '\0'); case Qt::Key_BracketLeft: case Qt::Key_3: return esc + "\033"; case Qt::Key_Backslash: case Qt::Key_4: return esc + "\x1c"; case Qt::Key_BracketRight: case Qt::Key_5: return esc + "\x1d"; case Qt::Key_AsciiCircum: case Qt::Key_6: return esc + "\x1e"; case Qt::Key_Underscore: case Qt::Key_Slash: case Qt::Key_Minus: case Qt::Key_7: return esc + "\x1f"; case Qt::Key_8: return esc + "\x7f"; } }
        const QString s = e->text(); if (s.isEmpty() || (s[0] < u' ' && !ct)) return {}; return esc + s.toUtf8();
    }
    bool event(QEvent *e) override { if (e->type() == QEvent::ShortcutOverride) { e->accept(); return true; } return QAbstractScrollArea::event(e); } bool focusNextPrevChild(bool) override { return false; }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Control) aim(e->modifiers() | Qt::ControlModifier); if (hot && hot(e)) return; const auto m = e->modifiers() & ~Qt::KeypadModifier; auto bar = verticalScrollBar();
        if (dead) { if (e->key() == Qt::Key_D && m == Qt::ControlModifier) { if (gone) gone(); } else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { t.feed("\r\n", 2); start(); } return; }
        if (m == (Qt::ControlModifier | Qt::ShiftModifier) && !t.alt) switch (e->key()) { case Qt::Key_Up: bar->setValue(bar->value() - 1); return; case Qt::Key_Down: bar->setValue(bar->value() + 1); return; case Qt::Key_PageUp: bar->setValue(bar->value() - t.H); return; case Qt::Key_PageDown: bar->setValue(bar->value() + t.H); return; case Qt::Key_Home: bar->setValue(0); return; case Qt::Key_End: bar->setValue(bar->maximum()); return; }
        if (m == Qt::ShiftModifier && !t.alt && (e->key() == Qt::Key_PageUp || e->key() == Qt::Key_PageDown)) { bar->setValue(bar->value() + (e->key() == Qt::Key_PageUp ? -t.H : t.H)); return; } if (!(a == b)) { if (e->key() == Qt::Key_C && m == Qt::ControlModifier) { copy(); return; } if (e->key() == Qt::Key_Escape) { clearSel(); return; } }
        type(encode(e));
    }
    void keyReleaseEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Control) aim({}); } void inputMethodEvent(QInputMethodEvent *e) override { if (!e->commitString().isEmpty()) type(e->commitString().toUtf8()); e->accept(); }
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override { if (q == Qt::ImCursorRectangle) return cursorRect(); if (q == Qt::ImEnabled) return true; return QAbstractScrollArea::inputMethodQuery(q); }
    void focusInEvent(QFocusEvent *) override { lit = true; blink.start(); if (t.focus) send("\033[I"); if (focused) focused(); viewport()->update(); } void focusOutEvent(QFocusEvent *) override { blink.stop(); lit = true; aim({}); if (t.focus) send("\033[O"); viewport()->update(); }
};

struct Down : QAbstractButton {   // strzałka obok „+”: lista powłok i ustawienia
    Live live{this}; Down() { setToolTip(TR("Nowa karta z wybraną powłoką")); setAccessibleName(toolTip()); setAttribute(Qt::WA_Hover); setFocusPolicy(Qt::NoFocus); setFixedSize(28, 32); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); QColor k = Frame::get().text(); const double h = live("h", isDown() ? .7 : underMouse() ? .54 : 0); QColor q = k; q.setAlpha(qRound(26 * h)); box(p, rect(), q, 4); k.setAlpha(200); chevron(p, {width() / 2.0, height() / 2.0}, 90, k); }
};
struct Finder : QWidget {   // pole wyszukiwania w prawym górnym rogu terminala
    QLineEdit *line = new QLineEdit; Btn *up, *down, *shut; QCheckBox *cs = new QCheckBox("Aa"); View *v; Finder(View *w) : QWidget(w), v(w) {
        auto h = new QHBoxLayout(this); h->setContentsMargins(8, 4, 6, 4); h->setSpacing(4); line->setPlaceholderText(TR("Znajdź")); line->setMinimumWidth(150); cs->setToolTip(TR("Uwzględniaj wielkość liter")); h->addWidget(line, 1); h->addWidget(cs); for (auto [b, i, s] : {std::tuple(&up, "up", TR("Poprzedni (Enter)")), std::tuple(&down, "down", TR("Następny (Shift+Enter)")), std::tuple(&shut, "x", TR("Zamknij (Esc)"))}) { *b = new Btn(i, s); (*b)->setFixedSize(30, 28); (*b)->setFocusPolicy(Qt::NoFocus); h->addWidget(*b); }
        connect(up, &QAbstractButton::clicked, this, [this] { go(true); }); connect(down, &QAbstractButton::clicked, this, [this] { go(false); }); connect(shut, &QAbstractButton::clicked, this, [this] { done(); }); connect(line, &QLineEdit::textEdited, this, [this] { v->a = v->b; go(true); }); connect(cs, &QCheckBox::toggled, this, [this] { v->a = v->b; go(true); }); line->installEventFilter(this); v->installEventFilter(this); place(); show(); raise(); line->setFocus();
    }
    void go(bool u) { const bool ok = v->find(line->text(), u, cs->isChecked()); line->setStyleSheet(ok ? "" : "QLineEdit{color:#e74856}"); } void done() { v->setFocus(); hide(); deleteLater(); }
    void place() { const int w = qMin(380, v->width() - 30); setGeometry(v->width() - w - 18, 6, w, 38); }
    bool eventFilter(QObject *o, QEvent *e) override { if (o == v && e->type() == QEvent::Resize) place(); if (o == line && e->type() == QEvent::KeyPress) { auto k = static_cast<QKeyEvent *>(e); if (k->key() == Qt::Key_Escape) { done(); return true; } if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) { go(!(k->modifiers() & Qt::ShiftModifier)); return true; } } return false; }
    void paintEvent(QPaintEvent *) override { QPainter p(this); box(p, rect(), palette().color(QPalette::Window), radius(), ink(60)); }
};

struct Sample : QWidget {   // podgląd schematu i czcionki w ustawieniach
    Sample() { setFixedHeight(132); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); auto &s = scheme(); box(p, rect(), QColor(s.bg), radius(), ink(40)); QFont f(family()); f.setPixelSize(qRound(qBound(5, opt("size", 12).toInt(), 24) * 96 / 72.0)); p.setFont(f); const QFontMetrics m(f); int x = 14, y = 12 + m.ascent(); auto put = [&](const QString &t, QRgb c) { p.setPen(QColor(c)); p.drawText(x, y, t); x += m.horizontalAdvance(t); }; put("user@atomde", s.c[10]); put(":", s.fg); put("~", s.c[12]); put("$ ls ", s.fg); put("--color", s.c[11]); x = 14; y += m.height(); put("docs  ", s.c[12]); put("start.sh  ", s.c[10]); put("README.md", s.fg);
        for (int i = 0; i < 16; i++) box(p, QRectF(14 + i % 8 * 26, height() - 48 + i / 8 * 19, 22, 15), QColor(s.c[i]), 3, ink(30)); const int w = m.horizontalAdvance("~$ "); x = width() - w - 40; y = height() - 18; put("~$ ", s.fg); p.fillRect(opt("cursor", 0).toInt() == 2 ? QRect(x, y + 2, m.horizontalAdvance('M'), 3) : QRect(x, y - m.ascent() + 2, opt("cursor", 0).toInt() ? m.horizontalAdvance('M') : 2, m.ascent()), QColor(s.cursor));
    }
};
struct Prefs : QScrollArea {
    std::function<void()> changed; Prefs() {
        setWidgetResizable(true); setFrameShape(NoFrame); auto w = new QWidget; auto out = new QHBoxLayout(w); auto c = new QWidget; c->setMaximumWidth(680); out->addStretch(); out->addWidget(c, 20); out->addStretch(); auto v = new QVBoxLayout(c); v->setContentsMargins(20, 18, 20, 20); v->setSpacing(6); auto h = new QLabel(TR("Ustawienia")); QFont f = h->font(); f.setPointSizeF(f.pointSizeF() * 1.7); f.setWeight(QFont::DemiBold); h->setFont(f); v->addWidget(h); auto s = new Sample; v->addWidget(s);
        auto row = [&](const QString &n, const QString &about, QWidget *x) { auto k = new Card; auto l = new QHBoxLayout(k); l->setContentsMargins(14, 8, 14, 8); auto t = new QVBoxLayout; t->setSpacing(1); t->addWidget(new QLabel(n)); if (!about.isEmpty()) { auto q = new QLabel(about); q->setWordWrap(true); q->setEnabled(false); t->addWidget(q); } l->addLayout(t, 1); x->setMinimumWidth(qobject_cast<QCheckBox *>(x) ? 0 : 190); x->setAccessibleName(n); l->addWidget(x); v->addWidget(k); }; auto put = [this, s](const char *k, const QVariant &x) { cfg().setValue(QString("terminal/") + k, x); cfg().sync(); s->update(); if (changed) changed(); };
        auto still = [](QWidget *x) { x->setFocusPolicy(Qt::StrongFocus); struct NoWheel : QObject { using QObject::QObject; bool eventFilter(QObject *o, QEvent *e) override { if (e->type() == QEvent::Wheel && !static_cast<QWidget *>(o)->hasFocus()) { e->ignore(); return true; } return false; } }; x->installEventFilter(new NoWheel(x)); };   // przewijanie strony nie zmienia wartości
        auto pr = new QComboBox; for (auto &p : profiles()) pr->addItem(p.name, p.exe); still(pr); row(TR("Domyślna powłoka"), TR("Otwierana w nowych kartach"), pr); connect(pr, &QComboBox::activated, this, [=](int i) { put("profile", pr->itemData(i)); });
        auto sc = new QComboBox; for (auto &k : kSchemes) { QPixmap m(16, 16); QPainter p(&m); p.fillRect(0, 0, 16, 16, QColor(k.bg)); for (int i = 0; i < 4; i++) p.fillRect(2 + i % 2 * 6, 2 + i / 2 * 6, 6, 6, QColor(k.c[9 + i])); p.end(); sc->addItem(m, k.name); } sc->setCurrentText(scheme().name); still(sc); row(TR("Schemat kolorów"), {}, sc); connect(sc, &QComboBox::activated, this, [=] { put("scheme", sc->currentText()); });
        auto fo = new QComboBox; for (auto &n : QFontDatabase::families()) if (QFontDatabase::isFixedPitch(n) && !QFontDatabase::isPrivateFamily(n)) fo->addItem(n); if (fo->findText(family()) < 0) fo->insertItem(0, family()); fo->setCurrentText(family()); still(fo); row(TR("Czcionka"), QFontDatabase::hasFamily("Cascadia Mono") || QFontDatabase::hasFamily("Cascadia Code") ? QString() : TR("Czcionkę z Windows Terminal zawiera pakiet fonts-cascadia-code"), fo); connect(fo, &QComboBox::activated, this, [=] { put("font", fo->currentText()); });
        auto spin = [&](int lo, int hi, int val) { auto x = new QSpinBox; x->setRange(lo, hi); x->setValue(val); x->setKeyboardTracking(false); still(x); return x; }; auto si = spin(5, 72, opt("size", 12).toInt()); row(TR("Rozmiar czcionki"), {}, si); connect(si, &QSpinBox::valueChanged, this, [=](int i) { put("size", i); });
        auto cu = new QComboBox; cu->addItems({TR("Kreska"), TR("Prostokąt"), TR("Podkreślenie")}); cu->setCurrentIndex(opt("cursor", 0).toInt()); still(cu); row(TR("Kształt kursora"), {}, cu); connect(cu, &QComboBox::activated, this, [=](int i) { put("cursor", i); }); auto hi = spin(0, 200000, opt("history", 9001).toInt()); hi->setSingleStep(1000); row(TR("Liczba wierszy historii"), {}, hi); connect(hi, &QSpinBox::valueChanged, this, [=](int i) { put("history", i); });
        auto co = new QCheckBox; co->setChecked(opt("copy", false).toBool()); row(TR("Kopiuj od razu po zaznaczeniu"), {}, co); connect(co, &QCheckBox::toggled, this, [=](bool b) { put("copy", b); }); auto de = new QCheckBox; de->setChecked(newTerminal()); row(TR("Używaj zamiast Wiersza poleceń"), TR("Wiersz poleceń i programy tekstowe otwierają się w tym oknie"), de); connect(de, &QCheckBox::toggled, this, [=](bool b) { put("style", b ? "wt" : "reactos"); }); v->addStretch(); setWidget(w); w->setAutoFillBackground(true);
    }
};

struct Page : QWidget { QPointer<View> last; QVBoxLayout *l; Page() { l = new QVBoxLayout(this); l->setContentsMargins(0, 0, 0, 0); l->setSpacing(0); } QList<View *> all() const { return kids<View>(this); } };
struct Window : TabWindow {
    QStackedWidget *pages = new QStackedWidget; Down *down = new Down; int zoom = 0; bool sure = false; QIcon pic = icon("shell3");
    QWidget *page(int i) const { return tabs->tabData(i).value<QWidget *>(); } Page *cur() const { return dynamic_cast<Page *>(page(tabs->currentIndex())); } View *view() const { auto p = cur(); return p ? p->last.data() : nullptr; }
    int indexOf(QWidget *w) const { for (int i = 0; i < tabs->count(); i++) if (page(i) == w) return i; return -1; }

    View *make(Page *pg, const Profile &p, const QStringList &cmd, const QString &dir) {
        auto v = new View(p, cmd, dir); v->zoom = zoom; v->look(); v->hot = [this](QKeyEvent *e) { return hot(e); }; v->titled = [this, pg] { name(pg); }; v->focused = [this, v, pg] { pg->last = v; name(pg); }; v->gone = [this, v] { QTimer::singleShot(0, this, [this, q = QPointer<View>(v)] { if (q) drop(q); }); }; v->zoomed = [this](int n) { magnify(zoom + n); }; return v;
    }
    int add(QWidget *w, const QIcon &i, const QString &t) { const int n = tabs->addTab(i, t); tabs->setTabData(n, QVariant::fromValue<QWidget *>(w)); pages->addWidget(w); tabs->setCurrentIndex(n); turn(n); return n; }
    void open(const Profile &p, const QStringList &cmd = {}, const QString &dir = QDir::homePath()) { auto pg = new Page; auto v = make(pg, p, cmd, dir); pg->last = v; pg->l->addWidget(v); add(pg, pic, v->label()); v->setFocus(); }
    void prefs() { for (int i = 0; i < tabs->count(); i++) if (dynamic_cast<Prefs *>(page(i)) && !tabs->closing.contains(page(i))) { tabs->setCurrentIndex(i); return; } auto p = new Prefs; p->changed = [this] { for (auto v : kids<View>(this)) v->look(); paint(); }; add(p, QIcon(sign("settings", ink(), card())), TR("Ustawienia")); p->setFocus(); }
    void name(Page *p) { const int i = indexOf(p); if (i < 0 || !p->last) return; const QString s = p->last->label(); tabs->setTabText(i, s); tabs->setTabToolTip(i, s.toHtmlEscaped()); if (p == cur()) setWindowTitle(s); }
    void paint() { const bool t = cur(); tabs->face = t ? QColor(scheme().bg) : QColor(); tabs->word = t ? QColor(scheme().fg) : QColor(); tabs->update(); }   // karta zlewa się z terminalem pod nią
    void turn(int i) { auto w = i >= 0 ? page(i) : nullptr; if (!w) return; pages->setCurrentWidget(w); paint(); if (auto p = dynamic_cast<Page *>(w)) { name(p); if (p->last) p->last->setFocus(); } else { setWindowTitle(tabs->tabText(i)); w->setFocus(); } }
    void step(int d) { int i = tabs->currentIndex(); if (i < 0) return; do i = (i + d + tabs->count()) % tabs->count(); while (tabs->closing.contains(page(i)) && i != tabs->currentIndex()); tabs->setCurrentIndex(i); }
    void shut(int i) { if (i < 0 || i >= tabs->count()) return; auto w = page(i); if (tabs->closing.contains(w)) return; if (tabs->alive() == 1) { sure = true; close(); return; } if (i == tabs->currentIndex()) { int j = i; for (int d : {1, -1}) if (j == i) for (int k = i + d; k >= 0 && k < tabs->count(); k += d) if (!tabs->closing.contains(page(k))) { j = k; break; } tabs->setCurrentIndex(j); } tabs->drop(w); }
    void gone(QWidget *w) { tabs->closing.remove(w); tabs->wide.v.remove(Tabs::key(w)); if (const int i = indexOf(w); i >= 0) tabs->removeTab(i); pages->removeWidget(w); w->deleteLater(); }
    void magnify(int z) { zoom = qBound(5 - opt("size", 12).toInt(), z, 60); for (auto v : kids<View>(this)) { v->zoom = zoom; v->look(); } }

    // ---- panele: karta dzielona na części, każda z własną powłoką
    void many(Page *p) { const auto l = p->all(); for (auto v : l) { v->many = l.size() > 1; v->viewport()->update(); } }
    void split(View *v, Qt::Orientation o) {
        auto pg = cur(); if (!pg || !v) return; const QSize z = v->size(); if ((o == Qt::Horizontal ? z.width() : z.height()) < (o == Qt::Horizontal ? 24 * v->cw : 6 * v->ch)) return; auto s = new QSplitter(o); s->setHandleWidth(2); s->setChildrenCollapsible(false); s->setStyleSheet("QSplitter::handle{background:rgba(128,128,128,90)}"); auto n = make(pg, v->prof, {}, v->cwd());
        if (auto q = qobject_cast<QSplitter *>(v->parentWidget())) { const int i = q->indexOf(v); const auto was = q->sizes(); q->insertWidget(i, s); s->addWidget(v); q->setSizes(was); } else { pg->l->removeWidget(v); pg->l->addWidget(s); s->addWidget(v); } s->addWidget(n); s->setSizes({500, 500}); v->show(); n->show(); many(pg); n->setFocus();
    }
    void drop(View *v) {   // zamknięty panel oddaje miejsce sąsiadowi
        Page *pg = nullptr; for (int i = 0; i < tabs->count(); i++) if (auto p = dynamic_cast<Page *>(page(i)); p && p->isAncestorOf(v)) pg = p; if (!pg) return; auto s = qobject_cast<QSplitter *>(v->parentWidget()); if (!s) { shut(indexOf(pg)); return; } auto o = s->widget(1 - s->indexOf(v)); v->hide(); v->gone = nullptr; v->focused = nullptr;
        if (auto q = qobject_cast<QSplitter *>(s->parentWidget())) { const int i = q->indexOf(s); const auto was = q->sizes(); s->hide(); q->insertWidget(i, o); v->setParent(nullptr); s->setParent(nullptr); q->setSizes(was); } else { pg->l->removeWidget(s); o->setParent(pg); pg->l->addWidget(o); v->setParent(nullptr); s->setParent(nullptr); } o->show(); v->deleteLater(); s->deleteLater(); auto l = pg->all(); auto to = dynamic_cast<View *>(o) ? dynamic_cast<View *>(o) : kids<View>(o).value(0); pg->last = to; many(pg); if (pg == cur() && to) to->setFocus(); name(pg);
    }
    bool move(int dx, int dy) {   // najbliższy panel w danym kierunku
        auto pg = cur(); auto v = view(); if (!v || pg->all().size() < 2) return false; const QRect r(v->mapTo(pg, QPoint()), v->size()); View *best = nullptr; int d = INT_MAX; for (auto o : pg->all()) { if (o == v) continue; const QRect q(o->mapTo(pg, QPoint()), o->size()); const int gap = dx > 0 ? q.left() - r.right() : dx < 0 ? r.left() - q.right() : dy > 0 ? q.top() - r.bottom() : r.top() - q.bottom(); const bool side = dx ? q.top() <= r.bottom() && q.bottom() >= r.top() : q.left() <= r.right() && q.right() >= r.left(); if (gap >= -2 && side && gap < d) { d = gap; best = o; } } if (best) best->setFocus(); return true;
    }
    bool stretch(int dx, int dy) {
        auto v = view(); if (!v || cur()->all().size() < 2) return false; for (QWidget *w = v; auto s = qobject_cast<QSplitter *>(w->parentWidget()); w = s) { if ((s->orientation() == Qt::Horizontal) != bool(dx)) continue; auto z = s->sizes(); const int d = (dx + dy) * (dx ? 3 * v->cw : 2 * v->ch); z[0] += d; z[1] -= d; s->setSizes(z); break; } return true;
    }

    bool hot(QKeyEvent *e) {   // skróty jak w Windows Terminal
        const auto m = e->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier); const int k = e->key(), n = int(e->nativeScanCode()) - 9; const auto CS = Qt::ControlModifier | Qt::ShiftModifier, CA = Qt::ControlModifier | Qt::AltModifier, AS = Qt::AltModifier | Qt::ShiftModifier; auto v = view(); const bool digit = n >= 1 && n <= 9;   // cyfry według miejsca na klawiaturze
        if (k == Qt::Key_F11 || (k == Qt::Key_Return && m == Qt::AltModifier)) { if (isFullScreen()) showNormal(); else showFullScreen(); return true; } if (k == Qt::Key_Tab && m == Qt::ControlModifier) { step(1); return true; } if ((k == Qt::Key_Backtab || k == Qt::Key_Tab) && m == CS) { step(-1); return true; }
        if (m == Qt::ControlModifier) { if (k == Qt::Key_Comma) { prefs(); return true; } if (k == Qt::Key_Plus || k == Qt::Key_Equal) { magnify(zoom + 1); return true; } if (k == Qt::Key_Minus) { magnify(zoom - 1); return true; } if (k == Qt::Key_0) { magnify(0); return true; } if (k == Qt::Key_Insert && v) { v->copy(); return true; } }
        if (m == Qt::ShiftModifier && k == Qt::Key_Insert && v) { v->paste(); return true; } if (m == CA && digit) { const int i = n == 9 ? tabs->count() - 1 : n - 1; if (i < tabs->count()) tabs->setCurrentIndex(i); return true; }
        if (m == CS) { if (digit) { const auto l = profiles(); if (n <= l.size()) open(l[n - 1]); return true; } switch (k) { case Qt::Key_T: open(profiles()[0]); return true; case Qt::Key_N: QProcess::startDetached(QCoreApplication::applicationFilePath(), {"terminal"}, QDir::homePath()); return true; case Qt::Key_D: again(tabs->currentIndex()); return true; case Qt::Key_W: if (v && cur()->all().size() > 1) drop(v); else ask(tabs->currentIndex()); return true;
            case Qt::Key_C: if (v) v->copy(); return true; case Qt::Key_V: if (v) v->paste(); return true; case Qt::Key_F: if (v) { if (auto f = kids<Finder>(v).value(0)) f->line->setFocus(); else new Finder(v); } return true; case Qt::Key_A: if (v) { int n = v->t.rows() - 1; auto blank = [v](int i) { for (auto &c : v->t.line(i).c) if (c.c > U' ') return false; return true; }; while (n > 0 && blank(n)) n--; v->a = {v->t.dropped, 0}; v->b = {v->t.dropped + n, v->t.W}; v->viewport()->update(); } return true; case Qt::Key_Space: menu(); return true; } }
        if (m == AS || m == (AS | Qt::ControlModifier)) { if (k == Qt::Key_Plus || k == Qt::Key_Equal) { split(v, Qt::Horizontal); return true; } if (k == Qt::Key_Minus || k == Qt::Key_Underscore) { split(v, Qt::Vertical); return true; } } if (m == AS) switch (k) { case Qt::Key_Left: return stretch(-1, 0); case Qt::Key_Right: return stretch(1, 0); case Qt::Key_Up: return stretch(0, -1); case Qt::Key_Down: return stretch(0, 1); }
        if (m == Qt::AltModifier) switch (k) { case Qt::Key_Left: return move(-1, 0); case Qt::Key_Right: return move(1, 0); case Qt::Key_Up: return move(0, -1); case Qt::Key_Down: return move(0, 1); } return false;
    }
    void again(int i) { if (auto p = dynamic_cast<Page *>(page(i)); p && p->last) open(p->last->prof, {}, p->last->cwd()); }
    bool agree(const QList<View *> &l, const QString &q) { bool b = false; for (auto v : l) b |= v->busy(); return !b || QMessageBox::question(this, TR("Terminal"), q, QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes; }
    void ask(int i) { if (auto p = dynamic_cast<Page *>(page(i)); p && !agree(p->all(), TR("W tej karcie nadal działa program. Zamknąć ją?"))) return; shut(i); }
    void menu() {
        QMenu m; int n = 1; for (auto &p : profiles()) { auto a = m.addAction(pic, p.name + (n < 10 ? QString("\tCtrl+Shift+%1").arg(n) : QString()), this, [this, p] { open(p); }); Q_UNUSED(a); n++; } m.addSeparator(); auto v = view(); m.addAction(TR("Podziel w &prawo") + "\tAlt+Shift++", this, [this, v] { split(v, Qt::Horizontal); })->setEnabled(v); m.addAction(TR("Podziel w &dół") + "\tAlt+Shift+-", this, [this, v] { split(v, Qt::Vertical); })->setEnabled(v); m.addAction(TR("&Znajdź") + "\tCtrl+Shift+F", this, [this, v] { if (v && !kids<Finder>(v).value(0)) new Finder(v); })->setEnabled(v); m.addSeparator(); m.addAction(QIcon(sign("settings", ink(), card())), TR("&Ustawienia") + "\tCtrl+,", this, [this] { prefs(); }); m.addAction(TR("&Informacje"), this, [this] { about(this, TR("Terminal"), pic, TR("Wygląd, schematy kolorów i skróty według Windows Terminal (Microsoft, licencja MIT).")); }); m.exec(down->mapToGlobal(QPoint(0, down->height() + 2)));
    }
    void tabMenu(QPoint q) {
        const int i = tabs->tabAt(q); if (i < 0) return; auto w = QPointer<QWidget>(page(i)); auto p = dynamic_cast<Page *>(page(i)); QMenu m; m.addAction(TR("&Powiel kartę") + "\tCtrl+Shift+D", this, [this, i] { again(i); })->setEnabled(p); m.addAction(TR("Zmień &nazwę karty..."), this, [this, p] { if (!p->last) return; bool ok; const QString s = QInputDialog::getText(this, TR("Terminal"), TR("Nazwa karty (puste pole przywraca automatyczną):"), QLineEdit::Normal, p->last->label(), &ok); if (ok) { p->last->given = s.trimmed(); name(p); } })->setEnabled(p); m.addSeparator();
        m.addAction(TR("&Zamknij kartę") + "\tCtrl+Shift+W", this, [this, w] { if (w) ask(indexOf(w)); }); m.addAction(TR("Zamknij &inne karty"), this, [this, w] { QList<View *> l; for (int k = 0; k < tabs->count(); k++) if (auto o = dynamic_cast<Page *>(page(k)); o && o != w) l << o->all(); if (!agree(l, TR("W innych kartach nadal działają programy. Zamknąć je?"))) return; for (int k = tabs->count() - 1; k >= 0; k--) if (page(k) != w) shut(k); })->setEnabled(tabs->alive() > 1); m.exec(tabs->mapToGlobal(q));
    }
    void room() { int w = 130; for (auto c : caps) w += c->width() + 4; tabs->room = (full() ? width() : width() - 2 * Frame::M) - w; tabs->setElideMode(Qt::ElideRight); }
    void resizeEvent(QResizeEvent *e) override { QWidget::resizeEvent(e); frame(); room(); } void keyPressEvent(QKeyEvent *e) override { if (!hot(e)) QWidget::keyPressEvent(e); }
    void changeEvent(QEvent *e) override { TabWindow::changeEvent(e); if (e->type() == QEvent::ActivationChange) down->update(); }
    void closeEvent(QCloseEvent *e) override {
        if (!sure) { if (tabs->alive() > 1) { if (QMessageBox::question(this, TR("Terminal"), TR("Zamknąć wszystkie karty (%1)?").arg(tabs->alive()), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes) != QMessageBox::Yes) { e->ignore(); return; } } else if (!agree(kids<View>(this), TR("W tym oknie nadal działa program. Zamknąć je?"))) { e->ignore(); return; } } for (auto v : kids<View>(this)) v->gone = nullptr; e->accept();
    }
    Window(const QStringList &cmd) {
        least = {360, 180}; Profile p = profiles()[0]; View probe(p, {}, {}); auto v = chrome(probe.ideal(120, 30) + QSize(2, 42), TR("Nowa karta (Ctrl+Shift+T)"), down); if (auto s = QGuiApplication::primaryScreen()) resize(size().boundedTo(s->availableSize() - QSize(40, 80) + QSize(2 * Frame::M, 2 * Frame::M))); plus->ic = "+"; plus->setFocusPolicy(Qt::NoFocus); v->addWidget(pages, 1); setWindowIcon(pic); tabs->gone = [this](QWidget *w) { gone(w); };
        connect(plus, &QAbstractButton::clicked, this, [this] { open(profiles()[0]); }); connect(down, &QAbstractButton::clicked, this, [this] { menu(); }); connect(tabs, &QTabBar::currentChanged, this, [this](int i) { turn(i); }); connect(tabs, &QTabBar::tabCloseRequested, this, [this](int i) { QTimer::singleShot(0, this, [this, w = QPointer<QWidget>(page(i))] { if (w) ask(indexOf(w)); }); }); connect(tabs, &QWidget::customContextMenuRequested, this, [this](QPoint q) { tabMenu(q); });
        room(); open(p, cmd, QDir::currentPath());
    }
};
}

bool newTerminal() { return cfg().value("terminal/style").toString() == "wt"; }
void commandPrompt(const QStringList &a) {   // Wiersz poleceń w stylu ReactOS: foot z własnym plikiem ustawień; wraca tylko przy błędzie
    QList<QByteArray> l{"foot"}; if (QFile::exists("/usr/share/rosway/foot.ini")) l << "-c" << "/usr/share/rosway/foot.ini"; l << "-T" << (english() ? "Command Prompt" : "Wiersz poleceń") << "-a" << "cmd"; for (auto &s : a) l << s.toLocal8Bit(); QList<char *> p; for (auto &s : l) p << s.data(); p << nullptr; execvp(p[0], p.data()); qWarning("foot: %s", strerror(errno));
}
int terminalMain(const QStringList &a) { if (MB_CUR_MAX == 1) setlocale(LC_CTYPE, "C.UTF-8"); (new motion::Driver)->install(); Window w(a); w.show(); return qApp->exec(); }
