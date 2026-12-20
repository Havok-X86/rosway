// Vulkan: animowane tapety i efekty (animacje, Flip 3D) są dostępne tylko z kartą graficzną, która go obsługuje.
// Sterowniki ładuje osobny, krótki proces „rosway vulkan-test”, żeby ich biblioteki ani błędy nie trafiały do powłoki; wynik zostaje w katalogu sesji.
#include "ros.h"
#include <dlfcn.h>
using namespace ros;

namespace {
enum { Ok = 0, NoLibrary = 10, NoDevice = 11, OnlyCpu = 12 };
QString resultFile() { const QString d = qEnvironmentVariable("XDG_RUNTIME_DIR"); return d.isEmpty() ? QString() : d + "/rosway-vulkan"; }
int measure() {
    QProcess q; q.start(QCoreApplication::applicationFilePath(), {"vulkan-test"}); if (!q.waitForFinished(10000)) { q.kill(); q.waitForFinished(1000); return -1; }
    const int c = q.exitStatus() == QProcess::NormalExit ? q.exitCode() : int(NoDevice);   // sterownik, który się wywraca, też się nie nadaje
    if (QSaveFile f(resultFile()); !resultFile().isEmpty() && f.open(QIODevice::WriteOnly)) { f.write(QByteArray::number(c)); f.commit(); } return c;
}
int result(bool fresh = false) {
    static int r = -2; if (r != -2 && !fresh) return r;
    if (QFile f(resultFile()); !fresh && f.open(QIODevice::ReadOnly)) { bool ok; const int c = f.readAll().toInt(&ok); if (ok) return r = c; }
    return r = measure();
}

// Chmurka z ogonkiem (balloon tip z Windows XP) przy wyszarzonej opcji. Zwykły dymek Qt zostaje przy opcjach czynnych.
class Cloud : public QWidget {
    static constexpr int T = 14, R = 7; bool above = false; int tipX = 0; QLabel *title = new QLabel(this), *text = new QLabel(this), *ic = new QLabel(this); QVBoxLayout *v = new QVBoxLayout(this);
public:
    QPointer<QWidget> owner; QRect at;
    Cloud(QWidget *w, const QRect &r, const QString &why) : QWidget(w, Qt::ToolTip | Qt::FramelessWindowHint), owner(w), at(r) {
        setAttribute(Qt::WA_TranslucentBackground); setAttribute(Qt::WA_DeleteOnClose); setAttribute(Qt::WA_ShowWithoutActivating); setFocusPolicy(Qt::NoFocus); setPalette(QToolTip::palette()); setFont(QToolTip::font());
        auto h = new QHBoxLayout; h->setSpacing(6); ic->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxInformation).pixmap(16, 16)); ic->setFixedSize(16, 16); h->addWidget(ic); QFont b = font(); b.setBold(true); title->setFont(b); title->setText(TR("Opcja niedostępna")); h->addWidget(title, 1); v->addLayout(h); v->setSpacing(4);
        text->setFont(font()); text->setWordWrap(true); text->setText(why); text->setFixedWidth(270); text->setFixedHeight(text->heightForWidth(270)); v->addWidget(text);
        for (auto l : {title, text}) { QPalette p = palette(); p.setColor(QPalette::WindowText, QToolTip::palette().color(QPalette::ToolTipText)); l->setPalette(p); }
        // w oknie, jeśli się mieści (panel boczny stoi przy krawędzi ekranu); ogonek wskazuje opcję
        auto win = w->window(); const QPoint o = w->mapTo(win, r.topLeft()); const int H = text->height() + 60; above = o.y() + r.height() + H > win->height() && o.y() - H >= 0;
        v->setContentsMargins(10, 8 + (above ? 0 : T), 10, 10 + (above ? T : 0)); adjustSize();
        const int cx = o.x() + r.width() / 2, x = qMin(cx - 28, qMax(0, win->width() - width() - 4)); tipX = qBound(R + 20, cx - x, width() - R - 6);
        move(win->mapToGlobal(QPoint(x, above ? o.y() - height() + 2 : o.y() + r.height() - 2))); show(); qApp->installEventFilter(this);
    }
    bool eventFilter(QObject *o, QEvent *e) override {
        const auto t = e->type(); if (!owner || t == QEvent::MouseButtonPress || t == QEvent::KeyPress || t == QEvent::Wheel || (o == owner && (t == QEvent::Leave || t == QEvent::Hide))) close();
        else if (o == owner && t == QEvent::MouseMove && !at.contains(static_cast<QMouseEvent *>(e)->position().toPoint())) close();
        return false;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing); if (!above) { p.translate(0, height()); p.scale(1, -1); } const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5 - T); QPainterPath b, t; b.addRoundedRect(r, R, R);
        t.moveTo(tipX - 14, r.bottom() - 1); t.lineTo(tipX, r.bottom() + T); t.lineTo(tipX + 2, r.bottom() - 1); t.closeSubpath(); p.setPen(palette().color(QPalette::ToolTipText)); p.setBrush(palette().color(QPalette::ToolTipBase)); p.drawPath(b.united(t));
    }
};
struct Why : QObject {
    QString text; Why(QObject *o, const QString &t) : QObject(o), text(t) { o->installEventFilter(this); }
    static void show(QWidget *w, const QRect &r, const QString &t) { static QPointer<Cloud> c; if (c && c->owner == w && c->at == r) return; if (c) c->close(); c = new Cloud(w, r, t); }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() != QEvent::ToolTip) return false; auto w = static_cast<QWidget *>(o);
        if (auto v = qobject_cast<QAbstractItemView *>(w->parentWidget()); v && v->viewport() == w) {
            const auto i = v->indexAt(static_cast<QHelpEvent *>(e)->pos()); if (!i.isValid() || (i.flags() & Qt::ItemIsEnabled)) return false; const QString t = i.data(WhyRole).toString(); if (t.isEmpty()) return false; show(w, v->visualRect(i), t); return true;
        }
        if (w->isEnabled()) return false; show(w, w->rect(), text); return true;
    }
};
}

