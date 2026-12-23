#include "model3d.h"
#include "ros.h"
#include <QDateTime>
#include <QEvent>
#include <QFile>
#include <QImageReader>
#include <QMouseEvent>
#include <QMutex>
#include <QPainter>
#include <QXmlStreamReader>
#include <QtEndian>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <unordered_map>
#ifdef ROSWAY_ZLIB
#include <zlib.h>
#endif

namespace m3 {
namespace {
constexpr size_t MaxTri = 6'000'000, Heavy = 200'000, Light = 25'000; constexpr qint64 MaxFile = 200 << 20, MaxXml = 600 << 20;
using Stop = std::atomic<bool>;
struct Cancelled {};

struct Build {
    std::vector<V> p; const Stop &stop; explicit Build(const Stop &s) : stop(s) {}
    void add(const V &a, const V &b, const V &c) {
        if ((p.size() & 0xfff) < 3 && stop) throw Cancelled(); if (p.size() / 3 >= MaxTri) throw Cancelled();
        for (auto &q : {a, b, c}) if (!(std::abs(q.x) < 1e9f && std::abs(q.y) < 1e9f && std::abs(q.z) < 1e9f)) return;   // odrzuca też NaN
        p.push_back(a); p.push_back(b); p.push_back(c);
    }
};

// ---- odczyt tekstu bez kopiowania
struct Text {
    const char *c, *e; Text(const char *b, size_t n) : c(b), e(b + n) {}
    static bool blank(char x) { return x == ' ' || x == '\t' || x == '\r'; }
    void skip() { while (c < e && blank(*c)) c++; }
    bool eol() { skip(); return c >= e || *c == '\n'; }
    bool next() { while (c < e && *c != '\n') c++; if (c < e) c++; return c < e; }   // następny wiersz
    std::string_view word() { skip(); auto b = c; while (c < e && !blank(*c) && *c != '\n') c++; return {b, size_t(c - b)}; }
    bool num(float &f) { skip(); if (c < e && *c == '+') c++; auto r = std::from_chars(c, e, f); if (r.ec == std::errc::result_out_of_range) f = 0; else if (r.ec != std::errc()) return false; c = r.ptr; return true; }
    bool num(qint64 &n) { skip(); auto r = std::from_chars(c, e, n); if (r.ec != std::errc()) return false; c = r.ptr; return true; }
    bool vec(V &v) { return num(v.x) && num(v.y) && num(v.z); }
};
float f32(const uchar *d, bool big = false) { return big ? qFromBigEndian<float>(d) : qFromLittleEndian<float>(d); }

void stl(const uchar *d, qint64 n, Build &b) {
    const qint64 cnt = n >= 84 ? qFromLittleEndian<quint32>(d + 80) : 0; const bool ascii = n > 5 && !memcmp(d, "solid", 5) && 84 + cnt * 50 != n && !memchr(d, 0, size_t(qMin(n, qint64(512))));   // binarne pliki też bywają podpisane „solid”
    if (!ascii) { const qint64 k = qMin(cnt, (n - 84) / 50); b.p.reserve(size_t(qBound(qint64(0), k, qint64(MaxTri))) * 3); for (qint64 i = 0; i < k; i++) { auto q = d + 84 + i * 50 + 12; V v[3]; for (auto &w : v) { w = {f32(q), f32(q + 4), f32(q + 8)}; q += 12; } b.add(v[0], v[1], v[2]); } return; }
    Text t(reinterpret_cast<const char *>(d), size_t(n)); V v[3]; int k = 0; do { auto w = t.word(); if (w == "vertex") { if (k < 3 && t.vec(v[k])) k++; } else if (w == "endloop") { if (k == 3) b.add(v[0], v[1], v[2]); k = 0; } } while (t.next());
}
void obj(const char *d, qint64 n, Build &b) {   // OBJ ma zwykle oś Y w górę
    Text t(d, size_t(n)); std::vector<V> v; do {
        auto w = t.word(); if (w == "v") { V q; if (t.vec(q)) v.push_back({q.x, -q.z, q.y}); else v.push_back({}); if (!(v.size() & 0xffff) && b.stop) throw Cancelled(); }
        else if (w == "f") { V first{}, prev{}; int k = 0; while (!t.eol()) { qint64 i; if (!t.num(i)) break; while (t.c < t.e && !Text::blank(*t.c) && *t.c != '\n') t.c++; if (i < 0) i += qint64(v.size()) + 1; if (i < 1 || i > qint64(v.size())) break; const V q = v[size_t(i - 1)]; if (k == 0) first = q; else if (k > 1) b.add(first, prev, q); prev = q; k++; } }
    } while (t.next());
}
void off(const char *d, qint64 n, Build &b) {
    Text t(d, size_t(n)); auto line = [&] { while (t.c < t.e && (t.eol() || *t.c == '#')) t.next(); }; auto w = t.word(); if (w != "OFF" && w != "COFF") return; line(); qint64 nv, nf; if (!t.num(nv) || !t.num(nf) || nv < 0 || nv > n) return; t.next(); std::vector<V> v; v.reserve(size_t(nv));
    for (qint64 i = 0; i < nv; i++) { line(); V q; if (!t.vec(q)) return; v.push_back(q); t.next(); if (!(i & 0xffff) && b.stop) throw Cancelled(); }
    for (qint64 i = 0; i < nf && t.c < t.e; i++) { line(); qint64 k, x, first = 0, prev = 0; if (!t.num(k)) return; for (qint64 j = 0; j < k; j++) { if (!t.num(x) || x < 0 || x >= nv) break; if (j == 0) first = x; else if (j > 1) b.add(v[size_t(first)], v[size_t(prev)], v[size_t(x)]); prev = x; } t.next(); }
}
void ply(const uchar *d, qint64 n, Build &b) {
    struct Prop { std::string name; int type, count = 0; }; struct El { std::string name; qint64 n; std::vector<Prop> p; }; std::vector<El> els; int mode = -1;   // mode: 0 tekst, 1 little endian, 2 big endian
    auto type = [](std::string_view s) { static const std::pair<const char *, int> k[] = {{"char", 1}, {"int8", 1}, {"uchar", 2}, {"uint8", 2}, {"short", 3}, {"int16", 3}, {"ushort", 4}, {"uint16", 4}, {"int", 5}, {"int32", 5}, {"uint", 6}, {"uint32", 6}, {"float", 7}, {"float32", 7}, {"double", 8}, {"float64", 8}}; for (auto &[a, i] : k) if (s == a) return i; return 0; };
    static const int len[] = {0, 1, 1, 2, 2, 4, 4, 4, 8}; Text t(reinterpret_cast<const char *>(d), size_t(n)); if (t.word() != "ply") return; bool end = false;
    while (t.next()) { auto w = t.word(); if (w == "end_header") { t.next(); end = true; break; } if (w == "format") { auto f = t.word(); mode = f == "ascii" ? 0 : f == "binary_little_endian" ? 1 : f == "binary_big_endian" ? 2 : -1; }
        else if (w == "element") { El e; e.name = t.word(); if (!t.num(e.n) || e.n < 0) return; els.push_back(e); }
        else if (w == "property") { if (els.empty()) return; Prop p; auto a = t.word(); if (a == "list") { p.count = type(t.word()); a = t.word(); if (!p.count) return; } p.type = type(a); if (!p.type) return; p.name = t.word(); els.back().p.push_back(p); } }
    if (!end || mode < 0) return; auto c = reinterpret_cast<const uchar *>(t.c), e = d + n; bool bad = false; const bool big = mode == 2;
    auto get = [&](int k) -> double {
        if (mode == 0) { while (t.c < t.e && t.eol()) if (!t.next()) break; float f; if (!t.num(f)) { bad = true; return 0; } return f; }
        if (e - c < len[k]) { bad = true; return 0; } auto q = c; c += len[k]; auto rd = [&]<class T>(T) { return big ? qFromBigEndian<T>(q) : qFromLittleEndian<T>(q); };
        switch (k) { case 1: return qint8(*q); case 2: return *q; case 3: return rd(qint16()); case 4: return rd(quint16()); case 5: return rd(qint32()); case 6: return rd(quint32()); case 7: return rd(float()); default: return rd(double()); }
    };
    std::vector<V> v; for (auto &el : els) { const bool vx = el.name == "vertex", fc = el.name == "face"; if (el.p.empty()) continue;
        for (qint64 i = 0; i < el.n; i++) { if (!(i & 0xffff) && b.stop) throw Cancelled(); V q{}; for (auto &p : el.p) {
                if (!p.count) { const double x = get(p.type); if (vx) { if (p.name == "x") q.x = float(x); else if (p.name == "y") q.y = float(x); else if (p.name == "z") q.z = float(x); } if (bad) return; continue; }
                const double k = get(p.count); const bool use = fc && p.name.starts_with("vertex_ind"); qint64 first = 0, prev = 0; for (qint64 j = 0; j < k && !bad; j++) { const double y = get(p.type); if (!use) continue; if (!(y >= 0 && y < double(v.size()))) return; const qint64 x = qint64(y); if (j == 0) first = x; else if (j > 1) b.add(v[size_t(first)], v[size_t(prev)], v[size_t(x)]); prev = x; } if (bad) return; }
            if (vx) v.push_back(q); } }
}

#ifdef ROSWAY_ZLIB
// ---- 3MF: archiwum ZIP z opisem brył w XML
struct Zip {
    const uchar *d; qint64 n; struct Item { quint16 how; qint64 packed, size, at; }; QHash<QString, Item> items;
    template <class T> T le(qint64 o) const { return qFromLittleEndian<T>(d + o); }
    Zip(const uchar *b, qint64 l) : d(b), n(l) {
        qint64 z = -1; for (qint64 i = n - 22; i >= 0 && i > n - 22 - 65536; i--) if (le<quint32>(i) == 0x06054b50) { z = i; break; } if (z < 0) return; qint64 o = le<quint32>(z + 16); if (o == 0xffffffff && z >= 20 && le<quint32>(z - 20) == 0x07064b50) { const qint64 y = le<qint64>(z - 12); if (y < 0 || y > n - 56 || le<quint32>(y) != 0x06064b50) return; o = le<qint64>(y + 48); } if (o < 0 || o > n) return; const int cnt = le<quint16>(z + 10);
        for (int i = 0; i < cnt && o + 46 <= n && le<quint32>(o) == 0x02014b50; i++) { const int a = le<quint16>(o + 28), x = le<quint16>(o + 30), c = le<quint16>(o + 32); if (o + 46 + a + x > n) break; qint64 sz = le<quint32>(o + 24), pk = le<quint32>(o + 20), at = le<quint32>(o + 42);
            for (qint64 q = o + 46 + a, end = q + x; q + 4 <= end;) { const int id = le<quint16>(q), len = le<quint16>(q + 2); q += 4; if (q + len > end) break; if (id == 1) { qint64 w = q; for (auto v : {&sz, &pk, &at}) if (*v == 0xffffffff && w + 8 <= q + len) { *v = le<qint64>(w); w += 8; } } q += len; }   // Zip64
            if (sz < 0 || pk < 0 || at < 0 || pk > n || at > n) { o += 46 + a + x + c; continue; } items[QString::fromUtf8(reinterpret_cast<const char *>(d + o + 46), a)] = {le<quint16>(o + 10), pk, sz, at}; o += 46 + a + x + c; }
    }
    QByteArray read(const QString &name, qint64 &left, const Stop &stop) const {   // left: ile jeszcze wolno rozpakować (chroni przed „bombą” zip)
        auto it = items.constFind(name); if (it == items.cend() || it->at + 30 > n || le<quint32>(it->at) != 0x04034b50) return {}; const qint64 o = qint64(it->at) + 30 + le<quint16>(it->at + 26) + le<quint16>(it->at + 28); if (o + it->packed > n || it->size > left) return {};
        if (it->how == 0) { left -= it->packed; return QByteArray(reinterpret_cast<const char *>(d + o), it->packed); } if (it->how != 8) return {};
        QByteArray out(qsizetype(it->size), Qt::Uninitialized); z_stream s{}; if (inflateInit2(&s, -MAX_WBITS) != Z_OK) return {}; s.next_in = const_cast<Bytef *>(d + o); s.avail_in = uInt(it->packed); s.next_out = reinterpret_cast<Bytef *>(out.data()); int r = Z_OK; qint64 room = out.size();
        while (r == Z_OK && room > 0 && !stop) { const uInt k = uInt(qMin(room, qint64(4 << 20))); s.avail_out = k; r = inflate(&s, Z_NO_FLUSH); room -= k - s.avail_out; if (s.avail_out == k && r == Z_OK) break; } inflateEnd(&s); if (stop) throw Cancelled(); if (r != Z_STREAM_END && room > 0) return {}; out.resize(out.size() - room); left -= out.size(); return out;
    }
};
struct Mat { double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    static Mat of(QStringView s) { Mat r; auto l = s.split(u' ', Qt::SkipEmptyParts); if (l.size() == 12) for (int i = 0; i < 12; i++) r.m[i] = l[i].toDouble(); return r; }
    V operator()(const V &v) const { return {float(v.x * m[0] + v.y * m[3] + v.z * m[6] + m[9]), float(v.x * m[1] + v.y * m[4] + v.z * m[7] + m[10]), float(v.x * m[2] + v.y * m[5] + v.z * m[8] + m[11])}; }
    Mat then(const Mat &o) const { Mat r; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) { r.m[i * 3 + j] = i == 3 ? o.m[9 + j] : 0; for (int k = 0; k < 3; k++) r.m[i * 3 + j] += m[i * 3 + k] * o.m[k * 3 + j]; } return r; }
};
struct Part { QString file; int id; Mat at; }; struct Body { std::vector<V> v; std::vector<std::array<quint32, 3>> t; std::vector<Part> parts; bool shown = true; };
struct Pack {
    Zip z; Build &b; qint64 left = MaxXml; QHash<QString, QHash<int, Body>> files; std::vector<Part> plate; double unit = 1; int uses = 0;
    static QString clean(QStringView p) { return (p.startsWith(u'/') ? p.mid(1) : p).toString(); }
    void parse(const QString &f, bool root) {
        if (files.contains(f)) return; auto &out = files[f]; QHash<int, Body> got; const QByteArray data = z.read(f, left, b.stop); QXmlStreamReader x(data); Body *cur = nullptr; int k = 0;
        while (!x.atEnd()) { if (!(++k & 0xffff) && b.stop) throw Cancelled(); if (x.readNext() != QXmlStreamReader::StartElement) continue; const auto n = x.name(); const auto a = x.attributes();
            auto ref = [&] { Part p; p.id = a.value(u"objectid").toInt(); p.file = f; for (auto &q : a) if (q.name() == u"path") p.file = clean(q.value()); p.at = Mat::of(a.value(u"transform")); return p; };
            if (n == u"vertex" && cur) cur->v.push_back({a.value(u"x").toFloat(), a.value(u"y").toFloat(), a.value(u"z").toFloat()}); else if (n == u"triangle" && cur) { if (cur->t.size() < MaxTri) cur->t.push_back({a.value(u"v1").toUInt(), a.value(u"v2").toUInt(), a.value(u"v3").toUInt()}); }
            else if (n == u"object") { cur = &got[a.value(u"id").toInt()]; const auto t = a.value(u"type"); cur->shown = t != u"support" && t != u"other"; } else if (n == u"component" && cur) cur->parts.push_back(ref()); else if (n == u"item" && root) { if (a.value(u"printable") != u"0") plate.push_back(ref()); }
            else if (n == u"model" && root) { const auto u = a.value(u"unit"); unit = u == u"micron" ? .001 : u == u"centimeter" ? 10 : u == u"inch" ? 25.4 : u == u"foot" ? 304.8 : u == u"meter" ? 1000 : 1; } }
        out = std::move(got);
    }
    void put(const Part &p, int deep) {
        if (deep > 12 || ++uses > 50000) return; parse(p.file, false); const auto &all = files[p.file]; auto i = all.constFind(p.id); if (i == all.cend() || !i->shown) return; const Body o = i->parts.empty() ? Body() : Body{{}, {}, i->parts, true}; const auto &bd = *i;
        for (auto &t : bd.t) if (t[0] < bd.v.size() && t[1] < bd.v.size() && t[2] < bd.v.size()) b.add(p.at(bd.v[t[0]]), p.at(bd.v[t[1]]), p.at(bd.v[t[2]])); for (auto c : o.parts) { c.at = c.at.then(p.at); put(c, deep + 1); }
    }
    void run() {
        QString root = "3D/3dmodel.model"; { const QByteArray r = z.read("_rels/.rels", left, b.stop); QXmlStreamReader x(r); while (!x.atEnd()) if (x.readNext() == QXmlStreamReader::StartElement && x.name() == u"Relationship" && x.attributes().value(u"Type").endsWith(u"/3dmodel")) root = clean(x.attributes().value(u"Target")); }
        parse(root, true); for (auto &p : plate) put(p, 0); if (unit != 1) for (auto &q : b.p) q = {float(q.x * unit), float(q.y * unit), float(q.z * unit)};
    }
};
#endif

// bardzo gęste siatki: wierzchołki z jednej kratki stają się jednym (kratka jest mniejsza niż piksel miniatury)
void thin(std::vector<V> &p, const V &lo, float cell) {
    struct Sum { double x = 0, y = 0, z = 0; quint32 n = 0; }; std::unordered_map<quint64, quint32> id; id.reserve(p.size() / 6); std::vector<Sum> s; std::vector<quint32> ix(p.size());
    for (size_t i = 0; i < p.size(); i++) { const quint64 k = quint64((p[i].x - lo.x) / cell) << 42 | quint64((p[i].y - lo.y) / cell) << 21 | quint64((p[i].z - lo.z) / cell); auto [it, fresh] = id.try_emplace(k, quint32(s.size())); if (fresh) s.emplace_back(); auto &q = s[it->second]; q.x += p[i].x; q.y += p[i].y; q.z += p[i].z; q.n++; ix[i] = it->second; }
    size_t o = 0; for (size_t i = 0; i + 2 < p.size(); i += 3) { if (ix[i] == ix[i + 1] || ix[i] == ix[i + 2] || ix[i + 1] == ix[i + 2]) continue; for (int j = 0; j < 3; j++) { auto &q = s[ix[i + size_t(j)]]; p[o++] = {float(q.x / q.n), float(q.y / q.n), float(q.z / q.n)}; } } p.resize(o);
}
void centre(std::vector<V> &p, std::vector<V> &n, const V &c) {
    for (auto &q : p) q = {q.x - c.x, q.y - c.y, q.z - c.z}; n.resize(p.size() / 3);
    for (size_t i = 0; i < n.size(); i++) { const V &a = p[i * 3], &b = p[i * 3 + 1], &d = p[i * 3 + 2]; const double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = d.x - a.x, vy = d.y - a.y, vz = d.z - a.z, x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx, l = std::sqrt(x * x + y * y + z * z); if (l > 0) n[i] = {float(x / l), float(y / l), float(z / l)}; }
}
MeshP finish(std::vector<V> &&p, bool mm) {
    if (p.empty()) return {}; V lo = p[0], hi = p[0]; for (auto &q : p) { lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)}; hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)}; }
    auto m = std::make_shared<Mesh>(); m->mm = mm; m->size = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}; const float big = std::max({m->size.x, m->size.y, m->size.z}); if (!(big > 0)) return {}; if (p.size() / 3 > Heavy) thin(p, lo, big / 384);
    const V c{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}; if (p.size() / 3 > Light) { m->p1 = p; thin(m->p1, lo, big / 128); centre(m->p1, m->n1, c); } centre(p, m->n, c);
    m->p = std::move(p); m->p.shrink_to_fit(); return m;
}
MeshP parse(const QString &path, const Stop &stop) {
    QFile f(path); if (!f.open(QIODevice::ReadOnly) || f.size() < 12 || f.size() > MaxFile) return {}; const qint64 n = f.size(); QByteArray hold = f.readAll(); if (hold.size() != n) return {}; auto d = reinterpret_cast<const uchar *>(hold.constData()); const QString s = QFileInfo(path).suffix().toLower(); Build b(stop);   // cała treść w pamięci: plik skrócony w trakcie odczytu nie może zabić programu
    if (s == "stl") stl(d, n, b); else if (s == "obj") obj(hold.constData(), n, b); else if (s == "off") off(hold.constData(), n, b); else if (s == "ply") ply(d, n, b);
#ifdef ROSWAY_ZLIB
    else if (s == "3mf") { Pack p{Zip(d, n), b, MaxXml, {}, {}, 1, 0}; p.run(); }
#endif
    hold.clear(); return finish(std::move(b.p), s == "stl" || s == "3mf");
}
QMutex g_lock; QList<std::pair<QString, MeshP>> g_last;
QString keyOf(const QFileInfo &f) { return f.filePath() + '|' + QString::number(f.lastModified().toMSecsSinceEpoch()) + '|' + QString::number(f.size()); }
double spin(double ms) { const double R = 900, w = 360. / 11000; return ms < R ? w * ms * ms / (2 * R) : w * (ms - R / 2); }   // łagodne ruszenie, potem obrót w 11 s
}

