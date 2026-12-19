// Zmiana motywu jak w Windows XP: ekran zastyga z okienkiem „Czekaj…”, pod spodem przerysowują się okna i pasek,
// a potem stary wygląd płynnie przechodzi w nowy. Osobny proces, więc działa też, gdy wołający właśnie zmienia styl.
#include "ros.h"
#include <LayerShellQt/Window>
#include <QPropertyAnimation>
#include <QThread>
using namespace ros;
QWidget *logonStatus(QWidget *parent, const QString &text);

class ThemeFade : public QWidget {
public:
    QPixmap shot, box; int alpha = 255;
    ThemeFade(QScreen *s, const QPixmap &p, const QPixmap &b) : shot(p), box(b) {
        using LW = LayerShellQt::Window; setAttribute(Qt::WA_TranslucentBackground); setWindowTitle(TR("Zmiana motywu")); setScreen(s); setGeometry(s->geometry()); setCursor(Qt::WaitCursor);
        winId(); windowHandle()->setScreen(s); auto l = LW::get(windowHandle()); l->setLayer(LW::LayerOverlay); l->setScope("theme-fade"); l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setCompositionMode(QPainter::CompositionMode_Source); p.fillRect(rect(), Qt::transparent); p.setCompositionMode(QPainter::CompositionMode_SourceOver); p.setOpacity(alpha / 255.0); p.drawPixmap(rect(), shot);
        if (!box.isNull()) { QSizeF z = box.deviceIndependentSize(); p.drawPixmap(QPointF(qRound((width() - z.width()) / 2), qRound((height() - z.height()) / 2)), box); }
    }
};
// proces „rosway themefade <znacznik>”: usuwa plik znacznika, gdy zastygły obraz jest już na ekranie
int themeFadeMain(const QStringList &a) {
    QPixmap box; { auto w = logonStatus(nullptr, TR("Zmienianie motywu pulpitu. Czekaj…")); w->ensurePolished(); box = w->grab(); delete w; }
    QList<ThemeFade *> l; QTemporaryDir dir(qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/rosway-fade-XXXXXX"); if (!dir.isValid()) return 1;
    for (auto s : QGuiApplication::screens()) {
        QString f = dir.filePath(s->name() + ".ppm"); QProcess g; g.start("grim", {"-t", "ppm", "-o", s->name(), f}); if (!g.waitForFinished(2500) || g.exitCode()) continue;
        QPixmap p(f); QFile::remove(f); if (!p.isNull()) l << new ThemeFade(s, p, s == QGuiApplication::primaryScreen() ? box : QPixmap());
    }
    if (l.isEmpty()) { if (!a.isEmpty()) QFile::remove(a[0]); return 1; }
    for (auto w : l) w->show();
    QTimer::singleShot(120, qApp, [a] { if (!a.isEmpty()) QFile::remove(a[0]); });
    QTimer::singleShot(1500, qApp, [l] {
        auto an = new QVariantAnimation(qApp); an->setStartValue(255); an->setEndValue(0); an->setDuration(450); an->setEasingCurve(QEasingCurve::InOutQuad);
        QObject::connect(an, &QVariantAnimation::valueChanged, qApp, [l](const QVariant &v) { for (auto w : l) { w->alpha = v.toInt(); w->update(); } }); QObject::connect(an, &QVariantAnimation::finished, qApp, [] { qApp->exit(0); }); an->start();
    });
    QTimer::singleShot(5000, qApp, [] { qApp->exit(0); });   // nigdy nie zostawiaj zasłoniętego ekranu
    return qApp->exec();
}
// przed zapisaniem nowego motywu; wraca, gdy obraz zastygł (najwyżej po 3 s)
void freezeForTheme() {
    if (!animationsOn() || !QGuiApplication::platformName().startsWith("wayland")) return;
    QTemporaryFile m(qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/rosway-fade-XXXXXX"); if (!m.open()) return; m.close();
    // niezależny proces: okno, które zmienia motyw, może się zaraz zamknąć
    if (!QProcess::startDetached("rosway", {"themefade", m.fileName()})) return;
    QElapsedTimer t; t.start(); while (t.elapsed() < 3000 && QFile::exists(m.fileName())) QThread::msleep(10);
}
