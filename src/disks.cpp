// Dyski dla Eksploratora (UDisks2). Bez usługi udisks2 pokazuje same zamontowane dyski.
#include "disks.h"
#include "secrets.h"
#include <QStorageInfo>
#include <fcntl.h>
#include <linux/cdrom.h>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>
static const QString U = "org.freedesktop.UDisks2", BLK = U + ".Block", FS = U + ".Filesystem", ENC = U + ".Encrypted", DRV = U + ".Drive", PART = U + ".Partition", LOOP = U + ".Loop";
static QString bytes(const QVariant &v) { QByteArray b = v.toByteArray(); while (b.endsWith('\0')) b.chop(1); return QFile::decodeName(b); }
static QString objPath(const QVariant &v) { QString s = v.value<QDBusObjectPath>().path(); return s == "/" ? QString() : s; }
static bool hiddenMount(const QString &m) { for (auto p : {"/snap", "/var/lib/snapd", "/var/snap", "/boot", "/efi"}) if (m == p || m.startsWith(QString(p) + "/")) return true; return false; }
static bool hiddenFs(const QString &t) { return t == "squashfs" || t == "swap" || t == "LVM2_member" || t == "linux_raid_member"; }

QString Disk::name() const {
    QString where = mount.isEmpty() ? dev.section('/', -1) : mount;
    QString n = mount == "/" ? TR("Dysk systemowy") : !label.isEmpty() ? label : ros::str("shell32", typeId());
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
        d.fs = b["IdType"].toString(); d.uuid = b["IdUUID"].toString(); d.size = b["Size"].toLongLong(); d.drive = objPath(b["Drive"]); d.crypto = objPath(b["CryptoBackingDevice"]);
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
QString Disks::uuidOf(const QString &path) { return QDBusInterface(U, path, BLK, QDBusConnection::systemBus()).property("IdUUID").toString(); }
void Disks::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done) {
    auto msg = QDBusMessage::createMethodCall(U, path, iface, method); msg.setArguments(args); msg.setInteractiveAuthorizationAllowed(true);
    auto w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 120000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        w->deleteLater(); if (!w->isError()) { QVariant v = w->reply().arguments().value(0); done({}, v.canConvert<QDBusObjectPath>() ? v.value<QDBusObjectPath>().path() : v.toString()); return; }
        QString n = w->error().name(), m = w->error().message();
        if (n.contains("AlreadyMounted") || n.contains("AlreadyUnlocked")) m = "already"; else if (n.contains("NotAuthorized")) m = "auth"; else if (n.endsWith("DeviceBusy") || m.contains("target is busy")) m = TR("Dysk jest używany. Zamknij programy i pliki, które z niego korzystają, i spróbuj ponownie."); else if (m.isEmpty()) m = n;
        done(m, {});
    });
}
void Disks::mount(const Disk &d, Done done) {
    call(d.path, FS, "Mount", {QVariantMap()}, [=, this](QString e, QString m) {
        if (e == "already") for (auto &x : list()) if (x.path == d.path && !x.mount.isEmpty()) { done({}, x.mount); return; }   // inne okno lub powłoka były szybsze
        done(e, m);
    });
}
static QString askPass(const Disk &d, QWidget *parent, bool *save, bool wrong) {
    QDialog q(parent); q.setWindowTitle(TR("Zaszyfrowany dysk")); q.setWindowIcon(ros::icon(d.icon())); auto g = new QGridLayout(&q); auto ic = new QLabel; ic->setPixmap(ros::icon("shell48").pixmap(32, 32)); g->addWidget(ic, 0, 0, 2, 1, Qt::AlignTop);
    g->addWidget(new QLabel(d.name() + (wrong ? TR("\n\nNieprawidłowe hasło. Spróbuj ponownie:") : TR("\n\nPodaj hasło, aby odblokować dysk:"))), 0, 1); auto e = new QLineEdit; e->setEchoMode(QLineEdit::Password); e->setMinimumWidth(260); g->addWidget(e, 1, 1);
    auto c = new QCheckBox(TR("&Zapamiętaj hasło")); c->setChecked(*save); c->setEnabled(!d.uuid.isEmpty() && Secrets::available()); c->setToolTip(c->isEnabled() ? TR("Hasło trafi do pęku kluczy chronionego hasłem logowania.") : TR("Brak pęku kluczy (gnome-keyring).")); g->addWidget(c, 2, 1);
    auto b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); g->addWidget(b, 3, 0, 1, 2); QObject::connect(b, &QDialogButtonBox::accepted, &q, &QDialog::accept); QObject::connect(b, &QDialogButtonBox::rejected, &q, &QDialog::reject); e->setFocus();
    if (q.exec() != QDialog::Accepted) return {}; *save = c->isEnabled() && c->isChecked(); return e->text();
}
static bool wrongPass(const QString &e) { return e.contains("No key available") || e.contains("Operation not permitted") || e.contains("Failed to activate"); }
void Disks::open(const Disk &d, QWidget *parent, bool ask, Done done) {
    if (!d.locked) { mount(d, done); return; }
    auto opened = [=, this](QString obj) { for (auto &n : list()) if (n.path == obj && !n.locked) { mount(n, done); return; } done({}, {}); };   // w środku może być LVM: jego woluminy są osobno na liście
    auto attempt = std::make_shared<std::function<void(QString, bool, bool)>>(); QPointer<QWidget> par(parent); bool had = parent;
    *attempt = [=, this](QString pass, bool fromRing, bool save) {
        if (pass.isEmpty()) { done("cancel", {}); *attempt = nullptr; return; }
        unlock(d, pass, [=, this](QString e, QString obj) {
            if (e.isEmpty()) { if (save && !Secrets::saveDiskPass(d.uuid, d.name(), pass)) QMessageBox::warning(par, TR("Zaszyfrowany dysk"), TR("Dysk jest odblokowany, ale nie udało się zapisać hasła w pęku kluczy.")); opened(obj); *attempt = nullptr; return; }
            if (!wrongPass(e) || !ask || (had && !par)) { done(wrongPass(e) ? TR("Zapisane hasło nie pasuje do tego dysku.") : e, {}); *attempt = nullptr; return; }
            bool s = save || fromRing; QString p = askPass(d, par, &s, true); (*attempt)(p, false, s);
        });
    };
    QString p = Secrets::diskPass(d.uuid, ask); if (!p.isEmpty()) { (*attempt)(p, true, false); return; }
    if (!ask) { done("cancel", {}); *attempt = nullptr; return; }
    bool s = false; p = askPass(d, par, &s, false); (*attempt)(p, false, s);
}
void Disks::unlock(const Disk &d, const QString &pass, Done done) { call(d.path, ENC, "Unlock", {pass, QVariantMap()}, done); }
void Disks::unmount(const Disk &d, Done done) {
    auto lock = [=, this] { if (d.crypto.isEmpty()) done({}, {}); else call(d.crypto, ENC, "Lock", {QVariantMap()}, done); };
    if (d.mount.isEmpty()) { lock(); return; }
    call(d.path, FS, "Unmount", {QVariantMap()}, [=](QString e, QString) { if (e.isEmpty()) lock(); else done(e, {}); });
}
void Disks::tray(const Disk &d, Done done) {
    QByteArray dev = QFile::encodeName(d.dev); int fd = ::open(dev.constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); bool out = fd >= 0 && ioctl(fd, CDROM_DRIVE_STATUS, CDSL_CURRENT) == CDS_TRAY_OPEN;
    if (!out) { if (fd >= 0) ::close(fd); call(d.drive, DRV, "Eject", {QVariantMap()}, [done](QString e, QString) { done(e, TR("Tacka wysunięta. Włóż dysk i kliknij napęd ponownie, aby ją zamknąć.")); }); return; }
    QPointer<Disks> me(this); std::thread([=] {   // zamykanie trwa kilka sekund
        bool ok = ioctl(fd, CDROMCLOSETRAY) == 0; ::close(fd);
        QMetaObject::invokeMethod(qApp, [=] { if (me) done(ok ? QString() : QString(TR("Tego napędu nie można zamknąć programowo. Wsuń tackę ręcznie.")), TR("Tacka zamknięta.")); });
    }).detach();
}
void Disks::eject(const Disk &d, Done done) {
    for (auto &o : list()) if (o.drive == d.drive && (!o.mount.isEmpty() || !o.crypto.isEmpty())) {   // po jednej partycji, potem od nowa
        if (!o.mount.isEmpty() && !o.canUnmount()) { done(TR("Na tym dysku działa system."), {}); return; }
        unmount(o, [=, this](QString e, QString) { if (e.isEmpty()) eject(d, done); else done(e, {}); }); return;
    }
    if (d.optical || !d.powerOff) call(d.drive, DRV, "Eject", {QVariantMap()}, done); else call(d.drive, DRV, "PowerOff", {QVariantMap()}, done);
}

