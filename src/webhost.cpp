// rosway-web: okna programów Microsoft 365, iCloud i Apple Music na własnym silniku Chromium (Qt WebEngine), niezależnie od przeglądarek w systemie.
// Osobny program, żeby powłoka nie wczytywała silnika. Jeden proces na pakiet: wspólny profil, jedno logowanie; kolejne uruchomienie prosi
// działający proces o nowe okno. Ciasteczka są zawsze trwałe, także sesyjne, więc logowanie przetrwa zamknięcie okien i ponowne uruchomienie.
// rosway-web <pakiet> <app_id> <nazwa> <ikona> <adres>   (uruchamia go „rosway webapp”)
#include <QApplication>
#include <QCloseEvent>
#include <QDataStream>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QStyleHints>
#include <QThread>
#include <QTimer>
#include <QWebEngineCertificateError>
#include <QWebEngineDownloadRequest>
#include <QWebEngineFullScreenRequest>
#include <QWebEngineNewWindowRequest>
#include <QWebEngineNotification>
#include <QWebEnginePage>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <csignal>
#include <memory>

static bool g_en = false;
static QString tr2(const char *pl, const char *en) { return QString::fromUtf8(g_en ? en : pl); }
static QString dataDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/rosway"; }
static void notify(const QString &title, const QString &text, const QString &icon) { QProcess::startDetached("notify-send", {"-a", title, "-i", icon, "--", title, text}); }

// strony samych usług i ich logowania zostają w oknie programu; pozostałe odnośniki otwiera domyślna przeglądarka
static bool ours(const QUrl &u) {
    if (u.scheme() != "https") return !(u.scheme() == "http" || u.scheme() == "mailto" || u.scheme() == "tel"); const QString h = u.host();
    for (auto d : {"apple.com", "icloud.com", "icloud-content.com", "apple-cloudkit.com", "microsoft.com", "microsoftonline.com", "cloud.microsoft", "office.com", "office.net", "office365.com", "microsoft365.com", "live.com", "sharepoint.com", "onedrive.com", "1drv.ms", "onenote.com", "outlook.com", "msauth.net", "msftauth.net", "windows.net"})
        if (h == d || h.endsWith(QString(".") + d)) return true;
    return false;
}

struct App { QString id, name, icon, url; };
class Window;
static QWebEngineProfile *g_profile = nullptr;
static QList<Window *> g_windows;

