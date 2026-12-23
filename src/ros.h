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
QStringList execArgs(const QString &value, const QString &file = {}, const QString &name = {}, const QString &entry = {});   // res.cpp: Exec z pliku .desktop
void plainLabels();   // etykiety i dymki nie traktują cudzych tekstów jak HTML
void openPath(const QString &path);                           // otwiera plik lub folder
void playSound(const QString &file);
QString humanSize(qint64 b);

// ---- okna z plików .rc
void fill(QWidget *host, const char *module, const QString &id);
QSize dialogSize(const char *module, const QString &id);
// rescale.cpp: okna rozciągane i stałe jak w ReactOS
QWidget *rcPage(const char *module, const QString &id);       // strona .rc dopasowana do rozmiaru; właściwość „rescale”: grow albo tall (tylko w pionie)
void onResize(QWidget *w, std::function<void()> f);
void guardFixedWindows();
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
    bool materia() const { return m_name == materiaName() || m_name == materiaDarkName(); }
    // wygląd według LiberNT (liber.cpp): palety „Earzu” (jasna) i „LiberNT” (ciemna)
    static QString liberName() { return "Earzu"; }
    static QString liberDarkName() { return "Earzu Dark"; }
    static QString defaultName() { return liberDarkName(); }   // motyw nowych kont (data/labwc/rc.xml ma tę samą ramkę)
    bool liber() const { return m_name == liberName() || m_name == liberDarkName(); }
    bool flat() const { return materia() || liber(); }   // rysowane w kodzie, płaskie
    bool dark() const { return m_name == materiaDarkName() || m_name == liberDarkName(); }
    static QString title(const QString &n) { return n == liberName() ? TR("W stylu LiberNT (jasny)") : n == liberDarkName() ? TR("W stylu LiberNT (ciemny)") : n == classicName() ? TR("Klasyczny") : n; }
    QColor ink(double a) const { QColor c(dark() ? Qt::white : Qt::black); c.setAlphaF(a); return c; }   // nakładka na powierzchni
    static QStringList schemesOf(const QString &theme);   // puste: motyw nie ma schematów kolorów
    static QString labwcName(const QString &theme, int scheme) { if (theme == materiaName()) return "Materia-0"; if (theme == materiaDarkName()) return "Materia-1"; if (theme == liberName()) return "Earzu-0"; if (theme == liberDarkName()) return "Earzu-1"; return schemesOf(theme).isEmpty() ? theme : theme + "-" + QString::number(scheme); }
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
    void loadMateria(int scheme); void loadLiber(int dark);
    bool drawLiber(QPainter *p, const QRect &r, const QString &cls, int state) const;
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

// pasek zadań w stylu LiberNT (liber.cpp); bar(): 1 ciemny, 0 jasny, -1 wyłączony
namespace liber {
int bar(); QColor text(bool dark); QIcon glyph(const QString &name, bool dark); QPixmap glass(const QPixmap &wall, const QRect &strip, bool dark, Qt::Edge top);
void panel(QPainter *p, const QRect &r, bool dark); void start(QPainter *p, const QRect &r, bool dark, int state); void cell(QPainter *p, const QRect &r, bool dark, bool on, bool hover, bool down); void task(QPainter *p, const QRect &r, bool dark, bool active, bool hover, bool down, int windows, int pos = 0);
}

// gpu.cpp: animowane tapety i efekty tylko z kartą obsługującą Vulkana
bool vulkan(); void vulkanRefresh(); QString vulkanWhy(); int vulkanTestMain();
constexpr int WhyRole = Qt::UserRole + 77;                                       // powód przy wyszarzonej pozycji listy
void needsVulkan(QWidget *w); void explainDisabled(QWidget *w, const QString &why);   // wyszarzona opcja pokazuje po najechaniu chmurkę z powodem

// openwith.cpp: „Otwórz za pomocą”
void openFile(const QString &path); void openWithMenu(QMenu *m, const QString &path); int openWithMain(const QStringList &); bool isArchive(const QString &path); void extractHere(const QStringList &files); void extractMenu(QMenu *m, const QStringList &files); int extractMain(const QStringList &);
bool openWithInfo(const QString &path, QString &name, QIcon &icon); bool openWithCanChange(const QString &path); bool openWithChange(const QString &path, QWidget *parent);

// programy
struct ControlItem { QString name; QIcon icon; QString cmd, why; };   // why: powód, dla którego pozycja jest wyszarzona
 QList<ControlItem> controlItems();
