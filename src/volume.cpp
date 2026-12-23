// Klawisze głośności: zmiana przez wpctl i wskaźnik w prawym górnym kącie ekranu: pomysł z Nintendo Switch, wygląd przycisku panelu bocznego (sidepanel.cpp, Hint).
#include <LayerShellQt/Window>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QScreen>
#include <QTimer>
#include <QVariantAnimation>
#include "ros.h"
using LW = LayerShellQt::Window;
using namespace ros;
namespace {
const char *kSink = "@DEFAULT_AUDIO_SINK@";
QString script(int steps, bool toggle) {   // głośniej włącza też wyciszony dźwięk
    QString s; const QString k = kSink;
    if (toggle) s += "wpctl set-mute " + k + " toggle; ";
    if (steps > 0) s += "wpctl set-mute " + k + " 0; wpctl set-volume -l 1 " + k + QString(" %1%+; ").arg(steps * 5);
    if (steps < 0) s += "wpctl set-volume " + k + QString(" %1%-; ").arg(-steps * 5);
    return s;
}
int stepOf(const QByteArray &c) { return c == "volume-up" ? 1 : c == "volume-down" ? -1 : 0; }

// kolory panelu bocznego
bool flat() { return Theme::get().flat(); }
QColor back() { return Theme::get().palette().color(flat() ? QPalette::Window : QPalette::Highlight); }
QColor fore() { return Theme::get().palette().color(flat() ? QPalette::WindowText : QPalette::HighlightedText); }
QColor fill() { return Theme::get().palette().color(flat() ? QPalette::Highlight : QPalette::HighlightedText); }
QColor faint(int a) { QColor c = fore(); c.setAlpha(a); return c; }

struct Osd : QWidget {
    static constexpr int W = 280, H = 56; double vol = 0, seen = 0; bool mute = false, on = false; QVariantAnimation fade, move; QTimer hold;
    Osd(QScreen *s) {
        setAttribute(Qt::WA_TranslucentBackground); setWindowFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput); setFixedSize(W, H); winId(); windowHandle()->setScreen(s);
        auto l = LW::get(windowHandle()); l->setLayer(LW::LayerOverlay); l->setScope("volume"); l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
        connect(&fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { seen = v.toDouble(); update(); }); connect(&fade, &QVariantAnimation::finished, this, [this] { if (!on) hide(); });
        connect(&move, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { vol = v.toDouble(); update(); });
        hold.setSingleShot(true); hold.setInterval(1600); connect(&hold, &QTimer::timeout, this, [this] { turn(false); });
    }
    void turn(bool to) {
        on = to; fade.stop(); if (to) show(); if (!animationsOn()) { seen = to; if (!to) hide(); update(); return; }
        fade.setStartValue(seen); fade.setEndValue(to ? 1. : 0.); fade.setDuration(to ? 110 : 260); fade.start();
    }
    void say(double v, bool m) {
        mute = m; move.stop(); if (on && animationsOn()) { move.setStartValue(vol); move.setEndValue(v); move.setDuration(90); move.start(); } else vol = v;
        if (!on) turn(true); hold.start(); update();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setOpacity(seen); p.translate(H * .4 * (1 - seen), 0); p.fillRect(rect(), back()); p.setPen(faint(70)); p.drawRect(rect().adjusted(0, 0, -1, -1));
        liber::glyph(mute || vol < .005 ? "speaker_mute" : "speaker_2", fore().lightness() > 127).paint(&p, (H - 24) / 2, (H - 24) / 2, 24, 24);
        const QRectF bar(H, H / 2 - 5, W - H - 18, 10); p.fillRect(bar, faint(60)); p.fillRect(QRectF(bar.x(), bar.y(), bar.width() * qBound(0., vol, 1.), bar.height()), mute ? faint(110) : fill());
    }
};
QPointer<Osd> g_osd; QPointer<QProcess> g_run; int g_steps = 0; bool g_toggle = false;

void next() {   // jedno polecenie naraz; naciśnięcia w trakcie sumują się
    if (g_run || (!g_steps && !g_toggle)) return;
    auto p = g_run = new QProcess(qApp); const QString s = script(g_steps, g_toggle) + "exec wpctl get-volume " + kSink; g_steps = 0; g_toggle = false; p->setStandardErrorFile(QProcess::nullDevice());
    auto end = [p] {
        if (g_run != p) return; g_run = nullptr; const auto f = QString::fromUtf8(p->readAllStandardOutput()).split(' ', Qt::SkipEmptyParts); p->deleteLater(); const bool ok = f.value(0).endsWith("Volume:");
        auto sc = qApp->primaryScreen(); if (g_osd && g_osd->screen() != sc) delete g_osd; if (!g_osd && sc) g_osd = new Osd(sc);
        if (g_osd) g_osd->say(ok ? f.value(1).toDouble() : 0, !ok || f.join(' ').contains("MUTED")); next();
    };
    QObject::connect(p, &QProcess::finished, p, end); QObject::connect(p, &QProcess::errorOccurred, p, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(); });
    QTimer::singleShot(2000, p, [p] { p->kill(); }); p->start("/bin/sh", {"-c", s});
}
}

void volumeKey(const QByteArray &c) { if (c == "volume-mute") g_toggle = !g_toggle; else g_steps = qBound(-20, g_steps + stepOf(c), 20); next(); }
int volumeAlone(const QByteArray &c) { return QProcess::execute("/bin/sh", {"-c", script(stepOf(c), c == "volume-mute")}); }   // powłoka nie działa: sama zmiana, bez wskaźnika

void startVolumeKeys() {   // rc.xml sprzed wskaźnika; własne skróty użytkownika zostają
    QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return; QString s = f.readAll(); f.close(); const QString was = s;
    s.replace("command=\"wpctl set-volume -l 1 @DEFAULT_AUDIO_SINK@ 5%+\"", "command=\"rosway volume-up\""); s.replace("command=\"wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-\"", "command=\"rosway volume-down\""); s.replace("command=\"wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle\"", "command=\"rosway volume-mute\"");
    if (s == was) return; QSaveFile o(f.fileName()); if (!o.open(QIODevice::WriteOnly)) return; o.write(s.toUtf8()); if (o.commit()) QProcess::startDetached("labwc", {"--reconfigure"});
}