bool vulkan() { return result() == Ok; }
void vulkanRefresh() { result(true); }
QString vulkanWhy() {
    switch (result()) {
    case Ok: return {};
    case NoLibrary: return TR("Animowane tapety i efekty wymagają Vulkana, a w systemie nie ma jego biblioteki (pakiet libvulkan1). Po instalacji zaloguj się ponownie.");
    case OnlyCpu: return TR("Animowane tapety i efekty wymagają karty graficznej z obsługą Vulkana. Na tym komputerze Vulkan działa tylko programowo, na procesorze.");
    default: return TR("Animowane tapety i efekty wymagają karty graficznej z obsługą Vulkana. Ta karta go nie obsługuje albo brakuje jej sterownika (pakiet mesa-vulkan-drivers).");
    }
}
void needsVulkan(QWidget *w) { if (vulkan()) return; w->setEnabled(false); w->setAccessibleDescription(vulkanWhy()); explainDisabled(w, vulkanWhy()); }
void explainDisabled(QWidget *w, const QString &why) { if (auto v = qobject_cast<QAbstractItemView *>(w)) w = v->viewport(); new Why(w, why); }

// rosway vulkan-test: 0, gdy jest prawdziwa karta z Vulkanem (llvmpipe, czyli emulacja na procesorze, się nie liczy). Bez nagłówków Vulkana: potrzebny fragment ABI 1.0.
int vulkanTestMain() {
    setenv("VK_LOADER_LAYERS_DISABLE", "~implicit~", 1); void *l = dlopen("libvulkan.so.1", RTLD_NOW); if (!l) return NoLibrary;
    struct Info { int type = 1; const void *next = nullptr; uint32_t flags = 0; const void *app = nullptr; uint32_t layers = 0; const char *const *layer = nullptr; uint32_t exts = 0; const char *const *ext = nullptr; } info; typedef void *H;
    auto create = reinterpret_cast<int (*)(const Info *, const void *, H *)>(dlsym(l, "vkCreateInstance")); auto list = reinterpret_cast<int (*)(H, uint32_t *, H *)>(dlsym(l, "vkEnumeratePhysicalDevices")); auto props = reinterpret_cast<void (*)(H, void *)>(dlsym(l, "vkGetPhysicalDeviceProperties"));
    H in = nullptr; if (!create || !list || !props || create(&info, nullptr, &in) || !in) return NoDevice;
    uint32_t n = 0; if (list(in, &n, nullptr) < 0 || !n) return NoDevice; std::vector<H> d(n); if (list(in, &n, d.data()) < 0) return NoDevice;
    for (uint32_t i = 0; i < n; i++) { alignas(16) uint32_t p[1024] = {}; props(d[i], p); printf("%s: %s\n", p[4] == 4 ? "procesor" : "karta", reinterpret_cast<const char *>(p + 5)); if (p[4] != 4) { fflush(stdout); _exit(Ok); } }   // p[4]: deviceType, 4 = CPU
    fflush(stdout); _exit(n ? OnlyCpu : NoDevice);
}
