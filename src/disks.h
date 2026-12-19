// Dyski dla Eksploratora: lista, montowanie i wysuwanie przez UDisks2 (D-Bus).
#pragma once
#include "ros.h"
#include <QtDBus>
typedef QMap<QString, QVariantMap> UdIfaces;
typedef QMap<QDBusObjectPath, UdIfaces> UdObjects;

struct Disk {
    QString path, dev, label, fs, mount, drive, crypto;   // path: obiekt UDisks2 (pusty bez UDisks2), crypto: zaszyfrowana partycja pod tym dyskiem
    qint64 size = 0, free = 0;
    bool removable = false, optical = false, locked = false, empty = false, ejectable = false, powerOff = false;
    QString name() const;
    const char *typeId() const { return optical ? "IDS_DRIVE_CDROM" : removable ? "IDS_DRIVE_REMOVABLE" : "IDS_DRIVE_FIXED"; }
    const char *icon() const { return optical ? "shell12" : removable ? "shell8" : "shell9"; }
    bool canUnmount() const { return !path.isEmpty() && (mount.startsWith("/media/") || mount.startsWith("/run/media/") || mount.startsWith("/mnt")); }   // nigdy dysków samego systemu
};
class Disks : public QObject {
    Q_OBJECT
public:
    typedef std::function<void(QString error, QString result)> Done;   // error: pusty = udało się
    explicit Disks(QObject *parent);
    QList<Disk> list() const;
    void mount(const Disk &d, Done done);
    void unlock(const Disk &d, const QString &pass, Done done);        // wynik: obiekt odblokowanego dysku
    void unmount(const Disk &d, Done done);                            // zamyka też szyfrowanie
    void eject(const Disk &d, Done done);                              // odmontowuje wszystkie partycje i odłącza nośnik
signals:
    void changed();
private slots:
    void poke() { timer.start(); }
private:
    QTimer timer;
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done);
};
