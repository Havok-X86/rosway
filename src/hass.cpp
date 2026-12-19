#include "hass.h"
#include "ros.h"
#include "secrets.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
using namespace ros;

Hass &Hass::get() { static Hass *h = [] { auto x = new Hass; x->setParent(qApp); x->net.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy); x->load(); return x; }(); return *h; }
bool Hass::supported(const QString &d) { static const QStringList l{"light", "switch", "input_boolean", "fan", "cover", "climate", "media_player", "scene", "script", "button", "input_button", "automation", "sensor", "binary_sensor"}; return l.contains(d); }
static bool validId(const QString &id) { static const QRegularExpression r("^[a-z0-9_]+\\.[a-z0-9_]+$"); return r.match(id).hasMatch(); }
QString Hass::cleanUrl(QString u) {
    u = u.trimmed(); if (u.isEmpty()) return {}; const bool bare = !u.contains("://"); if (bare) u = "http://" + u; QUrl q(u, QUrl::StrictMode);
    if (!q.isValid() || q.host().isEmpty() || !q.userInfo().isEmpty() || (q.scheme() != "http" && q.scheme() != "https")) return {};
    QUrl r; r.setScheme(q.scheme()); r.setHost(q.host()); r.setPort(q.port() > 0 ? q.port() : bare ? 8123 : -1); return r.toString();
}
void Hass::load() { if (loaded) return; loaded = true; url = cleanUrl(cfg().value("hass/url").toString()); if (!url.isEmpty()) token = Secrets::token(url); }
QStringList Hass::chosen() const { QStringList r; for (auto &i : cfg().value("hass/entities").toStringList()) if (validId(i) && !r.contains(i)) r << i; return r; }
void Hass::choose(const QStringList &l) { cfg().setValue("hass/entities", l); cfg().sync(); emit changed(); }
QNetworkRequest Hass::req(const QString &base, const QString &tok, const QString &path) const {
    QNetworkRequest r(QUrl(base + path)); r.setRawHeader("Authorization", "Bearer " + tok.toUtf8()); r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"); r.setTransferTimeout(6000); return r;
}
QString Hass::fault(QNetworkReply *r) {
    const int c = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); if (c == 401 || c == 403) return TR("Home Assistant odrzucił token.");
    if (c >= 300 && c < 400) return TR("Serwer przekierowuje na inny adres. Wpisz adres docelowy."); if (r->error() == QNetworkReply::SslHandshakeFailedError) return TR("Certyfikat serwera nie jest zaufany."); if (c == 404) return TR("Pod tym adresem nie ma Home Assistant."); if (c) return QString(TR("Błąd serwera (%1).")).arg(c);
    return TR("Brak połączenia z Home Assistant.");
}
void Hass::connectTo(const QString &u, const QString &tok, std::function<void(QString)> done) {
    auto r = net.get(req(u, tok, "/api/states"));
    connect(r, &QNetworkReply::finished, this, [=, this] {
        r->deleteLater(); const int c = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); const auto j = QJsonDocument::fromJson(r->readAll());
        if (r->error() != QNetworkReply::NoError || c != 200) return done(fault(r)); if (!j.isArray()) return done(TR("Pod tym adresem nie ma Home Assistant."));
        if (url != u) { if (!url.isEmpty()) Secrets::forgetToken(url); choose({}); } gen++; url = u; token = tok; refused = false; error.clear(); kept = Secrets::saveToken(u, tok); cfg().setValue("hass/url", u); cfg().sync();
        ents.clear(); for (auto v : j.array()) take(v.toObject()); done({}); emit changed();
    });
}
void Hass::forget() { gen++; if (!url.isEmpty()) Secrets::forgetToken(url); url.clear(); token.clear(); ents.clear(); error.clear(); refused = false; cfg().remove("hass/url"); cfg().remove("hass/entities"); cfg().sync(); emit changed(); }
void Hass::take(const QJsonObject &o) { Entity e{o["entity_id"].toString(), o["state"].toString(), o["attributes"].toObject()}; if (validId(e.id) && supported(e.domain())) ents[e.id] = e; }
void Hass::refresh(bool all) {
    if (!configured() || refused || pending) return;   // po odrzuceniu tokenu nie próbujemy dalej: Home Assistant może zablokować adres komputera
    auto l = chosen(); for (auto &i : extra) if (validId(i) && !l.contains(i)) l << i; QStringList paths; if (all || l.size() > 12) paths << "/api/states"; else for (auto &i : l) paths << "/api/states/" + i;
    for (auto &p : paths) {
        pending++; auto r = net.get(req(url, token, p));
        connect(r, &QNetworkReply::finished, this, [this, r, p, g = gen] {
            r->deleteLater(); pending--; if (g != gen) return; const int c = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); const bool one = p.count('/') == 3;
            if (one && c == 404) { const QString id = p.section('/', 3); ents[id] = Entity{id, "unavailable", ents.value(id).attr}; error.clear(); }
            else if (r->error() != QNetworkReply::NoError || c != 200) { error = fault(r); refused = c == 401 || c == 403; }
            else { error.clear(); auto j = QJsonDocument::fromJson(r->readAll()); if (one) take(j.object()); else { QMap<QString, Entity> old; old.swap(ents); for (auto v : j.array()) take(v.toObject()); } }
            emit changed();
        });
    }
}
void Hass::call(const QString &id, const QString &service, const QJsonObject &extra, const QString &expect) {
    if (!configured() || refused || !validId(id)) return; QJsonObject o = extra; o["entity_id"] = id; if (!expect.isEmpty() && ents.contains(id)) { ents[id].state = expect; emit changed(); }
    const QString d = id.section('.', 0, 0); auto r = net.post(req(url, token, "/api/services/" + d + "/" + service), QJsonDocument(o).toJson(QJsonDocument::Compact));
    connect(r, &QNetworkReply::finished, this, [this, r, g = gen] {
        r->deleteLater(); if (g != gen) return; const int c = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); if (r->error() != QNetworkReply::NoError || c != 200) { error = c == 400 || c == 500 ? TR("Urządzenie nie wykonało polecenia.") : fault(r); refused = c == 401 || c == 403; emit changed(); QTimer::singleShot(2500, this, [this] { refresh(); }); return; }
        for (int ms : {250, 1200}) QTimer::singleShot(ms, this, [this] { refresh(); });   // część urządzeń zgłasza nowy stan z opóźnieniem
    });
}