bool is(const QFileInfo &f) {
    static const QSet<QString> x{"stl", "obj", "ply", "off",
#ifdef ROSWAY_ZLIB
        "3mf",
#endif
    }; return x.contains(f.suffix().toLower()) && f.isFile() && f.size() <= MaxFile;
}
MeshP load(const QString &path, const Stop &stop) {
    const QString k = keyOf(QFileInfo(path)); { QMutexLocker l(&g_lock); for (int i = 0; i < g_last.size(); i++) if (g_last[i].first == k) { g_last.move(i, 0); return g_last[0].second; } }
    MeshP m; try { m = parse(path, stop); } catch (const Cancelled &) {} catch (const std::bad_alloc &) {} if (!m) return m;
    QMutexLocker l(&g_lock); g_last.prepend({k, m}); size_t sum = 0; for (int i = 0; i < g_last.size(); i++) { sum += g_last[i].second->n.size(); if (i && (i >= 12 || sum > 1'200'000)) { g_last.resize(i); break; } } return m;
}

QImage draw(const Mesh &m, int px, double yaw, double pitch, double zoom) {
    const int W = qBound(8, px, 1024) * 2; thread_local std::vector<float> zb; thread_local std::vector<QRgb> cb; zb.assign(size_t(W) * W, -1e30f); cb.assign(size_t(W) * W, 0);
    // skala z walca opisanego na bryle, żeby model nie zmieniał wielkości podczas obrotu
    const double r = std::hypot(m.size.x, m.size.y) / 2, e = qDegreesToRadians(pitch), se = std::sin(e), ce = std::cos(e); const float k = float(.94 * W * zoom / qMax(1e-9, qMax(2 * r, m.size.z * std::abs(ce) + 2 * r * std::abs(se))));
    const double y = qDegreesToRadians(yaw - 32); const float cy = float(std::cos(y)), sy = float(std::sin(y)), s = float(se), c = float(ce), H = W / 2.f; struct S { float x, y, z; };
    auto turn = [&](const V &v) { const float a = cy * v.x - sy * v.y, b = sy * v.x + cy * v.y; return S{a, v.z * c + b * s, v.z * s - b * c}; };   // w prawo, w górę, do patrzącego
    const bool small = !m.n1.empty() && W * zoom <= 300; const auto &P = small ? m.p1 : m.p, &N = small ? m.n1 : m.n;
    for (size_t i = 0; i < N.size(); i++) {
        S n = turn(N[i]); if (n.z < 0) n = {-n.x, -n.y, -n.z}; if (n.z < 1e-4f) continue;   // część plików ma odwrócone ściany, więc obie strony są widoczne
        S p[3]; for (int j = 0; j < 3; j++) { p[j] = turn(P[i * 3 + size_t(j)]); p[j].x = H + p[j].x * k; p[j].y = H - p[j].y * k; p[j].z *= k; }
        const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y); if (area == 0) continue;
        const int x0 = std::max(0, int(std::ceil(std::min({p[0].x, p[1].x, p[2].x}) - .5f))), x1 = std::min(W - 1, int(std::floor(std::max({p[0].x, p[1].x, p[2].x}) - .5f))), y0 = std::max(0, int(std::ceil(std::min({p[0].y, p[1].y, p[2].y}) - .5f))), y1 = std::min(W - 1, int(std::floor(std::max({p[0].y, p[1].y, p[2].y}) - .5f))); if (x0 > x1 || y0 > y1) continue;
        const float lit = std::max(0.f, -.42f * n.x + .62f * n.y + .66f * n.z), q = std::max(0.f, -.23f * n.x + .34f * n.y + .91f * n.z), hl = q * q * q * q * q * q * q * q, sh = .30f + .70f * lit; auto ch = [&](float v) { return std::min(255, int(v * sh + 34 * hl)); }; const QRgb col = qRgb(ch(126), ch(172), ch(222));
        const float ia = 1 / area, d1x = (p[2].y - p[0].y) * ia, d1y = -(p[2].x - p[0].x) * ia, d2x = -(p[1].y - p[0].y) * ia, d2y = (p[1].x - p[0].x) * ia, dz1 = p[1].z - p[0].z, dz2 = p[2].z - p[0].z;
        for (int Y = y0; Y <= y1; Y++) { const float fy = Y + .5f - p[0].y; float *zr = &zb[size_t(Y) * W]; QRgb *cr = &cb[size_t(Y) * W];
            for (int X = x0; X <= x1; X++) { const float fx = X + .5f - p[0].x, u = fx * d1x + fy * d1y, v = fx * d2x + fy * d2y; if (u < -1e-5f || v < -1e-5f || u + v > 1.00001f) continue; const float z = p[0].z + u * dz1 + v * dz2; if (z > zr[X]) { zr[X] = z; cr[X] = col; } } }
    }
    QImage im(W / 2, W / 2, QImage::Format_ARGB32_Premultiplied); for (int Y = 0; Y < W / 2; Y++) { auto o = reinterpret_cast<QRgb *>(im.scanLine(Y)); for (int X = 0; X < W / 2; X++) { int a = 0, R = 0, G = 0, B = 0; for (int j = 0; j < 4; j++) { const QRgb q = cb[size_t(Y * 2 + j / 2) * W + X * 2 + j % 2]; a += qAlpha(q); R += qRed(q); G += qGreen(q); B += qBlue(q); } o[X] = qRgba(R / 4, G / 4, B / 4, a / 4); } }
    return im;
}

