// Powiadomienia jak chmurki (balloon tips) z zasobnika ReactOS/Windows XP: powłoka jest serwerem
// org.freedesktop.Notifications, a każde powiadomienie pokazuje się w żółtym dymku nad paskiem zadań,
// z ogonkiem wskazującym ikonę programu w zasobniku. Chmurki idą po kolei (jak w explorer.exe),
// pilne (critical) wiszą do zamknięcia; kliknięcie chmurki wywołuje akcję „default”.
#include "ros.h"
#include <LayerShellQt/Window>
#include <QtDBus>
#include <QTextDocumentFragment>
using namespace ros;

namespace {
struct Note { uint id = 0; QString app, icon, summary, body; QStringList actions; int timeout = -1; bool critical = false; QImage image; };

QImage imageData(const QVariant &v) {   // hint image-data: (iiibiiay)
    if (!v.canConvert<QDBusArgument>()) return {};
    const QDBusArgument a = v.value<QDBusArgument>(); int w, h, stride, bps, ch; bool alpha; QByteArray d;
    a.beginStructure(); a >> w >> h >> stride >> alpha >> bps >> ch >> d; a.endStructure();
    if (w <= 0 || h <= 0 || bps != 8 || d.size() < stride * h || (ch != 3 && ch != 4)) return {};
    return QImage(reinterpret_cast<const uchar *>(d.constData()), w, h, stride, ch == 4 ? QImage::Format_RGBA8888 : QImage::Format_RGB888).copy();
}

class Balloon : public QWidget {
public:
    std::function<void(bool)> closed;   // true: kliknięto treść
    std::function<void(const QString &)> action;
    static constexpr int T = 16, R = 7;  // wysokość ogonka, promień zaokrąglenia
    int side = 0;                        // pasek zadań: 0 na dole (ogonek w dół), 1 na górze (w górę), 2 i 3 z boku (bez ogonka)
    int tipX = 0;                        // x ogonka w oknie
    QLabel *title = new QLabel(this), *text = new QLabel(this), *ic = new QLabel(this); QToolButton *x = new QToolButton(this);
    QVBoxLayout *lay = nullptr; QHBoxLayout *acts = new QHBoxLayout;
    Balloon() {
        setAttribute(Qt::WA_TranslucentBackground); setWindowTitle(TR("Powiadomienie")); setCursor(Qt::PointingHandCursor);
        auto v = new QVBoxLayout(this); lay = v; v->setContentsMargins(10, 8, 8, 10 + T); v->setSpacing(4);
        auto top = new QHBoxLayout; top->setSpacing(6); v->addLayout(top);
        ic->setFixedSize(16, 16); top->addWidget(ic, 0, Qt::AlignTop);
        QFont b = font(); b.setBold(true); title->setFont(b); title->setWordWrap(true); top->addWidget(title);
        x->setFixedSize(16, 14); x->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton)); x->setIconSize({10, 10}); x->setToolTip(TR("Zamknij")); x->setAutoRaise(true); x->setCursor(Qt::ArrowCursor);
        connect(x, &QToolButton::clicked, this, [this] { if (closed) closed(false); });
        top->addStretch(); top->addWidget(x, 0, Qt::AlignTop);
        text->setWordWrap(true); text->setTextFormat(Qt::PlainText); v->addWidget(text);
        acts->addStretch(); v->addLayout(acts);
        for (auto l : {title, text}) { QPalette p = l->palette(); p.setColor(QPalette::WindowText, palette().color(QPalette::ToolTipText)); l->setPalette(p); }
    }
    void set(const Note &n) {
        side = taskbarPos(); lay->setContentsMargins(10, 8 + (side == 1 ? T : 0), 8, 10 + (side == 0 ? T : 0));
        QIcon i = n.icon.isEmpty() ? QIcon() : n.icon.startsWith("file://") ? QIcon(QUrl(n.icon).toLocalFile()) : entryIcon(n.icon);
        if (i.isNull() && !n.image.isNull()) i = QIcon(QPixmap::fromImage(n.image));
        if (i.isNull()) i = style()->standardIcon(n.critical ? QStyle::SP_MessageBoxWarning : QStyle::SP_MessageBoxInformation);
        ic->setPixmap(i.pixmap(16, 16));
        // krótkie teksty w jednej linii, dłuższe zawijane do ~320 px (jak chmurki XP)
        auto fit = [](QLabel *l, const QString &s, int max) { l->setText(s); int w = l->fontMetrics().horizontalAdvance(s.section('\n', 0, 0)); l->setWordWrap(w > max || s.contains('\n')); l->setFixedWidth(qMin(w + 2, max)); };
        QString t = n.summary.isEmpty() ? n.app : n.summary;
        fit(title, t, 300); text->setVisible(!n.body.isEmpty()); fit(text, n.body, 322);
        if (text->isVisible()) { int w = qMax(title->width() + 44, text->width()); text->setFixedWidth(w); title->setFixedWidth(w - 44); }
        title->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        for (auto l : {title, text}) if (l->wordWrap()) l->setFixedHeight(l->heightForWidth(l->width()));
        else l->setFixedHeight(l->sizeHint().height());
        while (acts->count() > 1) { auto it = acts->takeAt(1); delete it->widget(); delete it; }
        for (int k = 0; k + 1 < n.actions.size(); k += 2) {
            if (n.actions[k] == "default") continue;
            auto b = new QPushButton(n.actions[k + 1]); QString key = n.actions[k]; b->setCursor(Qt::ArrowCursor);
            connect(b, &QPushButton::clicked, this, [this, key] { if (action) action(key); });
            acts->addWidget(b);
        }
        adjustSize();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        if (side == 1) { p.translate(0, height()); p.scale(1, -1); }
        QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5 - (side < 2 ? T : 0));
        // dymek z ogonkiem w dół (jak NIIF_* w XP: ogonek przy prawej stronie chmurki, do ikony)
        QPainterPath path; path.addRoundedRect(r, R, R);
        int tx = qBound(R + 18, tipX, width() - R - 4);
        QPainterPath tail; tail.moveTo(tx - 18, r.bottom() - 1); tail.lineTo(tx, r.bottom() + T); tail.lineTo(tx - 4, r.bottom() - 1); tail.closeSubpath();
        if (side < 2) path = path.united(tail);
        p.setPen(palette().color(QPalette::ToolTipText)); p.setBrush(palette().color(QPalette::ToolTipBase)); p.drawPath(path);
    }
    void mouseReleaseEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton && closed) closed(true); }
};

