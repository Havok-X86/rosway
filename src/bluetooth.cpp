// Bluetooth przez BlueZ (D-Bus systemowy): ikona w zasobniku z szybkim menu urządzeń, agent parowania
// (PIN, potwierdzenie kodu) w powłoce i okno „Urządzenia Bluetooth” (rosway control bluetooth).
#include "ros.h"
#include <QtDBus>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTreeWidget>
using namespace ros;

typedef QMap<QString, QVariantMap> BtIfaces;
typedef QMap<QDBusObjectPath, BtIfaces> BtObjects;
Q_DECLARE_METATYPE(BtIfaces)
Q_DECLARE_METATYPE(BtObjects)

void notify(const QString &app, const QString &icon, const QString &summary, const QString &body);

namespace {
const QString B = "org.bluez", DEV = "org.bluez.Device1", AD = "org.bluez.Adapter1", BAT = "org.bluez.Battery1", PROPS = "org.freedesktop.DBus.Properties";
QDBusConnection sys() { return QDBusConnection::systemBus(); }

struct Dev { QString path; QVariantMap p; int battery = -1;
    QString name() const { QString n = p.value("Alias", p.value("Name")).toString(); return n.isEmpty() ? p.value("Address").toString() : n; }
    bool named() const { return p.contains("Name"); }
    bool paired() const { return p.value("Paired").toBool() || p.value("Bonded").toBool(); }
    bool connected() const { return p.value("Connected").toBool(); }
    QString icon() const { return p.value("Icon").toString(); }
};
QString kind(const QString &icon) {
    if (icon.startsWith("audio-head")) return TR("Słuchawki"); if (icon.startsWith("audio")) return TR("Głośnik");
    if (icon == "input-mouse") return TR("Mysz"); if (icon == "input-keyboard") return TR("Klawiatura"); if (icon == "input-gaming") return TR("Kontroler");
    if (icon == "input-tablet") return "Tablet"; if (icon == "phone") return TR("Telefon"); if (icon == "computer") return TR("Komputer");
    if (icon.startsWith("camera")) return TR("Aparat"); if (icon == "printer") return TR("Drukarka"); return TR("Urządzenie");
}
QIcon devIcon(const QString &icon) { QIcon i = icon.isEmpty() ? QIcon() : entryIcon(icon); return i.isNull() ? entryIcon("bluetooth") : i; }

// stan BlueZ: pierwszy adapter i jego urządzenia, odświeżane sygnałami
class Model : public QObject {
    Q_OBJECT
public:
    QString adapter; QVariantMap ad; QMap<QString, Dev> devs; bool present = false;
    static Model &get() { static Model *m = new Model; return *m; }
    Model() {
        qDBusRegisterMetaType<BtIfaces>(); qDBusRegisterMetaType<BtObjects>();
        sys().connect(B, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(added(QDBusObjectPath, BtIfaces)));
        sys().connect(B, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", this, SLOT(removed(QDBusObjectPath, QStringList)));
        sys().connect(B, QString(), PROPS, "PropertiesChanged", this, SLOT(props(QString, QVariantMap, QStringList, QDBusMessage)));
        auto w = new QDBusServiceWatcher(B, sys(), QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] { QTimer::singleShot(500, this, [this] { load(); }); });
        load();
    }
    void load() {
        adapter.clear(); ad.clear(); devs.clear();
        QDBusReply<BtObjects> r = sys().call(QDBusMessage::createMethodCall(B, "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects"), QDBus::Block, 3000);
        if (r.isValid()) { const BtObjects objs = r.value(); for (auto it = objs.begin(); it != objs.end(); ++it) take(it.key().path(), it.value()); }
        present = !adapter.isEmpty(); emit changed();
    }
    void take(const QString &path, const BtIfaces &i) {
        if (i.contains(AD) && adapter.isEmpty()) { adapter = path; ad = i[AD]; }
        if (i.contains(DEV)) { auto &d = devs[path]; d.path = path; d.p = i[DEV]; }
        if (i.contains(BAT) && devs.contains(path)) devs[path].battery = i[BAT].value("Percentage").toInt();
    }
    QList<Dev> list(bool all) const {
        QList<Dev> l; for (auto &d : devs) if (d.p.value("Adapter").value<QDBusObjectPath>().path() == adapter && (d.paired() || (all && d.named()))) l << d;
        std::sort(l.begin(), l.end(), [](const Dev &a, const Dev &b) { return a.paired() != b.paired() ? a.paired() : a.name().localeAwareCompare(b.name()) < 0; });
        return l;
    }
    bool powered() const { return ad.value("Powered").toBool(); }
    void set(const QString &path, const QString &iface, const QString &prop, const QVariant &v) {
        sys().asyncCall(QDBusMessage::createMethodCall(B, path, PROPS, "Set") << iface << prop << QVariant::fromValue(QDBusVariant(v)));
    }
    // wywołanie z odpowiedzią (błąd: tekst)
    void call(const QString &path, const QString &iface, const QString &m, const QVariantList &args, std::function<void(QString)> done, int timeout = 30000) {
        auto msg = QDBusMessage::createMethodCall(B, path, iface, m); msg.setArguments(args);
        auto w = new QDBusPendingCallWatcher(sys().asyncCall(msg, timeout), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] { w->deleteLater(); if (done) done(w->isError() ? w->error().message().isEmpty() ? w->error().name() : w->error().message() : QString()); });
    }
    void connectDev(const QString &path, std::function<void(QString)> done = {}) { call(path, DEV, "Connect", {}, done); }
    void disconnectDev(const QString &path, std::function<void(QString)> done = {}) { call(path, DEV, "Disconnect", {}, done); }
    void pair(const QString &path, std::function<void(QString)> done) {
        call(path, DEV, "Pair", {}, [this, path, done](QString e) {
            if (!e.isEmpty() && !e.contains("AlreadyExists")) { done(e); return; }
            set(path, DEV, "Trusted", true); connectDev(path, done);
        }, 90000);
    }
    void remove(const QString &path, std::function<void(QString)> done = {}) { call(adapter, AD, "RemoveDevice", {QVariant::fromValue(QDBusObjectPath(path))}, done); }
signals:
    void changed();
    void connection(const QString &path, bool on);
public slots:
    void added(const QDBusObjectPath &p, const BtIfaces &i) { bool had = present; take(p.path(), i); present = !adapter.isEmpty(); if (!had && present) load(); else emit changed(); }
    void removed(const QDBusObjectPath &p, const QStringList &i) {
        if (i.contains(DEV)) devs.remove(p.path());
        if (i.contains(BAT) && devs.contains(p.path())) devs[p.path()].battery = -1;
        if (i.contains(AD) && p.path() == adapter) { load(); return; }
        emit changed();
    }
    void props(const QString &iface, const QVariantMap &ch, const QStringList &inv, const QDBusMessage &m) {
        QString path = m.path();
        if (iface == AD && path == adapter) { for (auto it = ch.begin(); it != ch.end(); ++it) ad[it.key()] = it.value(); for (auto &k : inv) ad.remove(k); }
        else if (iface == DEV && devs.contains(path)) {
            auto &d = devs[path]; bool was = d.connected();
            for (auto it = ch.begin(); it != ch.end(); ++it) d.p[it.key()] = it.value(); for (auto &k : inv) d.p.remove(k);
            if (ch.contains("Connected") && was != d.connected()) emit connection(path, d.connected());
        } else if (iface == BAT && devs.contains(path) && ch.contains("Percentage")) devs[path].battery = ch["Percentage"].toInt();
        else return;
        emit changed();
    }
};