// ---------------------------------------------------------------- automatyczne montowanie (w powłoce)
static QString autoKey(const Disk &d) { return "disks/auto-" + d.uuid; }
bool autoMount(const Disk &d) {
    if (d.optical || d.mount == "/" || d.path.isEmpty()) return false;
    ros::cfg().sync(); return ros::cfg().value(autoKey(d), d.removable && ros::cfg().value("disks/automount", true).toBool()).toBool();
}
void setAutoMount(const Disk &d, bool on) { if (d.uuid.isEmpty()) return; ros::cfg().setValue(autoKey(d), on); ros::cfg().sync(); }

class AutoMounter : public QObject {
public:
    Disks dk{this}; QStringList seen; QTimer again; bool first = true;   // seen: dyski już obsłużone, żeby nie montować ponownie tego, co użytkownik odmontował
    QString state = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/rosway-disks";   // przetrwa ponowny start powłoki, ale nie wylogowanie
    AutoMounter() : QObject(qApp) {
        QFile f(state); if (f.open(QIODevice::ReadOnly)) { seen = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts); first = false; }
        again.setSingleShot(true); again.setInterval(3000); connect(&again, &QTimer::timeout, this, [this] { run(); }); connect(&dk, &Disks::changed, this, [this] { run(); }); run();
    }
    void run() {
        auto l = dk.list(); QStringList now; for (auto &d : l) now << d.path + " " + d.uuid;   // ten sam port, ale inny pendrive: nowy wpis
        seen.erase(std::remove_if(seen.begin(), seen.end(), [&](const QString &s) { return !now.contains(s); }), seen.end()); bool hot = !first; first = false;
        for (auto &d : l) {
            QString k = d.path + " " + d.uuid; if (seen.contains(k) || d.path.isEmpty()) continue;
            bool want = d.mount.isEmpty() && autoMount(d); if (!want) seen << k;
            if (want) {
                // przy zablokowanym ekranie nic nie montujemy, dopiero po odblokowaniu
                if (QProcess::execute("pgrep", {"-u", qEnvironmentVariable("USER"), "-fx", "rosway lock.*"}) == 0) { if (!hot) first = true; again.start(); continue; }
                seen << k; QString name = d.name().section(" (", 0, 0); bool lock = d.locked; QString ic = "file://" + ros::dataDir() + "/icons/32/" + d.icon() + ".png";
                dk.open(d, nullptr, hot, [=](QString e, QString m) {
                    if (e == "auth") notify(TR("Eksplorator"), ic, name, TR("System wymaga hasła administratora, żeby zamontować ten dysk. Otwórz go w oknie Mój komputer."));
                    else if (!e.isEmpty() && e != "cancel" && e != "already" && hot) notify(TR("Eksplorator"), ic, name, e);
                    else if (hot && e.isEmpty() && !m.isEmpty()) notify(TR("Eksplorator"), ic, name, (lock ? TR("Dysk odblokowany: ") : TR("Dysk gotowy do użycia: ")) + m);
                });
            }
        }
        QFile f(state); if (f.open(QIODevice::WriteOnly)) f.write(seen.join('\n').toUtf8());
    }
};
void startAutoMount() { new AutoMounter; }