std::function<void()> historyChanged; QList<NoteInfo> history;   // ostatnie powiadomienia dla dzwonka na pasku (tylko w pamięci)
class Server; Server *server = nullptr;
class Server : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    std::function<int(const QString &)> anchorX;   // x ekranu ikony programu w zasobniku
    std::function<int()> bottom;                   // wysokość paska (odstęp od dołu ekranu)
    QList<Note> queue; Note cur; uint next = 1; Balloon *b = nullptr; QTimer timer;
    Server() {
        timer.setSingleShot(true); connect(&timer, &QTimer::timeout, this, [this] { finish(1); });
    }
    void ensure() {
        if (b) return;
        b = new Balloon; b->winId();
        auto l = LayerShellQt::Window::get(b->windowHandle()); l->setLayer(LayerShellQt::Window::LayerTop); l->setScope("notification");
        l->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorRight));
        l->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone); l->setExclusiveZone(-1);
        b->closed = [this](bool clicked) {
            if (clicked && hasDefault(cur)) emit ActionInvoked(cur.id, "default");
            finish(2);
        };
        b->action = [this](const QString &k) { emit ActionInvoked(cur.id, k); finish(2); };
        // najechanie myszą zatrzymuje odliczanie (jak w XP)
        b->installEventFilter(this);
    }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (o == b && e->type() == QEvent::Enter) timer.stop();
        if (o == b && e->type() == QEvent::Leave && cur.id && !cur.critical && cur.timeout != 0) timer.start(4000);
        return false;
    }
    static bool hasDefault(const Note &n) { for (int k = 0; k < n.actions.size(); k += 2) if (n.actions[k] == "default") return true; return false; }
    void show(const Note &n) {
        ensure(); cur = n; b->set(n);
        QScreen *s = QGuiApplication::primaryScreen(); int sw = s ? s->geometry().width() : 1920;
        int ax = anchorX ? anchorX(n.app) : sw - 60;   // środek ikony
        int w = b->width(); int right = qBound(0, sw - ax - 24, sw - w);   // ogonek ~24 px od prawej krawędzi chmurki
        b->tipX = w - (sw - right - ax);
        auto l = LayerShellQt::Window::get(b->windowHandle()); using L = LayerShellQt::Window; int th = bottom ? bottom() : 30, sd = b->side;
        l->setAnchors(L::Anchors(sd == 1 ? L::AnchorTop | L::AnchorRight : sd == 2 ? L::AnchorBottom | L::AnchorLeft : L::AnchorBottom | L::AnchorRight));
        l->setMargins(sd == 1 ? QMargins(0, th - 4, right, 0) : sd == 2 ? QMargins(th + 4, 0, 0, 8) : sd == 3 ? QMargins(0, 0, th + 4, 8) : QMargins(0, 0, right, th - 4));
        b->hide(); b->show(); b->update();
        int ms = n.critical || n.timeout == 0 ? 0 : n.timeout > 0 ? qBound(3000, n.timeout, 60000) : 10000;
        if (ms) timer.start(ms); else timer.stop();
    }
    void finish(uint reason) {
        timer.stop(); if (!cur.id) return;
        uint id = cur.id; cur = {}; if (b) b->hide();
        emit NotificationClosed(id, reason);
        if (!queue.isEmpty()) QTimer::singleShot(250, this, [this] { if (!cur.id && !queue.isEmpty()) show(queue.takeFirst()); });
    }