int desktopMain(); int explorerMain(const QStringList &); int notepadMain(const QStringList &);
struct VideoView : QWidget {   // podgląd filmu w pętli, bez dźwięku
    explicit VideoView(QWidget *p = nullptr); ~VideoView() override; void play(const QString &file); void show(const QImage &im); void stop();
protected: void paintEvent(QPaintEvent *) override;
private: struct Data; Data *d;
};
bool newTerminal(); void commandPrompt(const QStringList &a); int terminalMain(const QStringList &a);   // newTerminal(): „cmd” otwiera Terminal zamiast foota
void stylesDialog();   // „Wybór stylu”: Eksplorator, Panel sterowania i menu Start
QString motionDialog(QWidget *parent);   // okno „Animowane tapety”; zwraca ustawiony plik
int wallVideoMain(const QStringList &); bool isVideo(const QString &file); QString videoPoster(const QString &file, bool make = false, int *code = nullptr);
int calcMain(); int paintMain(const QStringList &); int viewerMain(const QStringList &); int updateMain(); int setupMain(); int themeFadeMain(const QStringList &); void freezeForTheme(); void startSetup(); void applyLocale(); void applyLabwcTheme(const QString &); void startUpdates(); int mineMain(); int taskmgrMain(); int controlMain(const QStringList &); int charmapMain();
void runDialog(); int recordMain(const QStringList &); qint64 recordingSince(); bool stopRecording(); QString recordingTime(qint64 since); void applyIconClicks(); void retireOldStyles(); bool naturalScroll(); void setNaturalScroll(bool on); void applySidePanel(); int taskbarPos(); void taskbarProperties(); void shutdownDialog(bool atLogon = false); int logonMain(); void startTray(QWidget *tray, QHBoxLayout *layout, std::function<void(QMenu *, QWidget *)> popupAt, std::function<void()> changed); void lockPrefork(const QStringList &); int lockMain(const QStringList &); void applyPower(); int powerButtonMain(const QStringList &); void powerOptions(); void applyDisplayModes(); void applyAppScheme(); QColor logonBackground(); QWidget *logonStatus(QWidget *parent, const QString &text); int screenshotMain(const QStringList &); void webAppsDialog(const QString &key = "m365"); QString webAppId(const QString &appId, const QString &title); QString webSuiteName(const QString &appId); int webAppMain(const QStringList &l); void refreshWebApps(); QIcon webAppIcon(const QString &appId, const QString &title); QIcon entryIcon(const QString &icon); void printersFolder(const QStringList &a); void appPageSetup(QWidget *w); void appPrintText(QWidget *w, const QString &text, const QFont &font, const QString &doc); void appPrintImage(QWidget *w, const QImage &im, const QString &doc); void appPrintPreview(QWidget *w, const QImage &im, const QString &doc); void startPrintMonitor(QToolButton *btn, std::function<void()> changed); void startPrinterDiscovery(); void notifyAct(const QString &app, const QString &icon, const QString &summary, const QString &body, const QStringList &actions, std::function<void(QString)> f); void volumeKey(const QByteArray &c); int volumeAlone(const QByteArray &c); void startVolumeKeys(); void applyNightLight(); void nightLightToggle(); void nightLightTab(QTabWidget *tabs, QSize size, std::function<void()> &save); QColor nightTint(int kelvin); void startNotifications(std::function<int(const QString &)> anchorX, std::function<int()> bottom); struct NoteInfo { uint id; QIcon icon; QString title, body; QDateTime time = QDateTime::currentDateTime(); }; QList<NoteInfo> notifyHistory(); void notifyForget(uint id); void notifyHide(); void notifyWatch(std::function<void()> f); bool keepAwake(int set = -1); int brightnessPct(); int btState(QString *what = nullptr); void btPower(bool on); struct BtDevice { QString path, name, kind; QIcon icon; bool connected; int battery; }; QList<BtDevice> btDevices(); void btConnect(const QString &path, bool on, std::function<void(QString)> done); bool btVisible(int set = -1); void btWatch(QObject *ctx, std::function<void()> f); void notify(const QString &app, const QString &icon, const QString &summary, const QString &body); void startBluetooth(QToolButton *btn, std::function<void(QMenu *)> popup, std::function<void()> changed); void bluetoothManager(bool scan); int sndvolMain(const QStringList &); bool animationsOn(); bool flip3dSupported(); int flip3dTestMain(); void applyAnimations(); QList<std::tuple<int, QString, bool>> audioOutputs(); void setAudioOutput(int id); struct AudioNode { int id, kind; QString title; QIcon icon; int vol; bool mute, def; }; void audioNodes(QObject *ctx, std::function<void(QList<AudioNode>)> f);   // kind: 0 głośnik, 1 mikrofon, 2 program grający, 3 nagrywający
bool openSidePanel(const QString &page, QScreen *s); void windowDragged(); QStringList nmFields(const QString &line); int powerMinutes(const QString &key); void setPowerMinutes(const QString &key, int m); bool powerOnAC();   // strony panelu bocznego; openSidePanel: false, gdy panel jest wyłączony