// ------------------------------------------------------------------ powiększenie po najechaniu
bool peekable(const QFileInfo &f) { static const QSet<QString> x{"png", "jpg", "jpeg", "webp", "gif", "bmp", "svg"}; return is(f) || (x.contains(f.suffix().toLower()) && f.isFile() && f.size() <= (40 << 20)); }
static QImage picture(const QString &p, int px) {
    QImageReader r(p); r.setAutoTransform(true); const QSize s = r.size(); if (s.isValid() && (s.width() > px || s.height() > px || p.endsWith(".svg", Qt::CaseInsensitive))) r.setScaledSize(s.scaled(px, px, Qt::KeepAspectRatio)); QImage i = r.read(); if (i.isNull()) return i; const QSize m = i.size().scaled(px, px, Qt::KeepAspectRatio); return m.width() < i.width() ? i.scaled(m, Qt::KeepAspectRatio, Qt::SmoothTransformation) : i;
}
void Peek::Box::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform); p.setOpacity(qMin(1., k * 2.5)); QColor c = palette().color(QPalette::Base), t = palette().color(QPalette::Text), e = t; e.setAlpha(50); const double r = ros::Theme::get().flat() ? 8 : 0; p.setPen(QPen(e, 1)); p.setBrush(c); p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), r, r);
    const int h = qRound((fontMetrics().height() + 8) * k); const QRectF in = QRectF(rect()).adjusted(8 * k, 8 * k, -8 * k, -h - 2 * k); QSizeF s = QSizeF(pic.size()) / pic.devicePixelRatio(); const QSizeF f = s.scaled(in.size(), Qt::KeepAspectRatio); if (f.width() < s.width() || f.width() < s.width() * 4) s = f; else s *= 4;   // małe obrazki najwyżej 4 razy
    p.drawPixmap(QRectF(in.center() - QPointF(s.width(), s.height()) / 2, s), pic, pic.rect()); p.setPen(t); p.setOpacity(qMax(0., k * 2 - 1)); p.drawText(QRect(8, height() - h - 2, width() - 16, h), Qt::AlignCenter, fontMetrics().elidedText(name, Qt::ElideMiddle, width() - 16));
}
Peek::Peek(QAbstractItemView *view, std::function<QString(const QModelIndex &)> p, std::function<QSize()> c, std::function<bool()> o) : QObject(view), v(view), path(p), cell(c), on(o), box(new Box(view->viewport())) {
    box->setAttribute(Qt::WA_TransparentForMouseEvents); box->hide(); pool.setMaxThreadCount(1); v->viewport()->setMouseTracking(true); v->viewport()->installEventFilter(this); wait.setSingleShot(true); wait.setInterval(700); tick.setInterval(16); tick.setTimerType(Qt::PreciseTimer); grow.setEasingCurve(QEasingCurve::OutCubic);
    connect(&wait, &QTimer::timeout, this, [this] { open(); }); connect(&tick, &QTimer::timeout, this, [this] { step(); }); connect(&grow, &QVariantAnimation::valueChanged, this, [this](const QVariant &x) { place(x.toDouble()); }); connect(&grow, &QVariantAnimation::finished, this, [this] { if (leaving) close(true); });
}
Peek::~Peek() { stop = true; pool.clear(); pool.waitForDone(); }
void Peek::look() {   // co leży pod wskaźnikiem (zmienia się też przy zmianie folderu)
    QString p; QPersistentModelIndex ix; if (at.x() >= 0 && (!on || on())) if (auto i = v->indexAt(at); i.isValid()) { p = path(i); ix = i; } if (!p.isEmpty() && p != hot && !peekable(QFileInfo(p))) p.clear(); if (p == hot) return;
    close(); hot = p; hotIx = ix; if (p.isEmpty()) wait.stop(); else wait.start();
}
bool Peek::eventFilter(QObject *, QEvent *e) {
    switch (e->type()) {
    case QEvent::Enter: at = static_cast<QEnterEvent *>(e)->position().toPoint(); look(); break;
    case QEvent::MouseMove: { auto m = static_cast<QMouseEvent *>(e); at = m->buttons() ? QPoint(-1, -1) : m->position().toPoint(); look(); break; }
    case QEvent::MouseButtonPress: case QEvent::MouseButtonDblClick: case QEvent::Wheel: case QEvent::Resize: case QEvent::Hide: at = {-1, -1}; look(); close(true); break;
    case QEvent::Leave: at = {-1, -1}; look(); break;
    case QEvent::Paint: if (!hot.isEmpty()) QTimer::singleShot(0, this, [this] { look(); }); break;
    default: break; } return false;
}
void Peek::open() {
    if (hot.isEmpty() || !hotIx.isValid()) return; const QRect r = v->visualRect(hotIx), all = v->viewport()->rect().adjusted(4, 4, -4, -4); const QSize c = cell(); const int side = qMin(qMin(qMin(c.width(), c.height()) * 4, 640), qMin(all.width(), all.height())), z = v->iconSize().width(); if (side < z * 3 / 2) return;
    from = QRect(r.center().x() - z / 2, r.y() + 8, z, z); to = QRect(0, 0, side, side); to.moveCenter(from.center()); to.moveLeft(qBound(all.left(), to.left(), all.right() + 1 - side)); to.moveTop(qBound(all.top(), to.top(), all.bottom() + 1 - side));
    const double dpr = v->devicePixelRatioF(); px = qRound((side - 40) * dpr); const int id = ++turn; const bool solid = is(QFileInfo(hot));
    pool.start([this, id, solid, dpr, p = hot, n = px] { MeshP m; QImage im; if (solid) { m = load(p, stop); if (m && !stop) im = draw(*m, n, 0); } else if (!stop) im = picture(p, n); im.setDevicePixelRatio(dpr);
        QMetaObject::invokeMethod(this, [this, id, m, im, p] { if (id != turn || im.isNull()) return; mesh = m; box->pic = QPixmap::fromImage(im); box->name = QFileInfo(p).fileName(); leaving = false; const bool a = ::animationsOn(); grow.stop(); place(a ? 0 : 1); box->show(); box->raise(); if (!a) return; grow.setDuration(280); grow.setStartValue(0.); grow.setEndValue(1.); grow.start(); clock.start(); if (m) tick.start(); }, Qt::QueuedConnection); });
}
void Peek::place(double k) { auto mid = [k](int a, int b) { return qRound(a + (b - a) * k); }; box->k = k; box->setGeometry(mid(from.x(), to.x()), mid(from.y(), to.y()), mid(from.width(), to.width()), mid(from.height(), to.height())); box->update(); }
void Peek::step() {
    if (!mesh || leaving) return tick.stop(); if (busy || (sent.isValid() && sent.elapsed() < cost * 3)) return; busy = true; sent.start();   // najwyżej jedna trzecia rdzenia
    pool.start([this, m = mesh, id = turn, yaw = std::fmod(spin(double(clock.elapsed())), 360), n = px, dpr = v->devicePixelRatioF()] { QElapsedTimer w; w.start(); QImage im = stop ? QImage() : draw(*m, n, yaw); im.setDevicePixelRatio(dpr); QMetaObject::invokeMethod(this, [this, im, id, ms = int(w.elapsed())] { busy = false; cost = ms; if (id != turn || im.isNull()) return; box->pic = QPixmap::fromImage(im); box->update(); }, Qt::QueuedConnection); });
}
void Peek::close(bool now) {
    turn++; tick.stop(); mesh.reset(); if (box->isHidden()) return; if (now || !::animationsOn()) { grow.stop(); leaving = false; box->hide(); box->pic = {}; return; } if (leaving) return; leaving = true; grow.stop(); grow.setDuration(170); grow.setStartValue(box->k); grow.setEndValue(0.); grow.start();
}

