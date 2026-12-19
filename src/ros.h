// RosWay – interfejs ReactOS przeniesiony na Wayland. Wspólne narzędzia.
#pragma once
#include <QtWidgets>
#include <functional>

// język okien: polski albo angielski (shell.conf [ui] language). Teksty w kodzie są po polsku i są kluczami assets/lang/en.json;
// okna i menu z ReactOS mają oryginalne wersje językowe (assets/rc, assets/rc/en)
bool english(); QString TR(const char *pl); void setLanguage(bool en);
namespace ros {
// ---- zasoby
QString dataDir();
QIcon icon(const QString &name); bool papirus();   // ikony: ReactOS albo Papirus ([icons] w shell.conf)
QPixmap bmp(const QString &name);
QString str(const char *module, const QString &id);          // tekst z STRINGTABLE
QString strip(QString s);                                     // usuwa znaki & (skróty)
QSettings &cfg();                                             // ~/.config/rosway/shell.conf
bool launch(const QString &cmd, const QString &dir = {});
void openPath(const QString &path);                           // otwiera plik lub folder
void playSound(const QString &file);
QString humanSize(qint64 b);

// ---- okna z plików .rc
void fill(QWidget *host, const char *module, const QString &id);
QSize dialogSize(const char *module, const QString &id);
// rescale.cpp: zawartość dopasowana do rozmiaru okna; własne elementy opisuje właściwość „rescale”: grow (w obu kierunkach) albo tall (w pionie)
void rescale(QWidget *host, QSize base, bool zoom = false);
QWidget *rcPage(const char *module, const QString &id);
void onResize(QWidget *w, std::function<void()> f);
void shrink(QWidget *w);
class Dialog : public QDialog {
public:
    Dialog(const char *module, const QString &id, QWidget *parent = nullptr);
    template <class T = QWidget> T *get(const QString &n) const { return findChild<T *>(n); }
    void press(const QString &id, std::function<void()> f);
};

// ---- menu z plików .rc; pozycje bez przypisanej akcji pozostają wyszarzone
class Menus {
public:
    QHash<QString, QAction *> a;
    QHash<QString, QMenu *> m;
    void build(QMenuBar *bar, const char *module, const QString &id);
    void build(QMenu *menu, const char *module, const QString &id, bool unwrap = true);
    QAction *on(const QString &id, std::function<void()> f);
    QAction *toggle(const QString &id, bool init, std::function<void(bool)> f);
private:
    void add(QMenu *menu, const QJsonArray &items);
};
void about(QWidget *parent, const QString &app, const QIcon &icon, const QString &other = {});

// ---- motyw .msstyles
class Theme {
public:
    static Theme &get();
    void load(const QString &name, int scheme = 0);
    QString name() const { return m_name; }
    static QStringList available();
    // styl klasyczny (classic.cpp) – bez pliku .msstyles, ze schematami kolorów ReactOS
    enum Edge { Raised, Button, Sunken, Pressed, ThinRaised, ThinSunken, Etched };
    static QString classicName() { return "Klasyczny"; }
    static QStringList schemeNames();
    bool classic() const { return m_name == classicName(); }
    // Material Design według motywu GTK Materia (materia.cpp), jasny i ciemny jako dwa motywy
    static QString materiaName() { return "Materia"; }
    static QString materiaDarkName() { return "Materia Dark"; }
    bool materia() const { return m_name == materiaName() || dark(); }
    bool dark() const { return m_name == materiaDarkName(); }
    QColor ink(double a) const { QColor c(dark() ? Qt::white : Qt::black); c.setAlphaF(a); return c; }   // nakładka na powierzchni
    static QStringList schemesOf(const QString &theme);   // puste: motyw nie ma schematów kolorów
    static QString labwcName(const QString &theme, int scheme) { if (theme == materiaName()) return "Materia-0"; if (theme == materiaDarkName()) return "Materia-1"; return schemesOf(theme).isEmpty() ? theme : theme + "-" + QString::number(scheme); }
    int scheme() const { return m_scheme; }
    void edge(QPainter *p, QRect r, Edge e) const;
    QFont startFont() const;
    bool draw(QPainter *p, const QRect &r, const QString &cls, int state = 1) const;
    QSize partSize(const QString &cls) const;
    QString value(const QString &cls, const QString &key) const;
    QColor color(const QString &cls, const QString &key, const QColor &def = {}) const;
    QColor sys(const QString &key, const QColor &def = {}) const { return color("sysmetrics", key, def); }
    QFont font(const QString &cls, const QString &key = "font") const;
    QPalette palette() const;
private:
    void loadClassic(int scheme);
    void loadMateria(int scheme);
    bool drawMateria(QPainter *p, const QRect &r, const QString &cls, int state) const;
    bool drawClassic(QPainter *p, const QRect &r, const QString &cls, int state) const;
    const QHash<QString, QString> *sec(QString cls) const;
    QPixmap image(QString file) const;
    QString m_name; int m_scheme = 0;
    QHash<QString, QHash<QString, QString>> m_sec;
    mutable QHash<QString, QPixmap> m_img;
};
QStyle *createStyle();
void applyTheme();       // wczytuje motyw z ustawień i śledzi jego zmiany
}

// programy
struct ControlItem { QString name; QIcon icon; QString cmd; }; QList<ControlItem> controlItems();
int desktopMain(); int explorerMain(const QStringList &); int notepadMain(const QStringList &);
int calcMain(); int paintMain(const QStringList &); int viewerMain(const QStringList &); int updateMain(); int setupMain(); int themeFadeMain(const QStringList &); void freezeForTheme(); void startSetup(); void applyLocale(); void applyLabwcTheme(const QString &); void startUpdates(); int mineMain(); int taskmgrMain(); int controlMain(const QStringList &); int charmapMain();
void runDialog(); int taskbarPos(); void taskbarProperties(); void shutdownDialog(bool atLogon = false); int logonMain(); void startTray(QWidget *tray, QHBoxLayout *layout, std::function<void(QMenu *, QWidget *)> popupAt, std::function<void()> changed); void lockPrefork(const QStringList &); int lockMain(const QStringList &); void applyPower(); int powerButtonMain(const QStringList &); void powerOptions(); void applyDisplayModes(); void applyAppScheme(); QColor logonBackground(); QWidget *logonStatus(QWidget *parent, const QString &text); int screenshotMain(const QStringList &); void webAppsDialog(); QIcon webAppIcon(const QString &appId, const QString &title); QIcon entryIcon(const QString &icon); void startNotifications(std::function<int(const QString &)> anchorX, std::function<int()> bottom); void notify(const QString &app, const QString &icon, const QString &summary, const QString &body); void startBluetooth(QToolButton *btn, std::function<void(QMenu *)> popup, std::function<void()> changed); void bluetoothManager(bool scan); int sndvolMain(const QStringList &); bool animationsOn(); bool flip3dSupported(); int flip3dTestMain(); void applyAnimations(); QList<std::tuple<int, QString, bool>> audioOutputs(); void setAudioOutput(int id);