// agent parowania: okna z kodem PIN / potwierdzeniem; odmowa = org.bluez.Error.Rejected
class Agent : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
    QString nameOf(const QDBusObjectPath &p) { auto &m = Model::get(); return m.devs.contains(p.path()) ? m.devs[p.path()].name() : p.path().section('/', -1).mid(4).replace('_', ':'); }
    void reject() { sendErrorReply("org.bluez.Error.Rejected", TR("Odrzucono")); }
    bool ask(const QString &text) {
        QMessageBox b(QMessageBox::Question, TR("Parowanie Bluetooth"), text, QMessageBox::Yes | QMessageBox::No); b.setWindowIcon(entryIcon("bluetooth"));
        return b.exec() == QMessageBox::Yes;
    }
    QMessageBox *shown = nullptr;
    void display(const QString &text) {
        if (shown) shown->close();
        shown = new QMessageBox(QMessageBox::Information, TR("Parowanie Bluetooth"), text, QMessageBox::Ok); shown->setAttribute(Qt::WA_DeleteOnClose);
        connect(shown, &QObject::destroyed, this, [this] { shown = nullptr; }); shown->show();
    }
public slots:
    void Release() {}
    QString RequestPinCode(const QDBusObjectPath &d) {
        bool ok; QString pin = QInputDialog::getText(nullptr, TR("Parowanie Bluetooth"), QString(TR("Wpisz kod PIN urządzenia „%1”:")).arg(nameOf(d)), QLineEdit::Normal, "", &ok);
        if (!ok || pin.isEmpty()) reject(); return pin;
    }
    uint RequestPasskey(const QDBusObjectPath &d) {
        bool ok; int k = QInputDialog::getInt(nullptr, TR("Parowanie Bluetooth"), QString(TR("Wpisz klucz (6 cyfr) urządzenia „%1”:")).arg(nameOf(d)), 0, 0, 999999, 1, &ok);
        if (!ok) reject(); return uint(k);
    }
    void DisplayPinCode(const QDBusObjectPath &d, const QString &pin) { display(QString(TR("Wpisz na urządzeniu „%1” kod PIN:\n\n%2")).arg(nameOf(d), pin)); }
    void DisplayPasskey(const QDBusObjectPath &d, uint key, ushort) { display(QString(TR("Wpisz na urządzeniu „%1” klucz i naciśnij Enter:\n\n%2")).arg(nameOf(d)).arg(key, 6, 10, QChar('0'))); }
    void RequestConfirmation(const QDBusObjectPath &d, uint key) {
        if (!ask(QString(TR("Czy urządzenie „%1” pokazuje ten sam kod?\n\n%2")).arg(nameOf(d)).arg(key, 6, 10, QChar('0')))) reject();
    }
    void RequestAuthorization(const QDBusObjectPath &d) { if (!ask(QString(TR("Zezwolić na sparowanie z urządzeniem „%1”?")).arg(nameOf(d)))) reject(); }
    void AuthorizeService(const QDBusObjectPath &d, const QString &) {
        auto &m = Model::get(); if (m.devs.contains(d.path()) && (m.devs[d.path()].paired() || m.devs[d.path()].p.value("Trusted").toBool())) return;
        if (!ask(QString(TR("Urządzenie „%1” chce użyć usługi Bluetooth. Zezwolić?")).arg(nameOf(d)))) reject();
    }
    void Cancel() { if (shown) shown->close(); }
};
}

