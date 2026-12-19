// Ikony programów w zasobniku (obszar powiadomień) przez StatusNotifierItem (Discord, Telegram, nm-applet, Steam…).
// Powłoka jest obserwatorem (org.kde.StatusNotifierWatcher) i hostem; jeśli obserwator już działa, tylko się do niego podłącza.
// Menu programów idą przez com.canonical.dbusmenu i są zwykłymi QMenu w stylu ReactOS.
#include "ros.h"
#include <QtDBus>
#include <QTextDocumentFragment>
using namespace ros;

namespace {
const QString kWatcher = "org.kde.StatusNotifierWatcher", kItem = "org.kde.StatusNotifierItem";

class Watcher : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ items)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocol)
public:
    QStringList list; QDBusServiceWatcher sw{QString(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration};
    Watcher() { connect(&sw, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &s) {
        for (auto &i : QStringList(list)) if (i.section('/', 0, 0) == s) { list.removeAll(i); emit StatusNotifierItemUnregistered(i); } sw.removeWatchedService(s); }); }
    QStringList items() const { return list; }
    bool hostRegistered() const { return true; }
    int protocol() const { return 0; }
public slots:
    void RegisterStatusNotifierItem(const QString &s, const QDBusMessage &m) {
        // „usługa”, „usługa/ścieżka” albo sama ścieżka (wtedy usługą jest nadawca)
        QString id = s.startsWith('/') ? m.service() + s : s.contains('/') ? s : s + "/StatusNotifierItem";
        if (list.contains(id)) return;
        list << id; sw.addWatchedService(id.section('/', 0, 0)); emit StatusNotifierItemRegistered(id);
    }
    void RegisterStatusNotifierHost(const QString &) {}
signals:
    void StatusNotifierItemRegistered(const QString &);
    void StatusNotifierItemUnregistered(const QString &);
    void StatusNotifierHostRegistered();
    void StatusNotifierHostUnregistered();
};

QIcon fromPixmaps(const QVariant &v) {   // a(iiay): ARGB w kolejności sieciowej
    QIcon ic; if (!v.canConvert<QDBusArgument>()) return ic;
    const QDBusArgument a = v.value<QDBusArgument>(); a.beginArray();
    while (!a.atEnd()) {
        int w = 0, h = 0; QByteArray d; a.beginStructure(); a >> w >> h >> d; a.endStructure();
        if (w <= 0 || h <= 0 || d.size() < w * h * 4) continue;
        QImage img(w, h, QImage::Format_ARGB32); const uchar *p = reinterpret_cast<const uchar *>(d.constData());
        for (int y = 0; y < h; y++) { auto line = reinterpret_cast<QRgb *>(img.scanLine(y)); for (int x = 0; x < w; x++, p += 4) line[x] = qRgba(p[1], p[2], p[3], p[0]); }
        ic.addPixmap(QPixmap::fromImage(img));
    }
    a.endArray(); return ic;
}
QIcon fromName(const QString &name, const QString &themePath) {
    if (name.isEmpty()) return {};
    if (name.startsWith('/') && QFile::exists(name)) return QIcon(name);
    if (!themePath.isEmpty()) {
        QDirIterator it(themePath, {name + ".png", name + ".svg", name + ".xpm"}, QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) return QIcon(it.next());
    }
    QIcon i = QIcon::fromTheme(name); if (!i.isNull()) return i;
    for (auto base : {"/usr/share/pixmaps/", "/usr/share/icons/hicolor/48x48/apps/", "/usr/share/icons/hicolor/scalable/apps/"})
        for (auto ext : {".png", ".svg", ".xpm"}) if (QFile::exists(base + name + ext)) return QIcon(base + name + ext);
    return {};
}

