// Lista otwartych okien – protokół wlr-foreign-toplevel-management (odpowiednik EnumWindows).
#pragma once
#include "ros.h"
#include <QtWaylandClient/QWaylandClientExtension>
#include <QtGui/qguiapplication_platform.h>
#include "qwayland-wlr-foreign-toplevel-management-unstable-v1.h"

class Toplevel : public QObject, public QtWayland::zwlr_foreign_toplevel_handle_v1 {
    Q_OBJECT
public:
    explicit Toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *h) : QtWayland::zwlr_foreign_toplevel_handle_v1(h) {}
    ~Toplevel() override { destroy(); }
    QString title, appId; bool active = false, minimized = false, maximized = false, full = false, child = false, ready = false;
    QSet<struct ::wl_output *> outs;   // ekrany, na których widać okno
    QIcon icon() const;
    void raise() {
        if (minimized) unset_minimized();
        if (auto a = qApp->nativeInterface<QNativeInterface::QWaylandApplication>()) activate(a->lastInputSeat() ? a->lastInputSeat() : a->seat());
    }
Q_SIGNALS: void changed(); void gone(Toplevel *);
protected:
    void zwlr_foreign_toplevel_handle_v1_title(const QString &t) override { title = t; }
    void zwlr_foreign_toplevel_handle_v1_app_id(const QString &t) override { appId = t; }
    void zwlr_foreign_toplevel_handle_v1_parent(struct ::zwlr_foreign_toplevel_handle_v1 *p) override { child = p; }
    void zwlr_foreign_toplevel_handle_v1_output_enter(struct ::wl_output *o) override { outs << o; }
    void zwlr_foreign_toplevel_handle_v1_output_leave(struct ::wl_output *o) override { outs.remove(o); }
    void zwlr_foreign_toplevel_handle_v1_state(wl_array *s) override {
        active = minimized = maximized = full = false;
        auto d = static_cast<uint32_t *>(s->data);
        for (size_t i = 0; i < s->size / 4; i++) { if (d[i] == state_activated) active = true; if (d[i] == state_minimized) minimized = true; if (d[i] == state_maximized) maximized = true; if (d[i] == 3) full = true; }   // 3: pełny ekran
    }
    void zwlr_foreign_toplevel_handle_v1_done() override { ready = true; Q_EMIT changed(); }
    void zwlr_foreign_toplevel_handle_v1_closed() override { Q_EMIT gone(this); }
};
class Toplevels : public QWaylandClientExtensionTemplate<Toplevels>, public QtWayland::zwlr_foreign_toplevel_manager_v1 {
    Q_OBJECT
public:
    static inline Toplevels *first = nullptr;   // lista paska zadań
    Toplevels() : QWaylandClientExtensionTemplate(3) { initialize(); if (!first) first = this; }
    ~Toplevels() override { if (first == this) first = nullptr; }
    QList<Toplevel *> list;
Q_SIGNALS: void changed();
protected:
    void zwlr_foreign_toplevel_manager_v1_toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *h) override {
        auto t = new Toplevel(h); list << t;
        connect(t, &Toplevel::changed, this, &Toplevels::changed);
        connect(t, &Toplevel::gone, this, [this](Toplevel *x) { list.removeAll(x); Q_EMIT changed(); x->deleteLater(); });
    }
};
bool flip3d(bool back, std::function<QList<Toplevel *>()> source, QWidget *desktop);   // Alt+Tab z Aero; false = użyj zwykłego
struct AppEntry { QString name, exec, icon, category, file; bool terminal = false; };
QList<AppEntry> &appEntries(bool reload = false);
QIcon entryIcon(const QString &icon);
void runEntry(const AppEntry &e);
QString entryIdForApp(const QString &appId);   // app_id okna → nazwa pliku .desktop
// flip3d.cpp: obrazy okien z labwc z łatką AtomDE; odpowiedzi idą do ostatnio ustawionego odbiorcy
void thumbSink(std::function<void(uint32_t, QImage)> f); bool thumbAsk(Toplevel *t, uint32_t serial, QSize max);
// desks.cpp: pulpity wirtualne
void startDesks(std::function<QPixmap()> wall, std::function<void()> changed); void desksCommand(const QByteArray &c); bool onDesk(Toplevel *t); void deskCorner(); void deskDrag(bool on);
bool isDocked(const Toplevel *t);             // okno pod panelem bocznym: widać je na każdym pulpicie
QRegion barRegion(QScreen *s);                // miejsce paska zadań na ekranie
bool taskbarYield(QScreen *s, int px);        // ustąp miejsca z prawej programowi w panelu bocznym; 0: cały pasek; true: pasek stoi z prawej i sam rezerwuje to miejsce
// autostart.cpp: programy uruchamiane po zalogowaniu
struct StartupItem { QString id, name, exec, icon; bool terminal = false, on = true, own = false; int delay = 0; };
QList<StartupItem> startupItems();
bool runStartup(const StartupItem &i);
bool startsUp(const AppEntry &e);
void setStartsUp(const AppEntry &e, bool on);
void startAutostart();
void startupDialog();