// ------------------------------------------------------------------ podgląd
View::View(QWidget *parent) : QWidget(parent) { setMinimumSize(120, 120); pool.setMaxThreadCount(1); tick.setInterval(16); tick.setTimerType(Qt::PreciseTimer); connect(&tick, &QTimer::timeout, this, [this] { step(); }); }
View::~View() { stop = true; pool.clear(); pool.waitForDone(); }
void View::reset() { yaw = 0; pitch = Pitch; zoom = 1; speed = 0; dirty = true; clock.start(); awake.start(); }
void View::clear() { if (key.isEmpty()) return; key.clear(); turn++; mesh.reset(); pic = {}; tick.stop(); unsetCursor(); update(); }
void View::show3d(const QString &path) {
    const QString k = keyOf(QFileInfo(path)); if (k == key) return; clear(); key = k; reset(); held = false; const int id = turn;
    pool.start([this, path, id] { auto m = load(path, stop); QMetaObject::invokeMethod(this, [this, m, id] { if (id != turn) return; mesh = m; if (m) { setCursor(Qt::OpenHandCursor); reset(); if (isVisible()) tick.start(); step(); } if (ready) ready(); }, Qt::QueuedConnection); });
}
void View::step() {
    if (!mesh) return tick.stop(); const double dt = qMin(100., double(clock.restart())); const bool go = ::animationsOn() && !held && window()->isActiveWindow() && (underMouse() || awake.elapsed() < 30000); speed = go ? qMin(1., speed + dt / 900) : held ? 0 : qMax(0., speed - dt / 400); if (speed > 0) { yaw = std::fmod(yaw + 360. / 14000 * dt * speed, 360); dirty = true; } tick.setInterval(go || speed > 0 || held || dirty ? 16 : 120);
    if (busy || !dirty || (!held && sent.isValid() && sent.elapsed() < cost * 4)) return; sent.start(); busy = true;   // sam obrót zajmuje najwyżej ćwierć rdzenia
    dirty = false; const double dpr = devicePixelRatioF(); const int px = qRound(qMin(width(), height()) * dpr);
    pool.start([this, m = mesh, px, dpr, y = yaw, p = pitch, z = zoom, id = turn] { QElapsedTimer w; w.start(); QImage im = stop ? QImage() : draw(*m, px, y, p, z); im.setDevicePixelRatio(dpr); QMetaObject::invokeMethod(this, [this, im, id, ms = int(w.elapsed())] { busy = false; cost = ms; if (id != turn) return; pic = QPixmap::fromImage(im); update(); }, Qt::QueuedConnection); });
}
void View::paintEvent(QPaintEvent *) { if (pic.isNull()) return; QPainter p(this); const QSizeF s = pic.deviceIndependentSize(); p.drawPixmap(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), pic); }
void View::mousePressEvent(QMouseEvent *e) { if (!mesh || e->button() != Qt::LeftButton) return; held = true; last = e->position().toPoint(); setCursor(Qt::ClosedHandCursor); }
void View::mouseMoveEvent(QMouseEvent *e) { if (!held) return; const QPoint q = e->position().toPoint(), d = q - last; last = q; yaw += d.x() * .7; pitch = qBound(-89., pitch + d.y() * .7, 89.); dirty = true; step(); }
void View::mouseReleaseEvent(QMouseEvent *e) { if (e->button() != Qt::LeftButton || !held) return; held = false; awake.start(); setCursor(Qt::OpenHandCursor); }
void View::mouseDoubleClickEvent(QMouseEvent *e) { if (mesh && e->button() == Qt::LeftButton) reset(); }
void View::wheelEvent(QWheelEvent *e) { if (!mesh || !e->angleDelta().y()) return e->ignore(); zoom = qBound(.5, zoom * std::pow(1.0015, e->angleDelta().y()), 8.); dirty = true; step(); e->accept(); }
void View::resizeEvent(QResizeEvent *) { dirty = true; }
void View::showEvent(QShowEvent *) { if (mesh) { clock.start(); awake.start(); tick.start(); } }
void View::enterEvent(QEnterEvent *) { if (mesh) { awake.start(); step(); } }
void View::hideEvent(QHideEvent *) { tick.stop(); held = false; }

// ------------------------------------------------------------------ nieruchome miniatury
Stills::Stills(std::function<void()> r) : ready(r) { pool.setMaxThreadCount(2); }
Stills::~Stills() { stop = true; pool.clear(); pool.waitForDone(); }
QPixmap Stills::get(const QFileInfo &f, int z) {
    if (!is(f)) return {}; const QString k = keyOf(f) + '|' + QString::number(z); if (auto i = have.constFind(k); i != have.cend()) return *i; if (asked.contains(k)) return {}; if (have.size() > 400) { have.clear(); asked.clear(); } asked << k;
    pool.start([this, k, z, p = f.filePath(), r = qApp->devicePixelRatio()] { auto m = load(p, stop); if (!m || stop) return; QImage im = draw(*m, qRound(z * r), 0); im.setDevicePixelRatio(r); QMetaObject::invokeMethod(this, [this, k, im] { have[k] = QPixmap::fromImage(im); if (ready) ready(); }, Qt::QueuedConnection); }); return {};
}
}