// ------------------------------------------------------------------ dbusmenu
struct Node { int id = 0; QVariantMap p; QList<Node> kids; };
Node readNode(const QDBusArgument &a) {
    Node n; a.beginStructure(); a >> n.id >> n.p; a.beginArray();
    while (!a.atEnd()) { QDBusVariant v; a >> v; n.kids << readNode(v.variant().value<QDBusArgument>()); }
    a.endArray(); a.endStructure(); return n;
}
void buildMenu(QMenu *m, const Node &n, const QString &svc, const QString &path) {
    for (auto &k : n.kids) {
        if (k.p.value("visible", true).toBool() == false) continue;
        if (k.p.value("type").toString() == "separator") { m->addSeparator(); continue; }
        QString label = k.p.value("label").toString(); label.replace("&", "&&"); label.replace(QRegularExpression("_(?!_)"), "&"); label.replace("__", "_");
        QIcon ic; QByteArray data = k.p.value("icon-data").toByteArray(); if (!data.isEmpty()) { QPixmap px; px.loadFromData(data); ic = QIcon(px); } else ic = QIcon::fromTheme(k.p.value("icon-name").toString());
        if (!k.kids.isEmpty() || k.p.value("children-display").toString() == "submenu") {
            auto sub = m->addMenu(ic, label); sub->setEnabled(k.p.value("enabled", true).toBool()); buildMenu(sub, k, svc, path); continue;
        }
        auto act = m->addAction(ic, label); act->setEnabled(k.p.value("enabled", true).toBool());
        QString tt = k.p.value("toggle-type").toString(); if (!tt.isEmpty()) { act->setCheckable(true); act->setChecked(k.p.value("toggle-state").toInt() == 1); }
        int id = k.id;
        QObject::connect(act, &QAction::triggered, [svc, path, id] {
            QDBusInterface(svc, path, "com.canonical.dbusmenu").asyncCall("Event", id, QString("clicked"), QVariant::fromValue(QDBusVariant(0)), uint(QDateTime::currentSecsSinceEpoch()));
        });
    }
}

class Item : public QToolButton {
    Q_OBJECT
public:
    QString svc, path, menuPath; bool itemIsMenu = false; std::function<void(QMenu *, QWidget *)> popupAt; std::function<void()> changed;
    Item(QWidget *p, const QString &id) : QToolButton(p), svc(id.section('/', 0, 0)), path("/" + id.section('/', 1)) {
        setProperty("flatImage", true); setIconSize({16, 16}); setFixedSize(20, 22); setAutoRaise(true); hide();
        auto bus = QDBusConnection::sessionBus();
        for (auto s : {"NewIcon", "NewAttentionIcon", "NewOverlayIcon", "NewToolTip", "NewTitle", "NewStatus", "NewMenu"}) bus.connect(svc, path, kItem, s, this, SLOT(refresh()));
        refresh();
    }
public slots:
    void refresh() {
        auto call = QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(svc, path, "org.freedesktop.DBus.Properties", "GetAll") << kItem);
        auto w = new QDBusPendingCallWatcher(call, this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
            w->deleteLater(); QDBusPendingReply<QVariantMap> r = *w; if (r.isError()) return; QVariantMap p = r.value();
            QString st = p.value("Status").toString(); bool att = st == "NeedsAttention"; QString tp = p.value("IconThemePath").toString();
            QIcon ic = att ? fromName(p.value("AttentionIconName").toString(), tp) : QIcon(); if (ic.isNull() && att) ic = fromPixmaps(p.value("AttentionIconPixmap"));
            if (ic.isNull()) ic = fromName(p.value("IconName").toString(), tp); if (ic.isNull()) ic = fromPixmaps(p.value("IconPixmap"));
            if (ic.isNull()) ic = ros::icon("shell3");
            setIcon(ic);
            QString tip = p.value("Title").toString();
            if (p.value("ToolTip").canConvert<QDBusArgument>()) {   // (sa(iiay)ss): ikona, obrazki, tytuł, opis
                const QDBusArgument a = p.value("ToolTip").value<QDBusArgument>(); QString in, title, text; a.beginStructure(); a >> in;
                a.beginArray(); while (!a.atEnd()) { int x, y; QByteArray d; a.beginStructure(); a >> x >> y >> d; a.endStructure(); } a.endArray(); a >> title >> text; a.endStructure();
                if (!title.isEmpty()) tip = title; if (!text.isEmpty()) tip += "\n" + QTextDocumentFragment::fromHtml(text).toPlainText();
            }
            setToolTip(tip.isEmpty() ? p.value("Id").toString() : tip);
            menuPath = p.value("Menu").value<QDBusObjectPath>().path(); itemIsMenu = p.value("ItemIsMenu").toBool();
            bool vis = st != "Passive"; if (vis != isVisible()) { setVisible(vis); if (changed) changed(); }
        });
    }
