// Emulator terminala zgodny z xterm-256color: bajty z programu na wejściu, ekran i historia na wyjściu. Bez okien i rysowania (to robi terminal.cpp).
#pragma once
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <cwchar>
#include <deque>
#include <functional>

namespace vt {
enum : quint16 { Bold = 1, Dim = 2, Italic = 4, Under = 8, Blink = 16, Rev = 32, Hide = 64, Strike = 128, Under2 = 256, Curly = 512, Wide = 1024, Tail = 2048, Over = 4096 };
constexpr quint32 Idx = 1u << 24, Rgb = 2u << 24;   // kolor: 0 domyślny, Idx | numer, Rgb | 0xrrggbb
struct Cell { char32_t c = 0, m[2] = {0, 0}; quint32 fg = 0, bg = 0; quint16 a = 0, link = 0; bool blank() const { return (!c || c == ' ') && !bg && !(a & (Under | Under2 | Curly | Rev | Strike | Tail)); } };   // m: znaki łączone
struct Line { QList<Cell> c; bool wrap = false; };   // wrap: ciąg dalszy w następnym wierszu; wiersz może być krótszy niż ekran

struct Term {
    int W, H, x = 0, y = 0, top = 0, bot, limit = 9001; bool pend = false; Cell pen; std::deque<Line> hist; QList<Line> scr, other; qint64 dropped = 0;   // dropped: ile wierszy wypadło z historii
    struct Save { int x = 0, y = 0; Cell pen; bool origin = false, pend = false, g[2] = {false, false}; int gl = 0; } sv[2];
    bool alt = false, wrapOn = true, origin = false, ins = false, lnm = false, appCur = false, show = true, rev = false, paste = false, focus = false, sync = false, sgr = false, altScroll = true, g[2] = {false, false}; int gl = 0, mouse = 0, cursor = 0;
    QList<bool> tab; QStringList links; QHash<int, quint32> pal; char32_t last = 0;   // pal: kolory zmienione przez program; 256 napis, 257 tło, 258 kursor
    std::function<void(const QByteArray &)> reply; std::function<void(const QString &)> title, clip; std::function<void()> bell; std::function<quint32(int)> color; QString name; QStringList names;

    Term(int w, int h) : W(w), H(h), bot(h - 1) { scr.resize(H); tabs(); }
    void tabs() { tab.resize(W); for (int i = 0; i < W; i++) tab[i] = i % 8 == 0; }
    int rows() const { return int(hist.size()) + H; }
    const Line &line(int i) const { return i < int(hist.size()) ? hist[i] : scr[i - int(hist.size())]; }
    void say(const QByteArray &b) { if (reply) reply(b); }

