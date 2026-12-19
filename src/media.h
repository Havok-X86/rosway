// Odtwarzacze obecne na magistrali D-Bus (MPRIS: przeglądarki, Spotify, VLC…): co gra i sterowanie. Wszystkie zapytania są asynchroniczne, bo działają w powłoce.
#pragma once
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QImage>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <functional>
class Media : public QObject {
    Q_OBJECT
public:
    struct Player {
        QString bus, name, entry, title, artist, art, track, loop; bool playing = false, stopped = true, next = false, prev = false, pause = false, seek = false, raise = false, hasShuffle = false, shuffle = false, known = false;
        qint64 len = 0, pos = 0, turn = 0; double rate = 1; QElapsedTimer at;   // czasy w µs; turn: kiedy ostatnio zaczął grać
        qint64 now() const { const qint64 p = pos + (playing && at.isValid() ? qint64(at.nsecsElapsed() / 1000 * rate) : 0); return len > 0 ? qBound<qint64>(0, p, len) : p; }
    };
    static Media &get();
    QList<Player> list;
    const Player *current() const;                            // wybrany ręcznie, inaczej ten, który ostatnio zaczął grać
    QList<const Player *> live() const;                       // grające i wstrzymane
    bool playing() const;
    void choose(const QString &bus) { pick = bus; emit changed(); }
    void call(const char *method, const QVariantList &args = {}, bool root = false);
    void set(const char *prop, const QVariant &v);
    void seek(qint64 us);
    void refresh();
    void cover(const QString &url, QObject *ctx, std::function<void(QImage)> done);   // okładka z pliku albo z adresu podanego przez odtwarzacz
signals:
    void changed();
private slots:
    void poke(const QDBusMessage &m);
private:
    Media(); void scan(); void read(const QString &bus); Player *find(const QString &bus);
    QString pick; QTimer soon; qint64 turns = 0; QNetworkAccessManager net;
};