public:
    void showMenu() {
        if (menuPath.isEmpty() || menuPath == "/") { QDBusInterface(svc, path, kItem).asyncCall("ContextMenu", 0, 0); return; }
        QDBusInterface dm(svc, menuPath, "com.canonical.dbusmenu"); dm.call("AboutToShow", 0);
        QDBusMessage r = dm.call("GetLayout", 0, -1, QStringList()); if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 2) return;
        Node root = readNode(r.arguments()[1].value<QDBusArgument>()); if (root.kids.isEmpty()) return;
        auto m = new QMenu(this); buildMenu(m, root, svc, menuPath); popupAt(m, this);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        QToolButton::mouseReleaseEvent(e); if (!rect().contains(e->position().toPoint())) return;
        if (e->button() == Qt::RightButton || (e->button() == Qt::LeftButton && itemIsMenu)) showMenu();
        else if (e->button() == Qt::LeftButton) {   // programy bez Activate (np. tylko z menu) zwracają błąd: wtedy menu
            auto call = QDBusInterface(svc, path, kItem).asyncCall("Activate", 0, 0); auto w = new QDBusPendingCallWatcher(call, this);
            connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] { w->deleteLater(); if (w->isError()) showMenu(); });
        } else if (e->button() == Qt::MiddleButton) QDBusInterface(svc, path, kItem).asyncCall("SecondaryActivate", 0, 0);
    }
    void wheelEvent(QWheelEvent *e) override { QDBusInterface(svc, path, kItem).asyncCall("Scroll", e->angleDelta().y() / 120, QString("vertical")); }
};

class Host : public QObject {
    Q_OBJECT
public:
    QWidget *tray; QHBoxLayout *lay; std::function<void(QMenu *, QWidget *)> popupAt; std::function<void()> changed; QHash<QString, Item *> items; Watcher *own = nullptr;
    Host(QWidget *t, QHBoxLayout *l) : QObject(t), tray(t), lay(l) {}
    void start() {
        auto bus = QDBusConnection::sessionBus(); if (!bus.isConnected()) return;
        if (bus.registerService(kWatcher)) { own = new Watcher; own->setParent(this); bus.registerObject("/StatusNotifierWatcher", own, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals | QDBusConnection::ExportAllProperties); }
        QString host = QString("org.kde.StatusNotifierHost-%1").arg(QCoreApplication::applicationPid()); bus.registerService(host);
        bus.connect(kWatcher, "/StatusNotifierWatcher", kWatcher, "StatusNotifierItemRegistered", this, SLOT(add(QString)));
        bus.connect(kWatcher, "/StatusNotifierWatcher", kWatcher, "StatusNotifierItemUnregistered", this, SLOT(remove(QString)));
        QDBusInterface w(kWatcher, "/StatusNotifierWatcher", kWatcher); w.call("RegisterStatusNotifierHost", host);
        for (auto &i : w.property("RegisteredStatusNotifierItems").toStringList()) add(i);
    }
public slots:
    void add(const QString &id) {
        if (items.contains(id)) return;
        auto it = new Item(tray, id); it->popupAt = popupAt; it->changed = changed; items[id] = it;
        lay->insertWidget(int(items.size()) - 1, it);   // przed ikonami systemowymi, w kolejności zgłoszeń
    }
    void remove(const QString &id) { if (auto it = items.take(id)) { it->deleteLater(); QTimer::singleShot(0, this, [this] { if (changed) changed(); }); } }
};
}

void startTray(QWidget *tray, QHBoxLayout *layout, std::function<void(QMenu *, QWidget *)> popupAt, std::function<void()> changed) {
    auto h = new Host(tray, layout); h->popupAt = popupAt; h->changed = changed; h->start();
}
#include "sni.moc"