    // ---- ekran
    Cell empty() const { Cell c; c.bg = pen.bg; return c; }
    Cell *row(int r) { auto &l = scr[r].c; if (l.size() < W) l.resize(W); return l.data(); }
    void wipe(int r, int a, int b) { a = qMax(a, 0); b = qMin(b, W); if (a >= b) return; auto l = row(r); if (a > 0 && l[a].a & Tail) l[a - 1] = empty(); if (b < W && l[b].a & Tail) l[b] = empty(); std::fill(l + a, l + b, empty()); if (b == W) scr[r].wrap = false; }
    void clear(int r) { scr[r].wrap = false; scr[r].c.clear(); if (pen.bg) scr[r].c.fill(empty(), W); }
    static void trim(Line &l) { if (l.wrap) return; int n = l.c.size(); while (n && l.c[n - 1].blank()) n--; if (n < l.c.size()) { l.c.resize(n); l.c.squeeze(); } }
    void keep(Line l) { trim(l); hist.push_back(std::move(l)); while (int(hist.size()) > limit) { hist.pop_front(); dropped++; } }
    void up(int a, int n) { n = qBound(0, n, bot - a + 1); for (int i = 0; i < n; i++) { if (!alt && a == 0) keep(scr[0]); std::rotate(scr.begin() + a, scr.begin() + a + 1, scr.begin() + bot + 1); clear(bot); } }
    void down(int a, int n) { n = qBound(0, n, bot - a + 1); for (int i = 0; i < n; i++) { std::rotate(scr.begin() + a, scr.begin() + bot, scr.begin() + bot + 1); clear(a); } }
    void feedLine() { if (y == bot) up(top, 1); else if (y < H - 1) y++; }
    void go(int r, int c) { pend = false; const int a = origin ? top : 0, b = origin ? bot : H - 1; y = qBound(a, r + a, b); x = qBound(0, c, W - 1); }
    static int width(char32_t c) { if (c < 0x7f) return 1; if (c == 0x200d || (c >= 0xfe00 && c <= 0xfe0f)) return 0; const int w = wcwidth(wchar_t(c)); return w < 0 ? c < 0xa0 ? -1 : 1 : w; }
    void put(char32_t c) {
        if (g[gl] && c >= 0x5f && c <= 0x7e) { static const char16_t t[] = u" ◆▒␉␌␍␊°±␤␋┘┐┌└┼⎺⎻─⎼⎽├┤┴┬│≤≥π≠£·"; c = t[c - 0x5f]; }
        const int w = width(c); if (w < 0) return;
        if (!w) { int k = pend ? x : x - 1; if (k < 0) return; auto l = row(y); if (k && l[k].a & Tail) k--; for (auto &m : l[k].m) if (!m) { m = c; break; } return; }
        if ((pend || x + w > W) && wrapOn && w <= W) { row(y); scr[y].wrap = true; x = 0; pend = false; feedLine(); } if (x + w > W) x = qMax(0, W - w);
        auto l = row(y); if (ins) { for (int i = W - 1; i >= x + w; i--) l[i] = l[i - w]; if (l[W - 1].a & Wide) l[W - 1] = empty(); }
        if (l[x].a & Tail && x) l[x - 1] = empty(); if (const int e = x + w; e < W && l[e].a & Tail) l[e] = empty();
        l[x] = pen; l[x].c = c; if (w == 2) { l[x].a |= Wide; if (x + 1 < W) { l[x + 1] = pen; l[x + 1].c = 0; l[x + 1].a |= Tail; } }
        last = c; x += w; if (x >= W) { x = W - 1; pend = wrapOn; }
    }
    void save() { sv[alt] = {x, y, pen, origin, pend, {g[0], g[1]}, gl}; }
    void restore() { auto &s = sv[alt]; pen = s.pen; origin = s.origin; g[0] = s.g[0]; g[1] = s.g[1]; gl = s.gl; x = qBound(0, s.x, W - 1); y = qBound(0, s.y, H - 1); pend = s.pend; }
    void toAlt(bool on, bool wipeIt) { if (on == alt) return; std::swap(scr, other); alt = on; if (on && (wipeIt || scr.size() != H)) { scr.clear(); scr.resize(H); } top = 0; bot = H - 1; pend = false; }
    void soft() { top = 0; bot = H - 1; origin = ins = appCur = g[0] = g[1] = false; wrapOn = show = true; gl = 0; pen = {}; sv[alt] = {}; cursor = 0; }
    void reset() { toAlt(false, false); soft(); scr.clear(); scr.resize(H); other.clear(); x = y = mouse = 0; pend = lnm = rev = paste = focus = sync = sgr = false; pal.clear(); names.clear(); tabs(); }

    // zmiana szerokości składa zawinięte wiersze na nowo; kursor zostaje przy swoim znaku
    void resize(int w, int h) {
        w = qMax(2, w); h = qMax(1, h); if (w == W && h == H) return; auto &m = alt ? other : scr; int cx = alt ? sv[0].x : x, cy = alt ? sv[0].y : y; if (m.size() != H) m.resize(H); cy = qBound(0, cy, H - 1);
        int used = cy; for (int i = H - 1; i > used; i--) if (std::any_of(m[i].c.begin(), m[i].c.end(), [](const Cell &c) { return !c.blank(); })) used = i;
        std::deque<Line> all; all.swap(hist); const int at = int(all.size()) + cy; for (int i = 0; i <= used; i++) all.push_back(m[i]); std::deque<Line> out; int oy = 0, ox = cx;
        if (w == W) { oy = at; out.swap(all); }
        else for (size_t i = 0; i < all.size();) {
            QList<Cell> l; int cur = -1; for (;; i++) { if (int(i) == at) cur = l.size() + cx; auto c = all[i].c; const bool more = all[i].wrap && i + 1 < all.size(); if (more) { c.resize(W); if (all[i + 1].c.value(0).a & Wide && !c[W - 1].c && !(c[W - 1].a & Tail)) c.resize(W - 1); } l += c; if (!more) { i++; break; } }
            int n = l.size(); while (n && l[n - 1].blank()) n--; n = qMax(n, cur); l.resize(qMax(n, 0)); int a = 0;
            do { int b = qMin(a + w, int(l.size())); if (b < l.size() && l[b].a & Tail) b--; if (cur >= a && (cur < b || b == l.size())) { oy = int(out.size()); ox = qMin(cur - a, w - 1); } out.push_back({l.mid(a, b - a), b < l.size()}); a = b; } while (a < l.size());
        }
        const int over = qMax(0, int(out.size()) - h), skip = qMin(over, oy); QList<Line> s; for (int i = skip; i < int(out.size()) && s.size() < h; i++) s << out[i]; s.resize(h); out.resize(skip); for (auto &l : out) trim(l); hist.swap(out); while (int(hist.size()) > limit) { hist.pop_front(); dropped++; }
        auto fit = [&](QList<Line> &q) { q.resize(h); for (auto &l : q) if (l.c.size() > w) l.c.resize(w); }; cx = ox; cy = qBound(0, oy - skip, h - 1);
        if (alt) { fit(scr); other = s; sv[0].x = cx; sv[0].y = cy; x = qMin(x, w - 1); y = qMin(y, h - 1); } else { scr = s; other.clear(); x = cx; y = cy; }
        W = w; H = h; top = 0; bot = h - 1; pend = false; tabs();
    }