public slots:
    QStringList GetCapabilities() { return {"body", "body-markup", "actions", "icon-static", "persistence"}; }
    QString GetServerInformation(QString &vendor, QString &version, QString &spec) { vendor = "AtomDE"; version = "1.0"; spec = "1.2"; return "AtomDE"; }
    uint Notify(const QString &app, uint replaces, const QString &icon, const QString &summary, const QString &body, const QStringList &actions, const QVariantMap &hints, int timeout) {
        Note n; n.app = app; n.icon = icon; n.summary = summary; n.actions = actions; n.timeout = timeout;
        n.body = body.contains('<') || body.contains('&') ? QTextDocumentFragment::fromHtml(QString(body).replace("\n", "<br>")).toPlainText() : body;
        n.critical = hints.value("urgency").toInt() == 2;
        if (n.icon.isEmpty()) n.icon = hints.value("image-path", hints.value("image_path")).toString();
        for (auto k : {"image-data", "image_data", "icon_data"}) if (hints.contains(k)) { n.image = imageData(hints.value(k)); break; }
        if (n.icon.isEmpty() && n.image.isNull()) n.icon = hints.value("desktop-entry").toString();
        if (replaces && cur.id == replaces) { n.id = replaces; show(n); return n.id; }
        for (auto &q : queue) if (replaces && q.id == replaces) { n.id = replaces; q = n; return n.id; }
        n.id = next++; if (!next) next = 1;
        { QIcon i = n.icon.isEmpty() ? QIcon() : n.icon.startsWith("file://") ? QIcon(QUrl(n.icon).toLocalFile()) : entryIcon(n.icon); if (i.isNull() && !n.image.isNull()) i = QIcon(QPixmap::fromImage(n.image)); history.prepend({n.id, i, n.summary.isEmpty() ? n.app : n.summary, n.body}); while (history.size() > 10) history.removeLast(); }
        if (historyChanged) historyChanged();
        if ((liber::bar() >= 0 || cfg().value("sidepanel/enabled", true).toBool()) && !n.critical && cfg().value("notify/dnd", false).toBool()) { uint id = n.id; QTimer::singleShot(0, this, [this, id] { emit NotificationClosed(id, 1); }); return id; }   // „Nie przeszkadzać”: bez chmurki, zostaje pod dzwonkiem
        if (!cur.id) show(n); else if (n.critical) { queue.prepend(cur); timer.stop(); show(n); } else queue << n;
        return n.id;
    }
    void CloseNotification(uint id) {
        if (cur.id == id) { finish(3); return; }
        for (int k = 0; k < queue.size(); k++) if (queue[k].id == id) { queue.removeAt(k); emit NotificationClosed(id, 3); return; }
    }
signals:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &key);
};
}

void startNotifications(std::function<int(const QString &)> anchorX, std::function<int()> bottom) {
    auto bus = QDBusConnection::sessionBus(); if (!bus.isConnected()) return;
    auto s = new Server; s->setParent(qApp); server = s; s->anchorX = anchorX; s->bottom = bottom;
    if (!bus.registerObject("/org/freedesktop/Notifications", s, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)) return;
    // inny serwer powiadomień (mako, dunst…) ma pierwszeństwo, gdy już działa
    if (!bus.registerService("org.freedesktop.Notifications")) qWarning("rosway: serwer powiadomień już działa, chmurki wyłączone");
}

void notifyHide() { if (server) { auto q = server->queue; server->queue.clear(); server->finish(2); for (auto &n : q) emit server->NotificationClosed(n.id, 2); } }   // otwarto listę albo włączono „Nie przeszkadzać”: także czekające chmurki
void notifyWatch(std::function<void()> f) { historyChanged = f; }   // panel boczny odświeża swoją listę
QList<NoteInfo> notifyHistory() { return history; }
void notifyForget(uint id) { if (!id) history.clear(); else history.removeIf([id](auto &n) { return n.id == id; }); if (historyChanged) historyChanged(); }
// powiadomienie od samej powłoki (np. Bluetooth)
void notify(const QString &app, const QString &icon, const QString &summary, const QString &body) {
    QDBusInterface n("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications");
    n.asyncCall("Notify", app, 0u, icon, summary, body, QStringList(), QVariantMap(), -1);
}
// powiadomienie powłoki z przyciskami: f(klucz) po kliknięciu („default”: klik w chmurkę)
void notifyAct(const QString &app, const QString &icon, const QString &summary, const QString &body, const QStringList &actions, std::function<void(QString)> f) {
    if (!server) { notify(app, icon, summary, body); return; }
    static QHash<uint, std::function<void(QString)>> cbs;
    static bool wired = [] {
        QObject::connect(server, &Server::ActionInvoked, server, [](uint id, const QString &k) { if (auto f = cbs.take(id)) f(k); });
        QObject::connect(server, &Server::NotificationClosed, server, [](uint id, uint) { QTimer::singleShot(0, [id] { cbs.remove(id); }); });   // po ActionInvoked
        return true;
    }();
    Q_UNUSED(wired);
    uint id = server->Notify(app, 0, icon, summary, body, actions, {}, 20000); cbs[id] = f;
}
#include "notify.moc"
