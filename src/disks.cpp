// Dyski dla Eksploratora (UDisks2). Bez usługi udisks2 pokazuje same zamontowane dyski.
#include "disks.h"
#include <QStorageInfo>
static const QString U = "org.freedesktop.UDisks2", BLK = U + ".Block", FS = U + ".Filesystem", ENC = U + ".Encrypted", DRV = U + ".Drive", PART = U + ".Partition", LOOP = U + ".Loop";
static QString bytes(const QVariant &v) { QByteArray b = v.toByteArray(); while (b.endsWith('\0')) b.chop(1); return QFile::decodeName(b); }
static QString objPath(const QVariant &v) { QString s = v.value<QDBusObjectPath>().path(); return s == "/" ? QString() : s; }
static bool hiddenMount(const QString &m) { for (auto p : {"/snap", "/var/lib/snapd", "/var/snap", "/boot", "/efi"}) if (m == p || m.startsWith(QString(p) + "/")) return true; return false; }
static bool hiddenFs(const QString &t) { return t == "squashfs" || t == "swap" || t == "LVM2_member" || t == "linux_raid_member"; }

QString Disk::name() const {
    QString where = mount.isEmpty() ? dev.section('/', -1) : mount;
    QString n = mount == "/" ? "Dysk systemowy" : !label.isEmpty() ? label : ros::str("shell32", typeId());
    return n + " (" + where + ")";
}
Disks::Disks(QObject *parent) : QObject(parent) {
    qDBusRegisterMetaType<UdIfaces>(); qDBusRegisterMetaType<UdObjects>();
    timer.setSingleShot(true); timer.setInterval(300); connect(&timer, &QTimer::timeout, this, &Disks::changed);
    auto b = QDBusConnection::systemBus(); const char *om = "org.freedesktop.DBus.ObjectManager";
    b.connect(U, "/org/freedesktop/UDisks2", om, "InterfacesAdded", this, SLOT(poke())); b.connect(U, "/org/freedesktop/UDisks2", om, "InterfacesRemoved", this, SLOT(poke()));
    b.connect(U, QString(), "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(poke()));
}
QList<Disk> Disks::list() const {
    QList<Disk> r;
    QDBusReply<UdObjects> rep = QDBusConnection::systemBus().call(QDBusMessage::createMethodCall(U, "/org/freedesktop/UDisks2", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects"), QDBus::Block, 5000);
    if (!rep.isValid()) {
        for (auto &s : QStorageInfo::mountedVolumes()) {
            QString fs = s.fileSystemType(); if (!s.device().startsWith("/dev/") || hiddenMount(s.rootPath()) || hiddenFs(fs)) continue;
            Disk d; d.dev = s.device(); d.label = s.name(); d.fs = fs; d.mount = s.rootPath(); d.size = s.bytesTotal(); d.free = s.bytesAvailable(); d.optical = fs == "iso9660" || fs == "udf"; r << d;
        }
        return r;
    }
    // partycje pomocnicze: EFI, zarezerwowana i odzyskiwania Windows, BIOS boot, rozszerzona /boot
    static const QStringList service = {"c12a7328-f81f-11d2-ba4b-00a0c93ec93b", "e3c9e316-0b5c-4db8-817d-f92df00215ae", "de94bba4-06d1-4d40-a16a-bfd50179d6ac", "21686148-6449-6e6f-744e-656564454649", "bc13c2ff-59e6-4262-a352-b275fd6f7172"};
    const UdObjects all = rep.value(); auto obj = [&](const QString &p) { return p.isEmpty() ? UdIfaces() : all.value(QDBusObjectPath(p)); };
    for (auto it = all.begin(); it != all.end(); ++it) {
        const UdIfaces &i = it.value(); if (!i.contains(BLK)) continue;
        const QVariantMap b = i[BLK]; Disk d; d.path = it.key().path(); d.dev = bytes(b["PreferredDevice"]); d.label = b["HintName"].toString(); if (d.label.isEmpty()) d.label = b["IdLabel"].toString();
        d.fs = b["IdType"].toString(); d.size = b["Size"].toLongLong(); d.drive = objPath(b["Drive"]); d.crypto = objPath(b["CryptoBackingDevice"]);
        if (b["HintIgnore"].toBool() || hiddenFs(d.fs) || service.contains(i.value(PART)["Type"].toString().toLower())) continue;
        if (i.contains(LOOP) && bytes(i[LOOP]["BackingFile"]).startsWith("/var/lib/snapd/")) continue;
        if (d.drive.isEmpty() && !d.crypto.isEmpty()) d.drive = objPath(obj(d.crypto).value(BLK)["Drive"]);
        const QVariantMap dr = obj(d.drive).value(DRV);
        d.optical = dr["MediaCompatibility"].toStringList().filter("optical").size() || d.fs == "iso9660" || d.fs == "udf"; d.removable = dr["MediaRemovable"].toBool() || QStringList{"usb", "sdio", "ieee1394"}.contains(dr["ConnectionBus"].toString());   // bez "Removable": bywa ustawione dla wewnętrznych dysków SATA
        d.ejectable = dr["Ejectable"].toBool(); d.powerOff = dr["CanPowerOff"].toBool();
        if (i.contains(FS)) {
            QStringList m; for (auto &x : qdbus_cast<QByteArrayList>(i[FS]["MountPoints"])) m << bytes(x);
            bool hid = false; for (auto &x : m) hid |= hiddenMount(x); if (hid) continue;
            d.mount = m.contains("/") ? "/" : m.value(0);
        } else if (i.contains(ENC)) { if (!objPath(i[ENC]["CleartextDevice"]).isEmpty()) continue; d.locked = true; }   // odblokowany dysk ma własny wpis
        else if (d.optical && !d.size) d.empty = true;
        else continue;
        if (!d.mount.isEmpty()) { QStorageInfo s(d.mount); d.size = s.bytesTotal(); d.free = s.bytesAvailable(); }
        r << d;
    }
    std::sort(r.begin(), r.end(), [](const Disk &a, const Disk &b) { auto k = [](const Disk &d) { return std::make_tuple(d.mount != "/", d.optical, d.removable, d.dev); }; return k(a) < k(b); });
    return r;
}
void Disks::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done) {
    auto msg = QDBusMessage::createMethodCall(U, path, iface, method); msg.setArguments(args); msg.setInteractiveAuthorizationAllowed(true);
    auto w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 120000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        w->deleteLater(); if (!w->isError()) { QVariant v = w->reply().arguments().value(0); done({}, v.canConvert<QDBusObjectPath>() ? v.value<QDBusObjectPath>().path() : v.toString()); return; }
        QString n = w->error().name(), m = w->error().message();
        if (n.contains("NotAuthorized")) m = "auth"; else if (n.endsWith("DeviceBusy") || m.contains("target is busy")) m = "Dysk jest używany. Zamknij programy i pliki, które z niego korzystają, i spróbuj ponownie."; else if (m.isEmpty()) m = n;
        done(m, {});
    });
}
void Disks::mount(const Disk &d, Done done) { call(d.path, FS, "Mount", {QVariantMap()}, done); }
void Disks::unlock(const Disk &d, const QString &pass, Done done) { call(d.path, ENC, "Unlock", {pass, QVariantMap()}, done); }
void Disks::unmount(const Disk &d, Done done) {
    auto lock = [=, this] { if (d.crypto.isEmpty()) done({}, {}); else call(d.crypto, ENC, "Lock", {QVariantMap()}, done); };
    if (d.mount.isEmpty()) { lock(); return; }
    call(d.path, FS, "Unmount", {QVariantMap()}, [=](QString e, QString) { if (e.isEmpty()) lock(); else done(e, {}); });
}
void Disks::eject(const Disk &d, Done done) {
    for (auto &o : list()) if (o.drive == d.drive && (!o.mount.isEmpty() || !o.crypto.isEmpty())) {   // po jednej partycji, potem od nowa
        if (!o.mount.isEmpty() && !o.canUnmount()) { done("Na tym dysku działa system.", {}); return; }
        unmount(o, [=, this](QString e, QString) { if (e.isEmpty()) eject(d, done); else done(e, {}); }); return;
    }
    if (d.optical || !d.powerOff) call(d.drive, DRV, "Eject", {QVariantMap()}, done); else call(d.drive, DRV, "PowerOff", {QVariantMap()}, done);
}