    // ---- strumień znaków
    enum State { Ground, Esc, EscI, Csi, Osc, Str } st = Ground; bool strEsc = false; QByteArray buf, mid; char mark = 0; struct Par { int v; bool sub; }; QList<Par> par; bool fresh = true; char32_t u8 = 0; int left = 0; char32_t least = 0;
    void feed(const char *s, int n) {
        for (int i = 0; i < n; i++) { const uchar b = uchar(s[i]);
            if (st == Ground && b >= 0x20 && b != 0x7f) {
                if (b < 0x80) { if (left) { left = 0; put(0xfffd); } put(b); continue; }
                if (left && (b & 0xc0) == 0x80) { u8 = u8 << 6 | (b & 0x3f); if (!--left) put(u8 < least || u8 > 0x10ffff || (u8 >= 0xd800 && u8 < 0xe000) ? 0xfffd : u8); continue; }
                if (left) { left = 0; put(0xfffd); }
                if (b >= 0xc2 && b < 0xe0) { left = 1; u8 = b & 0x1f; least = 0x80; } else if ((b & 0xf0) == 0xe0) { left = 2; u8 = b & 0xf; least = 0x800; } else if (b >= 0xf0 && b < 0xf5) { left = 3; u8 = b & 7; least = 0x10000; } else put(0xfffd); continue;
            }
            if (left) { left = 0; put(0xfffd); }
            if (st == Osc || st == Str) { if (strEsc) { strEsc = false; const State was = st; st = Ground; if (was == Osc) osc(); if (b != '\\') { st = Esc; mid.clear(); esc(b); } continue; }   // koniec: BEL albo ESC-ukośnik
                if (b == 0x1b) strEsc = true; else if (b == 7 || b == 0x18 || b == 0x1a) { const bool o = st == Osc && b == 7; st = Ground; if (o) osc(); } else if (st == Osc && buf.size() < 1 << 20) buf += char(b); continue; }
            if (b < 0x20) { control(b); continue; } if (b == 0x7f) continue;
            if (st == Esc || st == EscI) esc(b); else if (st == Csi) {
                if (b >= '0' && b <= '9') { if (fresh) { par << Par{0, false}; fresh = false; } auto &v = par.last().v; v = qMin(qMax(v, 0) * 10 + b - '0', 99999); }
                else if (b == ';' || b == ':') { if (fresh) par << Par{-1, false}; if (par.size() < 64) par << Par{-1, b == ':'}; fresh = false; }
                else if (b >= 0x3c && b <= 0x3f) mark = char(b); else if (b < 0x30) mid += char(b); else { st = Ground; csi(char(b)); }
            }
        }
    }
    void control(uchar b) {
        switch (b) {
        case 7: if (bell) bell(); break; case 8: if (x) x--; pend = false; break; case 9: { do x++; while (x < W && !tab[x]); x = qMin(x, W - 1); pend = false; break; }
        case 10: case 11: case 12: feedLine(); if (lnm) x = 0; pend = false; break; case 13: x = 0; pend = false; break; case 14: gl = 1; break; case 15: gl = 0; break; case 0x18: case 0x1a: st = Ground; break; case 0x1b: st = Esc; mid.clear(); break; }
    }
    void esc(uchar b) {
        if (b < 0x20) { control(b); return; } if (b < 0x30) { mid += char(b); st = EscI; return; } st = Ground;
        if (!mid.isEmpty()) { const char i = mid[0]; if (i == '(' || i == ')') g[i == ')'] = b == '0'; else if (i == '#' && b == '8') { Cell e; e.c = 'E'; for (auto &l : scr) { l.c.fill(e, W); l.wrap = false; } x = y = 0; } return; }
        switch (b) {
        case '[': st = Csi; par.clear(); mark = 0; fresh = true; break; case ']': st = Osc; buf.clear(); strEsc = false; break; case 'P': case 'X': case '^': case '_': st = Str; strEsc = false; break;
        case '7': save(); break; case '8': restore(); break; case 'D': feedLine(); pend = false; break; case 'E': feedLine(); x = 0; pend = false; break; case 'M': if (y == top) down(top, 1); else if (y) y--; pend = false; break; case 'H': tab[x] = true; break; case 'c': reset(); break; case 'Z': say("\033[?62;22c"); break; }
    }
    int arg(int i, int def = 1) const { return i < par.size() && par[i].v > 0 ? par[i].v : def; }   // 0 i brak znaczą wartość domyślną
    void csi(char f) {
        const int n = arg(0); if (!mid.isEmpty()) { if (mid == " " && f == 'q') cursor = arg(0, 0); else if (mid == "!" && f == 'p') soft(); else if (mid == "$" && f == 'p') { const int m = arg(0, 0); say("\033[" + QByteArray(mark ? "?" : "") + QByteArray::number(m) + ';' + QByteArray::number(mark == '?' ? asked(m) : m == 4 ? 2 - ins : 0) + "$y"); } return; }
        if (mark == '?') { if (f == 'h' || f == 'l') { for (auto &p : par) mode(p.v, f == 'h'); return; } if (f != 'J' && f != 'K') { if (f == 'n' && n == 6) say(QString("\033[?%1;%2R").arg(y + 1 - (origin ? top : 0)).arg(x + 1).toLatin1()); return; } }
        else if (mark == '>') { if (f == 'c') say("\033[>0;276;0c"); else if (f == 'q') say("\033P>|AtomDE Terminal\033\\"); return; } else if (mark) return;
        switch (f) {
        case 'A': y = qMax(y - n, y >= top ? top : 0); pend = false; break; case 'B': case 'e': y = qMin(y + n, y <= bot ? bot : H - 1); pend = false; break; case 'C': case 'a': x = qMin(x + n, W - 1); pend = false; break; case 'D': x = qMax(x - n, 0); pend = false; break;
        case 'E': y = qMin(y + n, y <= bot ? bot : H - 1); x = 0; pend = false; break; case 'F': y = qMax(y - n, y >= top ? top : 0); x = 0; pend = false; break; case 'G': case '`': x = qMin(n, W) - 1; pend = false; break; case 'H': case 'f': go(n - 1, arg(1) - 1); break; case 'd': go(n - 1, x); break;
        case 'I': for (int i = 0; i < qMin(n, W); i++) control(9); break; case 'Z': for (int i = 0; i < n && x; i++) do x--; while (x && !tab[x]); pend = false; break;
        case 'J': { const int m = arg(0, 0); if (m == 0) { wipe(y, x, W); for (int i = y + 1; i < H; i++) clear(i); } else if (m == 1) { for (int i = 0; i < y; i++) clear(i); wipe(y, 0, x + 1); } else if (m == 2) for (int i = 0; i < H; i++) clear(i); else if (m == 3) { dropped += qint64(hist.size()); hist.clear(); } break; }
        case 'K': { const int m = arg(0, 0); if (m == 0) wipe(y, x, W); else if (m == 1) wipe(y, 0, x + 1); else if (m == 2) wipe(y, 0, W); if (m == 0 || m == 2) pend = false; break; }
        case 'L': if (y >= top && y <= bot) { down(y, n); x = 0; pend = false; } break; case 'M': if (y >= top && y <= bot) { up2(y, n); x = 0; pend = false; } break; case 'S': up(top, qMin(n, H)); break; case 'T': if (par.size() < 2) down(top, qMin(n, H)); break;
        case 'P': { auto l = row(y); const int k = qMin(n, W - x); if (l[x].a & Tail && x) l[x - 1] = empty(); std::move(l + x + k, l + W, l + x); std::fill(l + W - k, l + W, empty()); if (l[x].a & Tail) l[x] = empty(); pend = false; break; }
        case '@': { auto l = row(y); const int k = qMin(n, W - x); if (l[x].a & Tail && x) { l[x - 1] = empty(); l[x] = empty(); } std::move_backward(l + x, l + W - k, l + W); std::fill(l + x, l + x + k, empty()); if (l[W - 1].a & Wide) l[W - 1] = empty(); pend = false; break; }
        case 'X': wipe(y, x, x + qMin(n, W)); break; case 'b': if (last) for (int i = 0; i < qMin(n, W * H); i++) put(last); break; case 'c': if (arg(0, 0) == 0) say("\033[?62;22c"); break;
        case 'g': if (arg(0, 0) == 0) tab[x] = false; else if (n == 3) tab.fill(false); break; case 'h': case 'l': for (auto &p : par) { if (p.v == 4) ins = f == 'h'; if (p.v == 20) lnm = f == 'h'; } break; case 'm': style(); break;
        case 'n': if (n == 5) say("\033[0n"); else if (n == 6) say(QString("\033[%1;%2R").arg(y + 1 - (origin ? top : 0)).arg(x + 1).toLatin1()); break;
        case 'r': { const int a = arg(0) - 1, b = qMin(arg(1, H), H) - 1; if (a < b) { top = a; bot = b; go(0, 0); } break; } case 's': save(); break; case 'u': restore(); break;
        case 't': if (n == 18) say(QString("\033[8;%1;%2t").arg(H).arg(W).toLatin1()); else if (n == 22) { if (names.size() < 32) names << name; } else if (n == 23 && !names.isEmpty()) { name = names.takeLast(); if (title) title(name); } break; }
    }
    void up2(int a, int n) { n = qBound(0, n, bot - a + 1); for (int i = 0; i < n; i++) { std::rotate(scr.begin() + a, scr.begin() + a + 1, scr.begin() + bot + 1); clear(bot); } }   // usuwanie wierszy nie trafia do historii
    void mode(int m, bool on) {
        switch (m) {
        case 1: appCur = on; break; case 5: rev = on; break; case 6: origin = on; go(0, 0); break; case 7: wrapOn = on; if (!on) pend = false; break; case 25: show = on; break; case 1000: case 1002: case 1003: mouse = on ? m : 0; break; case 1004: focus = on; break; case 1006: sgr = on; break; case 1007: altScroll = on; break; case 2004: paste = on; break; case 2026: sync = on; break;
        case 47: case 1047: toAlt(on, on); break; case 1048: if (on) save(); else restore(); break; case 1049: if (on) { if (!alt) { save(); toAlt(true, true); } } else if (alt) { toAlt(false, false); restore(); } break; }
    }
    int asked(int m) const { auto b = [](bool v) { return v ? 1 : 2; }; switch (m) { case 1: return b(appCur); case 5: return b(rev); case 6: return b(origin); case 7: return b(wrapOn); case 25: return b(show); case 1000: case 1002: case 1003: return b(mouse == m); case 1004: return b(focus); case 1006: return b(sgr); case 1007: return b(altScroll); case 1049: return b(alt); case 2004: return b(paste); case 2026: return b(sync); } return 0; }
    void style() {
        if (par.isEmpty()) par << Par{0, false};
        for (int i = 0; i < par.size(); i++) { const int v = qMax(0, par[i].v); int subs = 0; while (i + subs + 1 < par.size() && par[i + subs + 1].sub) subs++;
            if (v == 38 || v == 48 || v == 58) {   // 38;5;n, 38;2;r;g;b i wersje z dwukropkami (38:2::r:g:b)
                auto at = [&](int k) { return i + k < par.size() ? qBound(0, par[i + k].v, 255) : 0; }; quint32 c = 0; const int kind = i + 1 < par.size() ? par[i + 1].v : 0; int used = subs;
                if (kind == 5) { c = Idx | at(2); if (!subs) used = 2; } else if (kind == 2) { const int o = subs >= 5 ? 3 : 2; c = Rgb | quint32(at(o) << 16 | at(o + 1) << 8 | at(o + 2)); if (!subs) used = 4; } else if (!subs) used = 1;
                i += used; if (kind != 5 && kind != 2) continue; if (v == 38) pen.fg = c; else if (v == 48) pen.bg = c; continue;
            }
            const int sub = subs ? par[i + 1].v : -1; i += subs; auto set = [&](quint16 b, bool on) { if (on) pen.a |= b; else pen.a &= quint16(~b); };
            if (v == 0) { const auto l = pen.link; pen = {}; pen.link = l; } else if (v == 1) set(Bold, true); else if (v == 2) set(Dim, true); else if (v == 3) set(Italic, true); else if (v == 4) { set(Under | Under2 | Curly, false); if (sub != 0) set(sub == 2 ? Under2 : sub >= 3 ? Curly : Under, true); }
            else if (v == 5 || v == 6) set(Blink, true); else if (v == 7) set(Rev, true); else if (v == 8) set(Hide, true); else if (v == 9) set(Strike, true); else if (v == 21) { set(Under | Curly, false); set(Under2, true); } else if (v == 22) set(Bold | Dim, false); else if (v == 23) set(Italic, false); else if (v == 24) set(Under | Under2 | Curly, false);
            else if (v == 25) set(Blink, false); else if (v == 27) set(Rev, false); else if (v == 28) set(Hide, false); else if (v == 29) set(Strike, false); else if (v == 53) set(Over, true); else if (v == 55) set(Over, false);
            else if (v >= 30 && v < 38) pen.fg = Idx | quint32(v - 30); else if (v == 39) pen.fg = 0; else if (v >= 40 && v < 48) pen.bg = Idx | quint32(v - 40); else if (v == 49) pen.bg = 0; else if (v >= 90 && v < 98) pen.fg = Idx | quint32(v - 82); else if (v >= 100 && v < 108) pen.bg = Idx | quint32(v - 92); }
    }
    static bool parse(const QByteArray &s, quint32 *c) {   // rgb:rr/gg/bb albo #rrggbb
        if (s.startsWith('#') && s.size() == 7) { bool ok; *c = s.mid(1).toUInt(&ok, 16); return ok; } if (!s.startsWith("rgb:")) return false; const auto l = s.mid(4).split('/'); if (l.size() != 3) return false; quint32 r = 0;
        for (auto &p : l) { bool ok; const uint v = p.toUInt(&ok, 16); if (!ok || p.isEmpty() || p.size() > 4) return false; r = r << 8 | quint32(v * 255 / ((1u << 4 * p.size()) - 1)); } *c = r; return true;
    }
    void osc() {
        const int k = buf.indexOf(';'); bool ok; const int n = (k < 0 ? buf : buf.left(k)).toInt(&ok); if (!ok) return; const QByteArray v = k < 0 ? QByteArray() : buf.mid(k + 1);
        auto tell = [&](const QByteArray &id, int i) { const quint32 c = pal.contains(i) ? pal[i] : color ? color(i) : 0; auto h = [](uint q) { return QByteArray::number(q * 257, 16).rightJustified(4, '0'); }; say("\033]" + id + ";rgb:" + h(c >> 16 & 255) + '/' + h(c >> 8 & 255) + '/' + h(c & 255) + "\033\\"); };
        if (n == 0 || n == 2) { name = QString::fromUtf8(v).left(512); name.removeIf([](QChar c) { return !c.isPrint(); }); if (title) title(name); }
        else if (n == 4) { const auto l = v.split(';'); for (int i = 0; i + 1 < l.size(); i += 2) { const int c = l[i].toInt(&ok); quint32 q; if (!ok || c < 0 || c > 255) continue; if (l[i + 1] == "?") tell("4;" + l[i], c); else if (parse(l[i + 1], &q)) pal[c] = q; } }
        else if (n >= 10 && n <= 12) { quint32 q; if (v == "?") tell(QByteArray::number(n), n + 246); else if (parse(v, &q)) pal[n + 246] = q; } else if (n >= 110 && n <= 112) pal.remove(n + 146);
        else if (n == 104) { if (v.isEmpty()) pal.removeIf([](std::pair<const int &, quint32 &> p) { return p.first < 256; }); else for (auto &p : v.split(';')) pal.remove(p.toInt()); }
        else if (n == 8) { const QString u = QString::fromUtf8(v.mid(v.indexOf(';') + 1)).left(2048); if (u.isEmpty()) pen.link = 0; else { int i = links.indexOf(u); if (i < 0 && links.size() < 4000) { i = links.size(); links << u; } pen.link = quint16(i + 1); } }
        else if (n == 52 && clip) { const auto t = v.mid(v.indexOf(';') + 1); if (t != "?" && t.size() < 1 << 20) clip(QString::fromUtf8(QByteArray::fromBase64(t))); }   // tylko zapis; schowka program nie odczyta
    }
};
}