class Window : public QWebEngineView {
public:
    App app; bool popup;
    Window(const App &a, bool pop) : app(a), popup(pop) {
        setAttribute(Qt::WA_DeleteOnClose); g_windows << this; auto p = new QWebEnginePage(g_profile, this); setPage(p);
        setWindowTitle(a.name); setWindowIcon(QIcon::fromTheme(a.icon)); QSettings st("rosway", "webapps"); resize(pop ? QSize(620, 720) : st.value("size/" + a.id, QSize(1100, 760)).toSize());
        connect(p, &QWebEnginePage::titleChanged, this, [this](const QString &t) { setWindowTitle(t.isEmpty() ? app.name : t); });
        connect(p, &QWebEnginePage::windowCloseRequested, this, &QWidget::close);
        connect(p, &QWebEnginePage::newWindowRequested, this, [this](QWebEngineNewWindowRequest &r) {
            const QUrl u = r.requestedUrl(); if (r.isUserInitiated() && !ours(u)) { QDesktopServices::openUrl(u); return; }
            auto w = new Window(app, r.destination() == QWebEngineNewWindowRequest::InNewDialog); r.openIn(w->page()); w->open();
        });
        connect(p, &QWebEnginePage::fullScreenRequested, this, [this](QWebEngineFullScreenRequest r) { r.accept(); if (r.toggleOn()) showFullScreen(); else showNormal(); });
        connect(p, &QWebEnginePage::permissionRequested, this, [this](QWebEnginePermission r) { ask(r); });
        connect(p, &QWebEnginePage::renderProcessTerminated, this, [this](QWebEnginePage::RenderProcessTerminationStatus s, int) { if (s != QWebEnginePage::NormalTerminationStatus && !died.isActive()) { died.start(10000); QTimer::singleShot(500, this, [this] { reload(); }); } });
        died.setSingleShot(true);
        auto key = [this](const QKeySequence &k, auto f) { connect(new QShortcut(k, this), &QShortcut::activated, this, f); };
        key(Qt::Key_F5, [this] { reload(); }); key(QKeySequence("Ctrl+R"), [this] { reload(); }); key(QKeySequence("Alt+Left"), [this] { back(); }); key(QKeySequence("Alt+Right"), [this] { forward(); });
        for (auto k : {"Ctrl++", "Ctrl+="}) key(QKeySequence(k), [this] { setZoomFactor(qMin(3., zoomFactor() + .1)); }); key(QKeySequence("Ctrl+-"), [this] { setZoomFactor(qMax(.3, zoomFactor() - .1)); }); key(QKeySequence("Ctrl+0"), [this] { setZoomFactor(1); });
    }
    ~Window() override { g_windows.removeAll(this); }
    void open() { QGuiApplication::setDesktopFileName(app.id); show(); }   // app_id okna: po nim pasek zadań i panel boczny rozpoznają program
protected:
    void closeEvent(QCloseEvent *e) override { if (!popup && !isMaximized() && !isFullScreen() && width() >= 700) QSettings("rosway", "webapps").setValue("size/" + app.id, size()); QWebEngineView::closeEvent(e); }
private:
    QTimer died;
    void ask(QWebEnginePermission r) {
        QString what; using P = QWebEnginePermission::PermissionType;
        switch (r.permissionType()) {
        case P::MediaAudioCapture: what = tr2("używać mikrofonu", "use the microphone"); break;
        case P::MediaVideoCapture: what = tr2("używać kamery", "use the camera"); break;
        case P::MediaAudioVideoCapture: what = tr2("używać kamery i mikrofonu", "use the camera and microphone"); break;
        case P::DesktopVideoCapture: case P::DesktopAudioVideoCapture: what = tr2("nagrywać ekran", "record the screen"); break;
        case P::Notifications: what = tr2("pokazywać powiadomienia", "show notifications"); break;
        case P::Geolocation: what = tr2("znać położenie komputera", "know the location of this computer"); break;
        case P::ClipboardReadWrite: what = tr2("czytać i zmieniać zawartość schowka", "read and change the clipboard"); break;
        default: r.deny(); return;
        }
        auto b = new QMessageBox(QMessageBox::Question, app.name, tr2("Czy pozwolić stronie %1 %2?", "Allow %1 to %2?").arg(r.origin().host(), what), QMessageBox::Yes | QMessageBox::No, this); b->setAttribute(Qt::WA_DeleteOnClose);
        connect(b, &QDialog::finished, this, [r](int x) { if (x == QMessageBox::Yes) r.grant(); else r.deny(); }); b->open();
    }
};
static void openApp(const App &a) { auto w = new Window(a, false); w->load(QUrl(a.url)); w->open(); }

// moduł Widevine (odtwarzanie Apple Music): tylko już obecny na komputerze, niczego nie pobieramy
static QString widevine() {
    QStringList roots{dataDir() + "/WidevineCdm"}; for (auto &p : QDir(dataDir()).entryList({"*-profile"}, QDir::Dirs)) roots << dataDir() + "/" + p + "/WidevineCdm";
    roots << "/opt/google/chrome/WidevineCdm" << "/usr/lib/chromium/WidevineCdm" << "/usr/lib64/chromium-browser/WidevineCdm";
    for (auto &r : roots) { QDirIterator i(r, {"libwidevinecdm.so"}, QDir::Files, QDirIterator::Subdirectories); if (i.hasNext()) return i.next(); }
    return {};
}