// ------------------------------------------------------------------ zasobnik
void startBluetooth(QToolButton *btn, std::function<void(QMenu *)> popup, std::function<void()> changed) {
    if (!sys().isConnected()) { btn->hide(); return; }
    auto &m = Model::get();
    auto a = new Agent; a->setParent(&m);
    if (sys().registerObject("/org/rosway/bluetooth/agent", a, QDBusConnection::ExportAllSlots)) {
        auto reg = [] {
            QDBusInterface am(B, "/org/bluez", "org.bluez.AgentManager1", sys());
            am.asyncCall("RegisterAgent", QVariant::fromValue(QDBusObjectPath("/org/rosway/bluetooth/agent")), QString("KeyboardDisplay"));
            am.asyncCall("RequestDefaultAgent", QVariant::fromValue(QDBusObjectPath("/org/rosway/bluetooth/agent")));
        };
        reg(); QObject::connect(&m, &Model::changed, a, [reg, had = m.present]() mutable { if (Model::get().present && !had) reg(); had = Model::get().present; });
    }
    auto upd = [btn, changed] {
        auto &m = Model::get(); bool vis = m.present;
        if (vis) {
            QStringList on; for (auto &d : m.list(false)) if (d.connected()) on << (d.battery >= 0 ? QString("%1 (%2%)").arg(d.name()).arg(d.battery) : d.name());
            if (int lb = liber::bar(); lb >= 0) btn->setIcon(liber::glyph("bluetooth", lb)); else btn->setIcon(entryIcon(!m.powered() ? "bluetooth-disabled" : "bluetooth-active"));
            btn->setToolTip(!m.powered() ? TR("Bluetooth: wyłączony") : on.isEmpty() ? TR("Bluetooth: brak połączonych urządzeń") : "Bluetooth: " + on.join(", "));
        }
        if (vis != btn->isVisible()) { btn->setVisible(vis); changed(); }
    };
    QObject::connect(&m, &Model::changed, btn, upd); upd(); QObject::connect(btn, &QWidget::windowIconTextChanged, btn, upd);   // zmiana stylu paska
    QObject::connect(&m, &Model::connection, btn, [](const QString &path, bool on) {
        auto &m = Model::get(); if (!m.devs.contains(path)) return; const Dev &d = m.devs[path];
        notify("Bluetooth", d.icon().isEmpty() ? "bluetooth" : d.icon(), on ? TR("Połączono urządzenie Bluetooth") : TR("Rozłączono urządzenie Bluetooth"), d.name());
    });
    QObject::connect(btn, &QToolButton::clicked, btn, [btn, popup] {
        if (openSidePanel("bt", btn->screen())) return;
        auto &m = Model::get(); auto menu = new QMenu(btn);
        auto pw = menu->addAction(TR("Bluetooth &włączony"), [] { auto &m = Model::get(); m.set(m.adapter, AD, "Powered", !m.powered()); });
        pw->setCheckable(true); pw->setChecked(m.powered());
        if (m.powered()) {
            menu->addSeparator(); auto l = m.list(false);
            if (l.isEmpty()) menu->addAction(TR("(brak sparowanych urządzeń)"))->setEnabled(false);
            for (auto &d : l) {
                QString path = d.path, name = d.name(); bool c = d.connected();
                auto act = menu->addAction(devIcon(d.icon()), name + (d.battery >= 0 && c ? QString("\t%1%").arg(d.battery) : QString()), [path, name, c] {
                    auto done = [name, c](QString e) { if (!e.isEmpty()) notify("Bluetooth", "bluetooth-disabled", c ? TR("Nie można rozłączyć urządzenia") : TR("Nie można połączyć z urządzeniem"), name + ": " + e); };
                    if (c) Model::get().disconnectDev(path, done); else Model::get().connectDev(path, done);
                });
                act->setCheckable(true); act->setChecked(c); act->setToolTip(c ? TR("Kliknij, aby rozłączyć") : TR("Kliknij, aby połączyć"));
            }
            menu->addSeparator();
            menu->addAction(TR("&Dodaj urządzenie…"), [] { QProcess::startDetached("rosway", {"control", "bluetooth", "scan"}); });
        }
        menu->setDefaultAction(menu->addAction(entryIcon("bluetooth"), TR("&Urządzenia Bluetooth…"), [] { QProcess::startDetached("rosway", {"control", "bluetooth"}); }));
        popup(menu);
    });
}

