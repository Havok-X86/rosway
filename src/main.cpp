#include "ros.h"
#include <QLocalSocket>
#include <clocale>
using namespace ros;
int main(int argc, char **argv) {
    QString me = QFileInfo(QString::fromLocal8Bit(argv[0])).fileName(); QStringList a;
    for (int i = 1; i < argc; i++) a << QString::fromLocal8Bit(argv[i]);
    if (me == "rosway" && !a.isEmpty()) me = a.takeFirst();
    if (me == "start" || me == "desktop" || me == "alttab" || me == "alttab-back" || me == "drag" || me == "desks" || me == "desk-next" || me == "desk-prev" || me == "nightlight" || me.startsWith("volume-")) {     // polecenie dla działającej powłoki
        QCoreApplication app(argc, argv); QLocalSocket s; s.connectToServer(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/rosway-shell");
        if (!s.waitForConnected(500)) return me.startsWith("volume-") ? volumeAlone(me.toUtf8()) : 1; s.write(me.toUtf8()); s.waitForBytesWritten(500); return 0;
    }
    if (me == "cmd" && !newTerminal()) { commandPrompt(a); return 127; }
    if (me == "vulkan-test") return vulkanTestMain();
    // okna RosWay mają własny motyw: bez wtyczki gtk3 ustawianej dla innych programów Qt (wraca do środowiska dla procesów potomnych)
    if (me == "lock") lockPrefork(a);   // blokada rysuje poza ekranem; z -f rodzic czeka na zablokowanie
    QByteArray pt = qgetenv("QT_QPA_PLATFORMTHEME"); qunsetenv("QT_QPA_PLATFORMTHEME");
    QApplication app(argc, argv);
    if (!pt.isEmpty()) qputenv("QT_QPA_PLATFORMTHEME", pt);
    setlocale(LC_NUMERIC, "C");  // strtold/snprintf mają używać kropki; w oknach i tak pokazujemy przecinek
    setLanguage(english());
    QGuiApplication::setDesktopFileName(me); QCoreApplication::setApplicationName(me);
    plainLabels(); applyTheme(); guardFixedWindows();
    if (me == "shell") return desktopMain();
    if (me == "wallvideo") return wallVideoMain(a);
    if (me == "logon") return logonMain();
    if (me == "lock") return lockMain(a);
    if (me == "flip3d-test") return flip3dTestMain();
    if (me == "powerbutton") return powerButtonMain(a);
    if (me == "record") return recordMain(a);
    if (me == "screenshot") return screenshotMain(a);
    QHash<QString, QString> ic = {{"explorer", "shell4"}, {"extract", "shell4"}, {"notepad", "notepad"}, {"calc", "calc"}, {"mspaint", "mspaint"}, {"shimgvw", "shimgvw"}, {"wupdmgr", "shell47"}, {"winmine", "winmine"}, {"taskmgr", "taskmgr"}, {"control", "shell137"}, {"charmap", "charmap"}, {"sndvol32", "sndvol32"}, {"winver", "explorer100"}};
    app.setWindowIcon(icon(ic.value(me, "shell3")));
    if (me == "openwith") return openWithMain(a);
    if (me == "extract") return extractMain(a);
    if (me == "webapp") return webAppMain(a);
    if (me == "setup") return setupMain();
    if (me == "themefade") return themeFadeMain(a);
    if (me == "run") { runDialog(); return 0; }
    if (me == "shutdown") { shutdownDialog(); return 0; }
    if (me == "winver") { about(nullptr, "Atom Desktop Environment", icon("explorer100")); return 0; }
    if (me == "explorer") return explorerMain(a);
    if (me == "terminal" || me == "cmd") return terminalMain(a);
    if (me == "notepad") return notepadMain(a);
    if (me == "calc") return calcMain();
    if (me == "mspaint") return paintMain(a);
    if (me == "shimgvw") return viewerMain(a);
    if (me == "wupdmgr") return updateMain();
    if (me == "winmine") return mineMain();
    if (me == "taskmgr") return taskmgrMain();
    if (me == "control") return controlMain(a);
    if (me == "charmap") return charmapMain();
    if (me == "sndvol32") return sndvolMain(a);
    qWarning("Nieznany program: %s", qPrintable(me)); return 2;
}