int main(int argc, char **argv) {
    if (argc != 6) { fprintf(stderr, "usage: rosway-web <suite> <app_id> <name> <icon> <url>\n"); return 2; }
    const QString suite = QString::fromUtf8(argv[1]); const App me{QString::fromUtf8(argv[2]), QString::fromUtf8(argv[3]), QString::fromUtf8(argv[4]), QString::fromUtf8(argv[5])};
    if (!QRegularExpression("^[a-z0-9]+$").match(suite).hasMatch() || QUrl(me.url).scheme() != "https") return 2;
    QByteArray fl = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS"); if (const QString w = widevine(); !w.isEmpty() && !w.contains(' ')) fl += " --widevine-path=" + QFile::encodeName(w); qputenv("QTWEBENGINE_CHROMIUM_FLAGS", fl.trimmed());
    QApplication::setApplicationName("rosway-web"); QGuiApplication::setDesktopFileName(me.id); int one = 1; QApplication a(one, argv);
    const QString conf = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/rosway/shell.conf"; g_en = QSettings(conf, QSettings::IniFormat).value("ui/language", "en").toString() != "pl";
    // strony jasne albo ciemne jak „Ciemne programy” pulpitu (od następnego uruchomienia programu)
    QGuiApplication::styleHints()->setColorScheme(QSettings(conf, QSettings::IniFormat).value("apps/dark", false).toBool() ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    QLocale::setDefault(QLocale(g_en ? "en_US" : "pl_PL"));

    // jeden proces na profil; gniazdo w katalogu sesji użytkownika
    const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation), sock = run + "/rosway-web-" + suite; if (run.isEmpty()) return 1;
    QLockFile lock(sock + ".lock"); lock.setStaleLockTime(0); bool first = false;
    for (int i = 0; i < 50 && !first; i++) {
        if ((first = lock.tryLock(0))) break;
        QLocalSocket s; s.connectToServer(sock);
        if (s.waitForConnected(300)) { QByteArray m; QDataStream o(&m, QIODevice::WriteOnly); o << me.id << me.name << me.icon << me.url; s.write(m); s.waitForBytesWritten(1000); if (s.waitForReadyRead(3000)) return 0; }
        QThread::msleep(200);   // poprzedni proces właśnie się zamyka: po nim przejmujemy profil
    }
    if (!first) return 1;
    QLocalServer::removeServer(sock); auto srv = std::make_unique<QLocalServer>(); srv->setSocketOptions(QLocalServer::UserAccessOption); srv->listen(sock);
    QObject::connect(srv.get(), &QLocalServer::newConnection, &a, [&] { while (auto c = srv->nextPendingConnection()) { QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
        auto rd = [c] { QDataStream i(c); App n; i.startTransaction(); i >> n.id >> n.name >> n.icon >> n.url; if (!i.commitTransaction()) return; if (QUrl(n.url).scheme() != "https") return; c->write("ok"); c->flush(); openApp(n); }; QObject::connect(c, &QLocalSocket::readyRead, c, rd); if (c->bytesAvailable()) rd(); } });

    const QString dir = dataDir() + "/" + suite + "-web"; QDir().mkpath(dir); QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    auto prof = std::make_unique<QWebEngineProfile>(suite); g_profile = prof.get();
    prof->setPersistentStoragePath(dir + "/data"); prof->setCachePath(dir + "/cache"); prof->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies); prof->setPersistentPermissionsPolicy(QWebEngineProfile::PersistentPermissionsPolicy::StoreOnDisk);
    prof->setHttpUserAgent(prof->httpUserAgent().remove(QRegularExpression("QtWebEngine/\\S+ ")));   // Microsoft 365 odrzuca nieznane przeglądarki
    prof->setHttpAcceptLanguage(g_en ? "en-US,en" : "pl-PL,pl,en-US,en"); prof->setPushServiceEnabled(true);
    auto st = prof->settings(); st->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true); st->setAttribute(QWebEngineSettings::ScreenCaptureEnabled, true); st->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
    QObject::connect(prof.get(), &QWebEngineProfile::downloadRequested, &a, [](QWebEngineDownloadRequest *d) {
        const QString to = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation); QDir().mkpath(to); d->setDownloadDirectory(to); const QFileInfo f(d->downloadFileName()); QString n = f.fileName(); const QString ext = f.completeSuffix().isEmpty() ? QString() : "." + f.completeSuffix();
        for (int i = 1; QFile::exists(to + "/" + n); i++) n = QString("%1 (%2)%3").arg(f.baseName()).arg(i).arg(ext); d->setDownloadFileName(n);
        QObject::connect(d, &QWebEngineDownloadRequest::isFinishedChanged, d, [d] { const bool ok = d->state() == QWebEngineDownloadRequest::DownloadCompleted; if (!ok && d->state() != QWebEngineDownloadRequest::DownloadInterrupted) return;
            notify(ok ? tr2("Pobrano plik", "File downloaded") : tr2("Nie udało się pobrać pliku", "The file could not be downloaded"), d->downloadFileName(), ok ? "folder-download" : "dialog-error"); });
        d->accept();
    });
    prof->setNotificationPresenter([](std::unique_ptr<QWebEngineNotification> n) { notify(n->title(), n->message(), "dialog-information"); n->show(); });
    openApp(me);
    // wylogowanie z pulpitu kończy proces sygnałem: okna zamykają się porządnie, a ciasteczka trafiają na dysk
    static volatile sig_atomic_t stop = 0; for (int s : {SIGTERM, SIGINT, SIGHUP}) signal(s, [](int) { stop = 1; });
    QTimer tm; QObject::connect(&tm, &QTimer::timeout, &a, [] { if (stop) QApplication::closeAllWindows(); }); tm.start(250);
    const int rc = a.exec(); srv.reset(); while (!g_windows.isEmpty()) delete g_windows.first(); g_profile = nullptr; prof.reset();
    return rc;   // blokada zwalnia się dopiero tu, po zapisaniu profilu
}
