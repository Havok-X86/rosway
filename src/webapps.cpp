// Programy internetowe (Microsoft 365, iCloud, Apple Music): skróty .desktop w ~/.local/share/applications uruchamiają „rosway webapp”,
// a ten rosway-web (webhost.cpp): okna na własnym silniku Chromium (Qt WebEngine), niezależne od przeglądarek w systemie.
// Programy jednego pakietu dzielą profil (jedno logowanie). app_id okna = nazwa pliku .desktop, po którym rozpoznaje się program (webAppId).
#include "ros.h"
#include "toplevels.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <unistd.h>
#include <QVBoxLayout>

namespace {
struct WebApp { const char *id; QString name, generic; const char *url, *icon; };
struct Suite { const char *key; QString name; const char *icon; QString about, none, wipe; QList<WebApp> apps; QString id() const { return "rosway-" + QString(key); } };
const QList<Suite> &suites() {
    static const QList<Suite> l = {{"m365", "Microsoft 365", "applications-office",
        TR("Wybrane programy Microsoft 365 działają w osobnych oknach, na własnym silniku Chromium, i pojawiają się w menu Start (Programy → Biuro). Wszystkie korzystają z jednego profilu, więc logujesz się tylko raz. Są niezależne od przeglądarek w systemie."),
        TR("Do programów Microsoft 365 potrzebny jest silnik Chromium (Qt WebEngine). Zainstaluj pakiet %1."),
        TR("Usunąć profil programów Microsoft 365 (logowanie, pamięć podręczną i ustawienia)?\nZamknij najpierw wszystkie ich okna."), {
        {"home", "Microsoft 365", TR("Strona główna Microsoft 365"), "https://m365.cloud.microsoft/", "applications-office"},
        {"word", "Word", TR("Edytor tekstu Microsoft Word"), "https://word.cloud.microsoft/", "x-office-document"},
        {"excel", "Excel", TR("Arkusz kalkulacyjny Microsoft Excel"), "https://excel.cloud.microsoft/", "x-office-spreadsheet"},
        {"powerpoint", "PowerPoint", TR("Prezentacje Microsoft PowerPoint"), "https://powerpoint.cloud.microsoft/", "x-office-presentation"},
        {"calendar", TR("Kalendarz"), TR("Kalendarz Outlook"), "https://outlook.office.com/calendar/", "office-calendar"},
        {"outlook", "Outlook", TR("Poczta Outlook"), "https://outlook.office.com/mail/", "internet-mail"},
        {"onenote", "OneNote", TR("Notatki Microsoft OneNote"), "https://onenote.cloud.microsoft/", "accessories-text-editor"},
        {"teams", "Teams", "Microsoft Teams", "https://teams.microsoft.com/", "system-users"},
        {"onedrive", "OneDrive", TR("Pliki w OneDrive"), "https://www.microsoft365.com/launch/onedrive", "folder-remote"},
        {"todo", "To Do", TR("Zadania Microsoft To Do"), "https://to-do.office.com/tasks/", "org.gnome.Todo"},
    }}, {"icloud", TR("iCloud i Apple Music"), "applications-internet",
        TR("Wybrane programy Apple działają w osobnych oknach, na własnym silniku Chromium, i pojawiają się w menu Start (Programy → Biuro, a Apple Music w Multimediach). Wszystkie korzystają z jednego profilu. Są niezależne od przeglądarek w systemie."),
        TR("Do programów Apple potrzebny jest silnik Chromium (Qt WebEngine). Zainstaluj pakiet %1."),
        TR("Usunąć profil iCloud i Apple Music (logowanie, pamięć podręczną i ustawienia)?\nZamknij najpierw wszystkie ich okna."), {
        {"home", "iCloud", TR("Strona główna iCloud"), "https://www.icloud.com/", "applications-internet"},
        {"pages", "Pages", TR("Edytor tekstu Apple Pages"), "https://www.icloud.com/pages/", "x-office-document"},
        {"numbers", "Numbers", TR("Arkusz kalkulacyjny Apple Numbers"), "https://www.icloud.com/numbers/", "x-office-spreadsheet"},
        {"keynote", "Keynote", TR("Prezentacje Apple Keynote"), "https://www.icloud.com/keynote/", "x-office-presentation"},
        {"mail", TR("Poczta iCloud"), TR("Poczta e-mail w iCloud"), "https://www.icloud.com/mail/", "internet-mail"},
        {"calendar", TR("Kalendarz iCloud"), TR("Kalendarz w iCloud"), "https://www.icloud.com/calendar/", "office-calendar"},
        {"contacts", TR("Kontakty iCloud"), TR("Książka adresowa w iCloud"), "https://www.icloud.com/contacts/", "x-office-address-book"},
        {"photos", TR("Zdjęcia iCloud"), TR("Zdjęcia i filmy w iCloud"), "https://www.icloud.com/photos/", "multimedia-photo-viewer"},
        {"drive", "iCloud Drive", TR("Pliki w iCloud Drive"), "https://www.icloud.com/iclouddrive/", "folder-remote"},
        {"notes", TR("Notatki iCloud"), TR("Notatki Apple"), "https://www.icloud.com/notes/", "accessories-text-editor"},
        {"reminders", TR("Przypomnienia iCloud"), TR("Przypomnienia i listy zadań Apple"), "https://www.icloud.com/reminders/", "org.gnome.Todo"},
        {"find", TR("Znajdź urządzenia"), TR("Położenie urządzeń Apple na mapie"), "https://www.icloud.com/find/", "gnome-maps"},
        {"invites", "Apple Invites", TR("Zaproszenia na wydarzenia"), "https://www.icloud.com/invites/", "system-users"},
        {"music", "Apple Music", TR("Odtwarzacz Apple Music"), "https://music.apple.com/", "multimedia-audio-player"},
    }}};
    return l;
}
QString appsDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications"; }
QString entryFor(const Suite &s, const WebApp &a) { return s.id() + "-" + a.id; }
QString fileFor(const Suite &s, const WebApp &a) { return appsDir() + "/" + entryFor(s, a) + ".desktop"; }
QString profileDir(const Suite &s) { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/rosway/" + s.key + "-web"; }
QString host() { const QString p = QCoreApplication::applicationDirPath() + "/rosway-web"; return QFileInfo(p).isExecutable() ? p : QString(); }
// sam plik nie wystarczy: pakiet .deb tylko poleca bibliotekę silnika, więc może jej brakować
bool engine() { static int ok = -1; if (ok < 0) { ok = 0; if (!host().isEmpty()) { QProcess p; p.start("ldd", {host()}); ok = p.waitForFinished(5000) && !p.readAll().contains("not found"); } } return ok; }
QString missing(const Suite &s) { return s.none.arg(QFile::exists("/etc/debian_version") ? "libqt6webenginewidgets6" : "qt6-webengine"); }
bool put(const QString &file, const QString &text) { QFile f(file); if (f.open(QIODevice::ReadOnly) && f.readAll() == text.toUtf8()) return false; f.close(); QSaveFile o(file); return o.open(QIODevice::WriteOnly) && o.write(text.toUtf8()) >= 0 && o.commit(); }
bool writeEntry(const Suite &s, const WebApp &a) {
    QDir().mkpath(appsDir());
    return put(fileFor(s, a), QString("[Desktop Entry]\nType=Application\nName=%1\nGenericName=%2\nComment=%2 (web)\nExec=\"%3\" webapp %4 %5\nIcon=%6\nCategories=%7\nStartupWMClass=%8\nStartupNotify=true\nX-RosWay-WebApp=%5\n")
        .arg(a.name, a.generic, QCoreApplication::applicationFilePath(), s.key, a.id, a.icon, QString(a.id) == "music" ? "AudioVideo;" : "Office;", entryFor(s, a)));
}
}

// rosway webapp <pakiet> <program>: okno programu w miejscu tego procesu
int webAppMain(const QStringList &l) {
    for (auto &s : suites()) if (l.value(0) == s.key) for (auto &a : s.apps) if (l.value(1) == a.id) {
        if (!engine()) { QMessageBox::warning(nullptr, a.name, missing(s)); return 1; }
        QList<QByteArray> v{QFile::encodeName(host()), s.key, entryFor(s, a).toUtf8(), a.name.toUtf8(), a.icon, a.url};
        std::vector<char *> c; for (auto &x : v) c.push_back(x.data()); c.push_back(nullptr); execv(c[0], c.data()); qWarning("webapp: cannot start %s", c[0]); return 1;
    }
    return 2;
}
// przy starcie powłoki: skróty ze starszych wersji (wprost do przeglądarki) przechodzą na „rosway webapp”
void refreshWebApps() {
    bool any = false; for (auto &s : suites()) for (auto &a : s.apps) if (QFile::exists(fileFor(s, a))) any |= writeEntry(s, a);
    ros::cfg().remove("webapps/browser");
    for (auto &s : suites()) QFile::remove(appsDir() + "/" + s.id() + ".desktop");   // wpis całego pakietu ze starszych wersji
    if (any) QProcess::startDetached("update-desktop-database", {appsDir()});
}

// okno programu → nazwa jego pliku .desktop; inne okna: pusto
static const WebApp *webApp(const QString &appId, const Suite **in) { for (auto &s : suites()) for (auto &a : s.apps) if (appId == entryFor(s, a)) { *in = &s; return &a; } return nullptr; }
QString webAppId(const QString &appId, const QString &) { const Suite *s = nullptr; return webApp(appId, &s) ? appId : QString(); }
QIcon webAppIcon(const QString &appId, const QString &) { const Suite *s = nullptr; auto a = webApp(appId, &s); return a ? entryIcon(a->icon) : QIcon(); }
QString webSuiteName(const QString &appId) { for (auto &s : suites()) if (appId == s.id()) return QString(s.key) == "icloud" ? "iCloud" : s.name; return {}; }

void webAppsDialog(const QString &key) {
    const Suite *su = &suites()[0]; for (auto &x : suites()) if (key == x.key) su = &x; const Suite &s = *su;
    QDialog d; d.setWindowTitle(s.name); d.setWindowIcon(entryIcon(s.icon));
    auto v = new QVBoxLayout(&d); v->setContentsMargins(11, 11, 11, 11);
    auto info = new QLabel(engine() ? s.about : missing(s));
    info->setWordWrap(true); info->setMinimumWidth(360); v->addWidget(info);
    auto g = new QGroupBox(TR("Programy")); auto gl = new QVBoxLayout(g); v->addWidget(g);
    QList<QPair<const WebApp *, QCheckBox *>> boxes;
    for (auto &a : s.apps) {
        auto c = new QCheckBox(QString("%1 — %2").arg(a.name, a.generic)); c->setIcon(entryIcon(a.icon)); c->setChecked(QFile::exists(fileFor(s, a))); c->setEnabled(engine());
        gl->addWidget(c); boxes << qMakePair(&a, c);
    }
    auto forget = new QPushButton(TR("&Wyloguj i usuń dane programów…")); forget->setEnabled(QDir(profileDir(s)).exists());
    QObject::connect(forget, &QPushButton::clicked, &d, [&] {
        if (QMessageBox::question(&d, s.name, s.wipe) != QMessageBox::Yes) return;
        QDir(profileDir(s)).removeRecursively(); forget->setEnabled(false);
    });
    v->addWidget(forget, 0, Qt::AlignLeft); v->addStretch();
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); v->addWidget(bb);
    auto save = [&] {
        for (auto &[a, c] : boxes) if (c->isChecked()) writeEntry(s, *a); else QFile::remove(fileFor(s, *a));
        QFile::remove(appsDir() + "/" + s.id() + ".desktop"); QProcess::startDetached("update-desktop-database", {appsDir()});
    };
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] { save(); d.accept(); }); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, &d, save);
    d.exec();
}
