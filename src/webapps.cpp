// Microsoft 365 w przeglądarce jako osobne programy: skróty .desktop w ~/.local/share/applications,
// okna w trybie aplikacji (--app, bez pasków przeglądarki) przeglądarki opartej na Chromium.
// Wszystkie programy dzielą jeden profil (jedno logowanie) i jeden proces z app_id „rosway-m365”,
// osobno od zwykłej przeglądarki; ikonę okna na pasku zadań dobiera się po tytule (webAppIcon).
#include "ros.h"
#include "toplevels.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace {
struct WebApp { const char *id; QString name, generic; const char *url, *icon, *match; };
// match: fragmenty tytułu okna (bez wielkości liter), sprawdzane w tej kolejności
const QList<WebApp> &apps() {
    static const QList<WebApp> l = {
        {"home", "Microsoft 365", TR("Strona główna Microsoft 365"), "https://m365.cloud.microsoft/", "applications-office", ""},
        {"word", "Word", TR("Edytor tekstu Microsoft Word"), "https://word.cloud.microsoft/", "x-office-document", ".docx|.doc |word"},
        {"excel", "Excel", TR("Arkusz kalkulacyjny Microsoft Excel"), "https://excel.cloud.microsoft/", "x-office-spreadsheet", ".xlsx|.xls |.csv|excel"},
        {"powerpoint", "PowerPoint", TR("Prezentacje Microsoft PowerPoint"), "https://powerpoint.cloud.microsoft/", "x-office-presentation", ".pptx|.ppt |powerpoint"},
        {"calendar", TR("Kalendarz"), TR("Kalendarz Outlook"), "https://outlook.office.com/calendar/", "office-calendar", "kalendarz|calendar"},
        {"outlook", "Outlook", TR("Poczta Outlook"), "https://outlook.office.com/mail/", "internet-mail", "outlook|poczta|mail"},
        {"onenote", "OneNote", TR("Notatki Microsoft OneNote"), "https://onenote.cloud.microsoft/", "accessories-text-editor", "onenote"},
        {"teams", "Teams", "Microsoft Teams", "https://teams.microsoft.com/", "system-users", "teams"},
        {"onedrive", "OneDrive", TR("Pliki w OneDrive"), "https://www.microsoft365.com/launch/onedrive", "folder-remote", "onedrive"},
        {"todo", "To Do", TR("Zadania Microsoft To Do"), "https://to-do.office.com/tasks/", "org.gnome.Todo", "to do"},
    };
    return l;
}
QString appsDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications"; }
QString fileFor(const WebApp &a) { return appsDir() + "/rosway-m365-" + a.id + ".desktop"; }
QString profileDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/rosway/m365-profile"; }
// przeglądarki z trybem aplikacji (Chromium); Edge najlepiej współpracuje z Microsoft 365
QString browser() {
    for (auto b : {"microsoft-edge-stable", "microsoft-edge", "brave-browser", "brave-origin", "brave", "chromium", "chromium-browser", "google-chrome-stable", "google-chrome", "vivaldi"})
        if (auto p = QStandardPaths::findExecutable(b); !p.isEmpty()) return p;
    return {};
}
}

// program z listy po tytule okna; zwraca ikonę albo pustą
QIcon webAppIcon(const QString &appId, const QString &title) {
    if (appId != "rosway-m365") return {};
    QString t = title.toLower() + " ";
    for (auto &a : apps()) for (auto m : QString(a.match).split('|', Qt::SkipEmptyParts)) if (t.contains(m)) return entryIcon(a.icon);
    return entryIcon("applications-office");
}

void webAppsDialog() {
    QDialog d; d.setWindowTitle("Microsoft 365"); d.setWindowIcon(entryIcon("applications-office"));
    auto v = new QVBoxLayout(&d); v->setContentsMargins(11, 11, 11, 11);
    QString br = browser();
    auto info = new QLabel(br.isEmpty()
        ? TR("Do programów Microsoft 365 potrzebna jest przeglądarka oparta na Chromium (Brave, Chromium, Google Chrome albo Microsoft Edge).")
        : QString(TR("Wybrane programy Microsoft 365 działają w osobnych oknach przeglądarki %1, bez pasków przeglądarki, "
                  "i pojawiają się w menu Start (Programy → Biuro). Wszystkie korzystają z jednego profilu, "
                  "więc logujesz się tylko raz.")).arg(QFileInfo(br).fileName()));
    info->setWordWrap(true); info->setFixedWidth(360); v->addWidget(info);
    auto g = new QGroupBox(TR("Programy")); auto gl = new QVBoxLayout(g); v->addWidget(g);
    QList<QPair<const WebApp *, QCheckBox *>> boxes;
    for (auto &a : apps()) {
        auto c = new QCheckBox(QString("%1 — %2").arg(a.name, a.generic)); c->setIcon(entryIcon(a.icon)); c->setChecked(QFile::exists(fileFor(a))); c->setEnabled(!br.isEmpty());
        gl->addWidget(c); boxes << qMakePair(&a, c);
    }
    auto forget = new QPushButton(TR("&Wyloguj i usuń dane programów…")); forget->setEnabled(QDir(profileDir()).exists());
    QObject::connect(forget, &QPushButton::clicked, &d, [&] {
        if (QMessageBox::question(&d, "Microsoft 365", TR("Usunąć profil programów Microsoft 365 (logowanie, pamięć podręczną i ustawienia)?\nZamknij najpierw wszystkie ich okna.")) != QMessageBox::Yes) return;
        QDir(profileDir()).removeRecursively(); forget->setEnabled(false);
    });
    v->addWidget(forget, 0, Qt::AlignLeft);
    auto bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply); v->addWidget(bb);
    auto save = [&] {
        QDir().mkpath(appsDir());
        for (auto &[a, c] : boxes) {
            QString f = fileFor(*a);
            if (!c->isChecked()) { QFile::remove(f); continue; }
            QFile o(f); if (!o.open(QIODevice::WriteOnly | QIODevice::Truncate)) continue;
            QString exec = QString("\"%1\" --user-data-dir=\"%2\" --class=rosway-m365 --no-first-run --no-default-browser-check --app=%3").arg(br, profileDir(), a->url);
            o.write(QString(TR("[Desktop Entry]\nType=Application\nName=%1\nGenericName=%2\nComment=%2 (w przeglądarce)\nExec=%3\nIcon=%4\n"
                            "Categories=Office;\nStartupWMClass=rosway-m365\nStartupNotify=true\nX-RosWay-WebApp=%5\n"))
                    .arg(a->name, a->generic, exec, a->icon, a->id).toUtf8());
        }
        // ikona okien na pasku zadań, gdy tytuł nic nie mówi (rosway-m365.desktop ↔ app_id rosway-m365)
        bool any = false; for (auto &[a, c] : boxes) any |= c->isChecked();
        QString hub = appsDir() + "/rosway-m365.desktop";
        if (!any) QFile::remove(hub);
        else if (QFile h(hub); h.open(QIODevice::WriteOnly | QIODevice::Truncate))
            h.write("[Desktop Entry]\nType=Application\nName=Microsoft 365\nExec=true\nIcon=applications-office\nNoDisplay=true\nStartupWMClass=rosway-m365\n");
        QProcess::startDetached("update-desktop-database", {appsDir()});
    };
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] { save(); d.accept(); }); QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, &d, save);
    v->setSizeConstraint(QLayout::SetFixedSize); d.exec();
}
