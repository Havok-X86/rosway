#include "toplevels.h"
using namespace ros;
QIcon entryIcon(const QString &n) {
    if (n.startsWith(dataDir()) || n.contains("/rosway/icons/")) return ros::icon(QFileInfo(n).completeBaseName());
    if (n.startsWith('/')) return QIcon(n);
    static bool once = [] {   // bez motywu platformy Qt zna tylko hicolor: ikony ogólne (biuro, poczta…) z Yaru albo Adwaita
        for (auto t : {"Yaru", "Adwaita", "breeze"}) if (QDir("/usr/share/icons/" + QString(t)).exists()) { QIcon::setFallbackThemeName(t); break; }
        if (papirus()) { QString t = Theme::get().dark() ? "Papirus-Dark" : "Papirus"; for (auto &d : QIcon::themeSearchPaths()) if (QDir(d + "/" + t).exists()) { QIcon::setThemeName(t); break; } }   // pakiet papirus-icon-theme
        return true;
    }();
    Q_UNUSED(once);
    QIcon i = QIcon::fromTheme(n);
    if (!i.isNull()) return i;
    for (auto d : {"/usr/share/icons/hicolor/48x48/apps/", "/usr/share/icons/hicolor/128x128/apps/", "/usr/share/icons/hicolor/scalable/apps/", "/usr/share/pixmaps/"})
        for (auto e : {".png", ".svg", ".xpm"}) if (QFile::exists(d + n + e)) return QIcon(d + n + e);
    return ros::icon("shell3");
}
QList<AppEntry> &appEntries(bool reload) {
    static QList<AppEntry> l;
    if (!l.isEmpty() && !reload) return l;
    l.clear(); QSet<QString> seen;
    // XDG: ~/.local/share oraz $XDG_DATA_DIRS (m.in. /opt/rosway/share, snapy, flatpak); pierwszy plik o danej nazwie wygrywa
    QStringList desk = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':', Qt::SkipEmptyParts);
    auto shownHere = [&](const QHash<QString, QString> &k) {
        auto any = [&](const QString &v) { for (auto &d : v.split(';', Qt::SkipEmptyParts)) if (desk.contains(d, Qt::CaseInsensitive)) return true; return false; };
        if (k.contains("OnlyShowIn") && !any(k["OnlyShowIn"])) return false;
        if (k.contains("NotShowIn") && any(k["NotShowIn"])) return false;
        if (k.contains("TryExec") && QStandardPaths::findExecutable(k["TryExec"]).isEmpty() && !QFileInfo(k["TryExec"]).isExecutable()) return false;
        return true;
    };
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (auto d : {QDir::homePath() + "/.local/share/applications", QString("/usr/local/share/applications"), QString("/usr/share/applications")}) if (!dirs.contains(d)) dirs << d;
    for (QString dir : dirs) {
        for (auto &fi : QDir(dir).entryInfoList({"*.desktop"}, QDir::Files)) {
            if (seen.contains(fi.fileName())) continue; seen << fi.fileName();
            QFile f(fi.filePath()); if (!f.open(QIODevice::ReadOnly)) continue;
            QHash<QString, QString> k; bool in = false;
            for (QString s : QString::fromUtf8(f.readAll()).split('\n')) {
                if (s.startsWith('[')) { in = s.startsWith("[Desktop Entry]"); continue; }
                int e = s.indexOf('='); if (in && e > 0) k[s.left(e).trimmed()] = s.mid(e + 1).trimmed();
            }
            if (k["Type"] != "Application" || k["NoDisplay"] == "true" || k["Hidden"] == "true" || !shownHere(k)) continue;
            AppEntry a; a.name = english() ? k["Name"] : k.value("Name[pl]", k["Name"]); a.exec = k["Exec"].remove(QRegularExpression("\\s*%[a-zA-Z]")); a.icon = k["Icon"]; a.terminal = k["Terminal"] == "true"; a.file = fi.filePath();
            QString c = ";" + k["Categories"] + ";";
            a.category = c.contains(";Game;") ? TR("Gry") : c.contains(";System;") || c.contains(";Settings;") ? TR("Narzędzia systemowe") : c.contains(";Office;") ? TR("Biuro") : c.contains(";Graphics;") ? TR("Grafika") : c.contains(";Development;") ? TR("Programowanie") : c.contains(";Network;") ? "Internet"
                       : c.contains(";AudioVideo;") || c.contains(";Audio;") ? TR("Multimedia") : TR("Akcesoria");
            if (const QString w = k["StartupWMClass"].toLower(); !w.isEmpty()) a.ids << w;
            if (const QString n = k["X-SnapInstanceName"]; !n.isEmpty())   // Snap zmienia nazwy plików .desktop, a okna przedstawiają się pierwotną (org.telegram.desktop)
                for (auto d : {"usr/share", "share"}) for (auto &x : QDir("/snap/" + n + "/current/" + d + "/applications").entryList({"*.desktop"}, QDir::Files)) a.ids << x.chopped(8).toLower();
            l << a;
        }
    }
    std::sort(l.begin(), l.end(), [](auto &a, auto &b) { return QString::localeAwareCompare(a.name, b.name) < 0; });
    return l;
}
void runEntry(const AppEntry &e) { if (!launch(e.terminal ? (newTerminal() ? "cmd " : "foot ") + e.exec : e.exec)) QMessageBox::warning(nullptr, e.name, str("shell32", "IDS_INVALID_PROGRAM")); }
QIcon Toplevel::icon() const {
    if (QIcon w = webAppIcon(appId, title); !w.isNull()) return w;   // Microsoft 365 z przeglądarki: ikona po tytule
    for (auto &e : appEntries()) if (QFileInfo(e.file).completeBaseName().compare(appId, Qt::CaseInsensitive) == 0) return entryIcon(e.icon);
    if (appId == "run") return ros::icon("shell25");
    if (appId == "openwith") return ros::icon("shell1");
    if (appId == "extract") return ros::icon("shell4");
    if (appId == "shutdown") return ros::icon("shell28");
    QIcon i = QIcon::fromTheme(appId);
    return i.isNull() ? ros::icon("window") : i;
}
