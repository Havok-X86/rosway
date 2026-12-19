#include "media.h"
#include <QBuffer>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QNetworkReply>
#include <QPointer>
#include <QUrl>
static const char *kPath = "/org/mpris/MediaPlayer2", *kRoot = "org.mpris.MediaPlayer2", *kPlayer = "org.mpris.MediaPlayer2.Player", *kProps = "org.freedesktop.DBus.Properties";
static QDBusConnection bus() { return QDBusConnection::sessionBus(); }
static QDBusPendingCall ask(const QString &to, const char *iface, const char *m, const QVariantList &a) { auto q = QDBusMessage::createMethodCall(to, kPath, iface, m); q.setArguments(a); q.setAutoStartService(false); return bus().asyncCall(q, 3000); }
Media &Media::get() { static Media *m = new Media; return *m; }
Media::Media() {
    soon.setSingleShot(true); soon.setInterval(40); connect(&soon, &QTimer::timeout, this, [this] { refresh(); });
    bus().connect({}, kPath, kProps, "PropertiesChanged", this, SLOT(poke(QDBusMessage))); bus().connect({}, kPath, kPlayer, "Seeked", this, SLOT(poke(QDBusMessage)));
    if (auto i = bus().interface()) connect(i, &QDBusConnectionInterface::serviceOwnerChanged, this, [this](const QString &n) { if (n.startsWith("org.mpris.MediaPlayer2.")) scan(); }); scan();
}
void Media::poke(const QDBusMessage &) { if (!soon.isActive()) soon.start(); }
Media::Player *Media::find(const QString &b) { for (auto &p : list) if (p.bus == b) return &p; return nullptr; }
void Media::scan() {
    auto w = new QDBusPendingCallWatcher(bus().asyncCall(QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListNames")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater(); QDBusPendingReply<QStringList> r = *w; if (r.isError()) return; QStringList n; for (auto &s : r.value()) if (s.startsWith("org.mpris.MediaPlayer2.") && !s.endsWith(".playerctld")) n << s;   // playerctld tylko powtarza innych
        const int was = list.size(); list.removeIf([&](const Player &p) { return !n.contains(p.bus); }); if (!n.contains(pick)) pick.clear(); if (list.size() != was) emit changed();
        for (auto &s : n) if (!find(s)) {
            Player p; p.bus = s; p.name = s.section('.', 3, 3); list << p; auto i = new QDBusPendingCallWatcher(ask(s, kProps, "GetAll", {kRoot}), this);
            connect(i, &QDBusPendingCallWatcher::finished, this, [this, i, s] { i->deleteLater(); QDBusPendingReply<QVariantMap> r = *i; auto p = find(s); if (!p || r.isError()) return; auto m = r.value(); if (auto t = m["Identity"].toString(); !t.isEmpty()) p->name = t; p->entry = m["DesktopEntry"].toString(); p->raise = m["CanRaise"].toBool(); emit changed(); });
            read(s);
        }
    });
}
void Media::refresh() { for (auto &p : list) read(p.bus); }
void Media::read(const QString &b) {
    auto w = new QDBusPendingCallWatcher(ask(b, kProps, "GetAll", {kPlayer}), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, b] {
        w->deleteLater(); QDBusPendingReply<QVariantMap> r = *w; auto p = find(b); if (!p || r.isError()) return; const QVariantMap m = r.value(); const QVariant mv = m["Metadata"]; const QVariantMap d = mv.canConvert<QDBusArgument>() ? qdbus_cast<QVariantMap>(mv.value<QDBusArgument>()) : mv.toMap();
        const QString st = m["PlaybackStatus"].toString(); const bool on = st == "Playing"; if (on && !p->playing) p->turn = ++turns; p->playing = on; p->stopped = st != "Playing" && st != "Paused"; p->known = true;
        p->title = d["xesam:title"].toString().simplified(); p->artist = d["xesam:artist"].toStringList().join(", ").simplified(); if (p->artist.isEmpty()) p->artist = d["xesam:album"].toString().simplified(); p->art = d["mpris:artUrl"].toString(); if (p->title.isEmpty()) p->title = QUrl(d["xesam:url"].toString()).fileName();
        const QVariant t = d["mpris:trackid"]; p->track = t.canConvert<QDBusObjectPath>() ? t.value<QDBusObjectPath>().path() : t.toString(); p->len = qMax<qint64>(0, d["mpris:length"].toLongLong()); p->pos = m["Position"].toLongLong(); p->rate = m.contains("Rate") && m["Rate"].toDouble() > 0 ? m["Rate"].toDouble() : 1; p->at.start();
        p->next = m["CanGoNext"].toBool(); p->prev = m["CanGoPrevious"].toBool(); p->pause = m["CanPause"].toBool() || m["CanPlay"].toBool(); p->seek = m["CanSeek"].toBool() && p->len > 0 && !p->track.isEmpty(); p->hasShuffle = m.contains("Shuffle"); p->shuffle = m["Shuffle"].toBool(); p->loop = m["LoopStatus"].toString(); emit changed();
    });
}
QList<const Media::Player *> Media::live() const { QList<const Player *> l; for (auto &p : list) if (p.known && !p.stopped) l << &p; return l; }
bool Media::playing() const { for (auto &p : list) if (p.playing) return true; return false; }
const Media::Player *Media::current() const {
    const Player *best = nullptr; for (auto p : live()) { if (p->bus == pick) return p; if (!best || p->playing > best->playing || (p->playing == best->playing && p->turn > best->turn)) best = p; } return best;
}
void Media::call(const char *method, const QVariantList &args, bool root) { if (auto p = current()) { ask(p->bus, root ? kRoot : kPlayer, method, args); QTimer::singleShot(250, this, [this] { refresh(); }); } }
void Media::set(const char *prop, const QVariant &v) { if (auto p = current()) { ask(p->bus, kProps, "Set", {kPlayer, prop, QVariant::fromValue(QDBusVariant(v))}); QTimer::singleShot(250, this, [this] { refresh(); }); } }
void Media::seek(qint64 us) { auto c = current(); if (!c || !c->seek) return; auto p = find(c->bus); p->pos = us; p->at.start(); call("SetPosition", {QVariant::fromValue(QDBusObjectPath(p->track)), us}); }
void Media::cover(const QString &url, QObject *ctx, std::function<void(QImage)> done) {
    auto decode = [](QIODevice *d) { QImageReader r(d); r.setAutoTransform(true); QSize s = r.size(); if (s.width() > 8000 || s.height() > 8000) return QImage(); if (s.isValid()) r.setScaledSize(s.scaled(192, 192, Qt::KeepAspectRatioByExpanding)); return r.read(); };
    const QUrl u(url); if (u.isLocalFile()) { QFile f(u.toLocalFile()); done(QFileInfo(f).isFile() && f.open(QIODevice::ReadOnly) ? decode(&f) : QImage()); return; }
    if (u.scheme() == "data") { QByteArray b = url.section(',', 1).toLatin1(); b = url.section(',', 0, 0).endsWith(";base64") ? QByteArray::fromBase64(b) : QByteArray::fromPercentEncoding(b); QBuffer f(&b); f.open(QIODevice::ReadOnly); done(decode(&f)); return; }
    if (u.scheme() != "https" && u.scheme() != "http") { done({}); return; }
    QNetworkRequest q(u); q.setTransferTimeout(8000); q.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual); q.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual); auto r = net.get(q); connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 n) { if (n > 6 << 20) r->abort(); });
    connect(r, &QNetworkReply::finished, this, [r, done, decode, c = QPointer<QObject>(ctx)] { r->deleteLater(); if (c) done(r->error() ? QImage() : decode(r)); });
}