// ------------------------------------------------------------------ okno „Urządzenia Bluetooth”
void bluetoothManager(bool scan) {
    auto &m = Model::get();
    QDialog d; d.setWindowTitle(TR("Urządzenia Bluetooth")); d.setWindowIcon(entryIcon("bluetooth")); d.resize(520, 400);
    auto v = new QVBoxLayout(&d); v->setContentsMargins(11, 11, 11, 6);
    auto top = new QHBoxLayout; v->addLayout(top);
    auto pw = new QCheckBox(TR("Bluetooth &włączony")), vis = new QCheckBox(TR("&Widoczny dla innych urządzeń")); top->addWidget(pw); top->addWidget(vis); top->addStretch();
    auto adName = new QLabel; top->addWidget(adName);
    auto mid = new QHBoxLayout; v->addLayout(mid, 1);
    auto t = new QTreeWidget; t->setHeaderLabels({TR("Urządzenie"), TR("Typ"), TR("Stan"), TR("Bateria")}); t->setRootIsDecorated(false); t->setIconSize({16, 16});
    t->header()->setSectionResizeMode(0, QHeaderView::Stretch); t->header()->setStretchLastSection(false); mid->addWidget(t, 1);
    auto bl = new QVBoxLayout; mid->addLayout(bl);
    auto bScan = new QPushButton(TR("&Szukaj")), bPair = new QPushButton(TR("&Paruj")), bCon = new QPushButton(TR("&Połącz")), bDis = new QPushButton(TR("&Rozłącz")), bDel = new QPushButton(TR("&Usuń"));
    for (auto b : {bScan, bPair, bCon, bDis, bDel}) bl->addWidget(b);
    bScan->setCheckable(true); bl->addStretch();
    auto status = new QLabel(" "); status->setFrameShape(QFrame::StyledPanel); status->setFrameShadow(QFrame::Sunken); v->addWidget(status);
    auto bb = new QDialogButtonBox(QDialogButtonBox::Close); v->addWidget(bb); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QSet<QString> busy;
    auto cur = [t]() -> QString { auto i = t->currentItem(); return i ? i->data(0, Qt::UserRole).toString() : QString(); };
    std::function<void()> fill;
    auto buttons = [&] {
        auto &m = Model::get(); QString p = cur(); bool has = m.devs.contains(p) && !busy.contains(p); Dev dv = m.devs.value(p);
        bool on = m.present && m.powered();
        bPair->setEnabled(on && has && !dv.paired()); bCon->setEnabled(on && has && dv.paired() && !dv.connected());
        bDis->setEnabled(on && has && dv.connected()); bDel->setEnabled(m.present && has && dv.paired()); bScan->setEnabled(on);
    };
    fill = [&] {
        auto &m = Model::get(); QString sel = cur();
        pw->setEnabled(m.present); vis->setEnabled(m.present && m.powered());
        { QSignalBlocker b1(pw), b2(vis); pw->setChecked(m.powered()); vis->setChecked(m.ad.value("Discoverable").toBool()); }
        bool disc = m.ad.value("Discovering").toBool(); { QSignalBlocker b(bScan); bScan->setChecked(disc); } bScan->setText(disc ? TR("Zatrzymaj &szukanie") : TR("&Szukaj"));
        adName->setText(m.present ? QString(TR("Ten komputer: %1")).arg(m.ad.value("Alias").toString()) : TR("Nie znaleziono adaptera Bluetooth"));
        t->clear();
        for (auto &dv : m.list(true)) {
            if (!dv.paired() && !disc) continue;
            auto it = new QTreeWidgetItem(t, {dv.name(), kind(dv.icon()),
                busy.contains(dv.path) ? TR("Proszę czekać…") : dv.connected() ? TR("Połączone") : dv.paired() ? TR("Sparowane") : TR("Dostępne"),
                dv.battery >= 0 ? QString("%1%").arg(dv.battery) : QString()});
            it->setIcon(0, devIcon(dv.icon())); it->setData(0, Qt::UserRole, dv.path);
            if (dv.connected()) { QFont f = it->font(0); f.setBold(true); it->setFont(0, f); }
            if (dv.path == sel) t->setCurrentItem(it);
        }
        for (int c = 1; c < 4; c++) t->resizeColumnToContents(c);
        buttons();
    };
    auto run = [&](const QString &what, std::function<void(const QString &, std::function<void(QString)>)> f) {
        QString p = cur(); if (p.isEmpty()) return; QString name = Model::get().devs.value(p).name();
        busy << p; status->setText(QString("%1: %2…").arg(what, name)); fill();
        QPointer<QDialog> dp(&d);
        f(p, [&, dp, p, name, what](QString e) { if (!dp) return; busy.remove(p); status->setText(e.isEmpty() ? QString(TR("%1: %2 — gotowe.")).arg(what, name) : QString(TR("%1: %2 — błąd: %3")).arg(what, name, e)); fill(); });
    };
    QObject::connect(&m, &Model::changed, &d, [&] { fill(); });
    QObject::connect(t, &QTreeWidget::currentItemChanged, &d, [&] { buttons(); });
    QObject::connect(pw, &QCheckBox::toggled, &d, [](bool on) { auto &m = Model::get(); m.set(m.adapter, AD, "Powered", on); });
    QObject::connect(vis, &QCheckBox::toggled, &d, [](bool on) { auto &m = Model::get(); m.set(m.adapter, AD, "Discoverable", on); });
    QObject::connect(bScan, &QPushButton::toggled, &d, [&](bool on) {
        auto &m = Model::get(); m.call(m.adapter, AD, on ? "StartDiscovery" : "StopDiscovery", {}, [&, on](QString e) { if (!e.isEmpty()) status->setText(TR("Szukanie: ") + e); });
        status->setText(on ? TR("Szukanie urządzeń… Włącz w urządzeniu tryb parowania.") : " "); fill();
    });
    QObject::connect(bPair, &QPushButton::clicked, &d, [&] { run(TR("Parowanie"), [](auto p, auto done) { Model::get().pair(p, done); }); });
    QObject::connect(bCon, &QPushButton::clicked, &d, [&] { run(TR("Łączenie"), [](auto p, auto done) { Model::get().connectDev(p, done); }); });
    QObject::connect(bDis, &QPushButton::clicked, &d, [&] { run(TR("Rozłączanie"), [](auto p, auto done) { Model::get().disconnectDev(p, done); }); });
    QObject::connect(bDel, &QPushButton::clicked, &d, [&] {
        QString n = Model::get().devs.value(cur()).name();
        if (QMessageBox::question(&d, TR("Urządzenia Bluetooth"), QString(TR("Usunąć urządzenie „%1”? Trzeba będzie sparować je ponownie.")).arg(n)) != QMessageBox::Yes) return;
        run(TR("Usuwanie"), [](auto p, auto done) { Model::get().remove(p, done); });
    });
    QObject::connect(t, &QTreeWidget::itemActivated, &d, [&] { if (bCon->isEnabled()) bCon->click(); else if (bPair->isEnabled()) bPair->click(); });
    fill();
    if (scan && m.present) { if (!m.powered()) m.set(m.adapter, AD, "Powered", true); QTimer::singleShot(300, &d, [&] { bScan->setChecked(true); }); }
    d.exec();
    if (bScan->isChecked()) sys().call(QDBusMessage::createMethodCall(B, m.adapter, AD, "StopDiscovery"), QDBus::Block, 2000);
}
// dla panelu bocznego: -1 brak adaptera, 0 wyłączony, 1 włączony; what = nazwy połączonych urządzeń
int btState(QString *what) {
    auto &m = Model::get(); if (!m.present) return -1; if (what) { QStringList l; for (auto &d : m.list(false)) if (d.connected()) l << d.name(); *what = l.join(", "); }
    return m.powered();
}
void btPower(bool on) { auto &m = Model::get(); if (m.present) m.set(m.adapter, AD, "Powered", on); }
QList<BtDevice> btDevices() { QList<BtDevice> r; for (auto &d : Model::get().list(false)) r << BtDevice{d.path, d.name(), kind(d.icon()), devIcon(d.icon()), d.connected(), d.battery}; return r; }
void btConnect(const QString &path, bool on, std::function<void(QString)> done) { if (on) Model::get().connectDev(path, done); else Model::get().disconnectDev(path, done); }
bool btVisible(int set) { auto &m = Model::get(); if (set >= 0 && m.present) m.set(m.adapter, AD, "Discoverable", bool(set)); return m.ad.value("Discoverable").toBool(); }
void btWatch(QObject *ctx, std::function<void()> f) { QObject::connect(&Model::get(), &Model::changed, ctx, f); }

#include "bluetooth.moc"
