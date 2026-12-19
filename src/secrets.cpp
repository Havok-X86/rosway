#include "secrets.h"
#include "ros.h"
#include <QEventLoop>
#include <QTimer>
#include <QtDBus>
static const QString SVC = "org.freedesktop.secrets", ROOT = "/org/freedesktop/secrets", IF = "org.freedesktop.Secret.";
typedef QMap<QString, QString> Attrs;
struct Secret { QDBusObjectPath session; QByteArray param, value; QString type; };
Q_DECLARE_METATYPE(Secret)
QDBusArgument &operator<<(QDBusArgument &a, const Secret &s) { a.beginStructure(); a << s.session << s.param << s.value << s.type; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, Secret &s) { a.beginStructure(); a >> s.session >> s.param >> s.value >> s.type; a.endStructure(); return a; }

static QDBusMessage call(const QString &path, const QString &iface, const QString &m, const QVariantList &args) {
    static bool reg = [] { qDBusRegisterMetaType<Attrs>(); qDBusRegisterMetaType<Secret>(); return true; }(); Q_UNUSED(reg);
    auto msg = QDBusMessage::createMethodCall(SVC, path, IF + iface, m); msg.setArguments(args); return QDBusConnection::sessionBus().call(msg, QDBus::Block, 10000);
}
static Attrs attrs(const QString &uuid) { return {{"xdg:schema", "org.gnome.GVfs.Luks.Password"}, {"gvfs-luks-uuid", uuid}}; }
static QDBusObjectPath session() {   // „plain”: magistrala użytkownika jest lokalna i dostępna tylko dla niego
    static QDBusObjectPath s; if (s.path().isEmpty()) { auto r = call(ROOT, "Service", "OpenSession", {QString("plain"), QVariant::fromValue(QDBusVariant(QString()))}); if (r.type() == QDBusMessage::ReplyMessage) s = r.arguments().value(1).value<QDBusObjectPath>(); } return s;
}
class PromptWait : public QObject {
    Q_OBJECT
public:
    QEventLoop loop; bool ok = false;
    bool run(const QString &path) {
        QDBusConnection::sessionBus().connect(SVC, path, IF + "Prompt", "Completed", this, SLOT(completed(bool, QDBusVariant)));
        if (call(path, "Prompt", "Prompt", {QString()}).type() != QDBusMessage::ReplyMessage) return false;
        QTimer::singleShot(120000, &loop, &QEventLoop::quit); loop.exec(); return ok;
    }
public slots:
    void completed(bool dismissed, const QDBusVariant &) { ok = !dismissed; loop.quit(); }
};
static bool prompt(const QDBusMessage &r, int arg) { QString p = r.arguments().value(arg).value<QDBusObjectPath>().path(); return p.isEmpty() || p == "/" || PromptWait().run(p); }
static bool unlock(const QDBusObjectPath &o, bool ask) {
    auto r = call(ROOT, "Service", "Unlock", {QVariant::fromValue(QList<QDBusObjectPath>{o})}); if (r.type() != QDBusMessage::ReplyMessage) return false;
    if (!qdbus_cast<QList<QDBusObjectPath>>(r.arguments().value(0)).isEmpty()) return true;
    return ask && prompt(r, 1);
}
static QList<QDBusObjectPath> find(const QString &uuid, bool *locked = nullptr) {
    if (uuid.isEmpty()) return {};
    auto r = call(ROOT, "Service", "SearchItems", {QVariant::fromValue(attrs(uuid))}); if (r.type() != QDBusMessage::ReplyMessage) return {};
    auto l = qdbus_cast<QList<QDBusObjectPath>>(r.arguments().value(0)); if (locked) *locked = l.isEmpty(); return l.isEmpty() ? qdbus_cast<QList<QDBusObjectPath>>(r.arguments().value(1)) : l;
}
bool Secrets::available() { return !session().path().isEmpty(); }
bool Secrets::hasDiskPass(const QString &uuid) { return !find(uuid).isEmpty(); }
QString Secrets::diskPass(const QString &uuid, bool ask) {
    bool locked = false; auto l = find(uuid, &locked); if (l.isEmpty() || !available() || (locked && !unlock(l[0], ask))) return {};
    auto r = call(l[0].path(), "Item", "GetSecret", {QVariant::fromValue(session())}); if (r.type() != QDBusMessage::ReplyMessage) return {};
    return QString::fromUtf8(qdbus_cast<Secret>(r.arguments().value(0)).value);
}
bool Secrets::saveDiskPass(const QString &uuid, const QString &label, const QString &pass) {
    if (uuid.isEmpty() || !available()) return false;
    auto r = call(ROOT, "Service", "ReadAlias", {QString("default")}); auto col = r.arguments().value(0).value<QDBusObjectPath>();
    if (col.path().isEmpty() || col.path() == "/") {   // pierwszy zapis na tym koncie: pęk kluczy pyta o nowe hasło
        r = call(ROOT, "Service", "CreateCollection", {QVariantMap{{IF + "Collection.Label", "Login"}}, QString("default")}); if (r.type() != QDBusMessage::ReplyMessage || !prompt(r, 1)) return false;
        col = call(ROOT, "Service", "ReadAlias", {QString("default")}).arguments().value(0).value<QDBusObjectPath>(); if (col.path().isEmpty() || col.path() == "/") return false;
    }
    if (!unlock(col, true)) return false;
    QVariantMap props{{IF + "Item.Label", TR("Hasło dysku: ") + label}, {IF + "Item.Attributes", QVariant::fromValue(attrs(uuid))}};
    r = call(col.path(), "Collection", "CreateItem", {props, QVariant::fromValue(Secret{session(), {}, pass.toUtf8(), "text/plain"}), true});
    return r.type() == QDBusMessage::ReplyMessage && prompt(r, 1);
}
void Secrets::forgetDiskPass(const QString &uuid) { for (auto &i : find(uuid)) { auto r = call(i.path(), "Item", "Delete", {}); if (r.type() == QDBusMessage::ReplyMessage) prompt(r, 0); } }
#include "secrets.moc"
