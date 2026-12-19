// Home Assistant przez REST API: stan wybranych urządzeń i wywoływanie usług. Token tylko w pęku kluczy albo w pamięci.
#pragma once
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <functional>
class Hass : public QObject {
    Q_OBJECT
public:
    struct Entity { QString id, state; QJsonObject attr; QString name() const { QString n = attr["friendly_name"].toString(); return n.isEmpty() ? id : n; } QString domain() const { return id.section('.', 0, 0); } bool ok() const { return state != "unavailable" && !state.isEmpty(); } };
    static Hass &get();
    static QString cleanUrl(QString u);                       // pusty: adres niepoprawny
    static bool supported(const QString &domain);
    bool configured() const { return !url.isEmpty() && !token.isEmpty(); }
    void load();                                              // adres z shell.conf, token z pęku kluczy (bez pytania o odblokowanie)
    void connectTo(const QString &url, const QString &token, std::function<void(QString)> done);   // done: błąd albo pusty tekst
    void forget();
    QStringList chosen() const; void choose(const QStringList &l);
    void refresh(bool all = false);
    void call(const QString &id, const QString &service, const QJsonObject &extra = {}, const QString &expect = {});   // expect: stan pokazywany, zanim odpowie serwer
    QStringList extra;                                        // urządzenia z kafelków szybkich ustawień, odświeżane razem z wybranymi
    QString url, error; bool kept = true;                     // kept: token zapisany na stałe
    QMap<QString, Entity> ents;
signals:
    void changed();
private:
    QNetworkAccessManager net; QString token; bool refused = false, loaded = false; int pending = 0; quint64 gen = 0;
    QNetworkRequest req(const QString &base, const QString &tok, const QString &path) const;
    static QString fault(class QNetworkReply *r);
    void take(const QJsonObject &o);
};
