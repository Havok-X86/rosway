// Zrzut ekranu: cały ekran albo zaznaczony obszar (grim), podgląd, zapis, schowek i edycja w Paint.
// rosway screenshot [--full|--region]   (Print / Shift+Print)
#include "ros.h"
#include <LayerShellQt/Window>
using namespace ros;
using LW = LayerShellQt::Window;

namespace {
QImage grabScreen() {     // cały pulpit, ze wszystkich ekranów
    QTemporaryFile f(QDir::tempPath() + "/zrzut-XXXXXX.png"); if (!f.open()) return {};
    QProcess p; p.start("grim", {f.fileName()}); p.waitForFinished(10000);
    return QImage(f.fileName());
}
QString picturesDir() { QString d = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation); if (d.isEmpty()) d = QDir::homePath(); QDir().mkpath(d); return d; }

// nakładka na cały ekran z zamrożonym obrazem: przeciągnij, aby zaznaczyć; Esc lub prawy przycisk anuluje
class Region : public QWidget {
    QImage img; QPoint a, b; bool drag = false; QEventLoop loop; QRect result;
public:
    Region(const QImage &i) : img(i) {
        setCursor(Qt::CrossCursor); setMouseTracking(true);
        winId(); auto l = LW::get(windowHandle()); l->setLayer(LW::LayerOverlay); l->setScope("screenshot-region");
        l->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); l->setExclusiveZone(-1); l->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
    }
    QRect pick() { show(); loop.exec(); hide(); return result; }
    QRect sel() const { return QRect(a, b).normalized(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.drawImage(rect(), img); p.fillRect(rect(), QColor(0, 0, 0, 110));
        if (!drag) { p.setPen(Qt::white); p.drawText(rect().adjusted(0, 40, 0, 0), Qt::AlignHCenter | Qt::AlignTop, TR("Przeciągnij myszą, aby zaznaczyć obszar. Esc – anuluj.")); return; }
        QRect r = sel(); double sx = double(img.width()) / width(), sy = double(img.height()) / height();
        p.drawImage(r, img, QRectF(r.x() * sx, r.y() * sy, r.width() * sx, r.height() * sy));
        p.setPen(QPen(Qt::white, 1, Qt::DashLine)); p.drawRect(r.adjusted(0, 0, -1, -1));
        QString t = QString("%1 × %2").arg(qRound(r.width() * sx)).arg(qRound(r.height() * sy)); QRect tr = p.fontMetrics().boundingRect(t).adjusted(-4, -2, 4, 2);
        tr.moveTopLeft(r.bottomLeft() + QPoint(0, 4)); if (tr.bottom() > height()) tr.moveBottomLeft(r.topLeft() - QPoint(0, 4));
        p.fillRect(tr, QColor(255, 255, 225)); p.setPen(Qt::black); p.drawText(tr, Qt::AlignCenter, t);
    }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::RightButton) { loop.quit(); return; } a = b = e->position().toPoint(); drag = true; update(); }
    void mouseMoveEvent(QMouseEvent *e) override { if (drag) { b = e->position().toPoint(); update(); } }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (!drag || e->button() != Qt::LeftButton) return; b = e->position().toPoint();
        QRect r = sel(); if (r.width() < 3 || r.height() < 3) { drag = false; update(); return; }
        double sx = double(img.width()) / width(), sy = double(img.height()) / height();
        result = QRect(qRound(r.x() * sx), qRound(r.y() * sy), qRound(r.width() * sx), qRound(r.height() * sy)); loop.quit();
    }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) loop.quit(); }
};

class Snip : public QMainWindow {
    QLabel *view; QScrollArea *sa; QComboBox *mode, *delay; QImage shot; QString saved; QList<QAction *> needShot;
public:
    Snip() {
        setWindowTitle(TR("Zrzut ekranu")); setWindowIcon(icon("mspaint"));
        auto tb = addToolBar(TR("Narzędzia")); tb->setMovable(false); tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->addAction(icon("shell35"), TR("&Nowy"), this, [this] { take(mode->currentIndex() == 1); });
        tb->addSeparator();
        mode = new QComboBox; mode->addItems({TR("Cały ekran"), TR("Zaznaczony obszar")}); mode->setCurrentIndex(cfg().value("screenshot/region", false).toBool());
        delay = new QComboBox; delay->addItems({TR("Bez opóźnienia"), TR("Za 3 s"), TR("Za 5 s"), TR("Za 10 s")});
        tb->addWidget(new QLabel(TR(" Tryb: "))); tb->addWidget(mode); tb->addWidget(new QLabel("  ")); tb->addWidget(delay); tb->addSeparator();
        needShot << tb->addAction(icon("shell7"), TR("&Zapisz jako…"), this, [this] { saveAs(); });
        needShot << tb->addAction(icon("shell261"), TR("&Kopiuj"), this, [this] { QGuiApplication::clipboard()->setImage(shot); statusBar()->showMessage(TR("Skopiowano do schowka."), 4000); });
        needShot << tb->addAction(icon("mspaint"), TR("&Edytuj w Paint"), this, [this] { if (!saved.isEmpty()) launch("mspaint \"" + saved + "\""); });
        for (auto a : needShot) a->setEnabled(false);
        auto m = menuBar()->addMenu(TR("&Plik"));
        m->addAction(TR("&Nowy zrzut"), QKeySequence::New, this, [this] { take(mode->currentIndex() == 1); });
        needShot << m->addAction(TR("Zapisz &jako…"), QKeySequence::Save, this, [this] { saveAs(); }); needShot.last()->setEnabled(false);
        m->addSeparator(); m->addAction(TR("Za&kończ"), this, &QWidget::close);
        auto e = menuBar()->addMenu(TR("&Edycja")); needShot << e->addAction(TR("&Kopiuj"), QKeySequence::Copy, this, [this] { QGuiApplication::clipboard()->setImage(shot); }); needShot.last()->setEnabled(false);
        menuBar()->addMenu(TR("Pomo&c"))->addAction(TR("&Zrzut ekranu – informacje"), this, [this] { about(this, TR("Zrzut ekranu"), icon("mspaint")); });
        view = new QLabel(TR("Kliknij „Nowy”, aby wykonać zrzut ekranu.\n\nPrint – cały ekran, Shift+Print – zaznaczony obszar.")); view->setAlignment(Qt::AlignCenter);
        sa = new QScrollArea; sa->setWidget(view); sa->setWidgetResizable(true); sa->setAlignment(Qt::AlignCenter); setCentralWidget(sa);
        statusBar()->showMessage(TR("Gotowy")); resize(780, 420);
        connect(mode, &QComboBox::currentIndexChanged, this, [](int i) { cfg().setValue("screenshot/region", i == 1); });
    }
    void take(bool region) {
        int wait = QList<int>{0, 3, 5, 10}.value(delay->currentIndex());
        hide(); QEventLoop l; QTimer::singleShot(wait * 1000 + 350, &l, &QEventLoop::quit); l.exec();   // okno musi zniknąć z ekranu
        QImage img = grabScreen();
        if (img.isNull()) { show(); QMessageBox::warning(this, windowTitle(), TR("Nie udało się wykonać zrzutu ekranu (grim).")); return; }
        if (region) { QRect r = Region(img).pick(); if (r.isEmpty()) { show(); return; } img = img.copy(r); }
        setShot(img);
    }
    void setShot(const QImage &img) {
        shot = img; saved = picturesDir() + "/Zrzut " + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss") + ".png";
        bool ok = shot.save(saved); if (!ok) saved.clear();
        QGuiApplication::clipboard()->setImage(shot);
        view->setText({}); view->setPixmap(QPixmap::fromImage(shot));
        for (auto a : needShot) a->setEnabled(true);
        statusBar()->showMessage(ok ? QString(TR("Zapisano: %1  (%2 × %3, skopiowano do schowka)")).arg(QFileInfo(saved).fileName()).arg(shot.width()).arg(shot.height()) : TR("Nie udało się zapisać pliku w folderze Obrazy."));
        QSize want = shot.size().boundedTo(QSize(1100, 700)) + QSize(30, 110); resize(want.expandedTo(QSize(780, 360)));
        show(); raise(); activateWindow(); playSound("ReactOS_Notify.wav");
    }
    void saveAs() {
        QString f = QFileDialog::getSaveFileName(this, TR("Zapisz jako"), saved.isEmpty() ? picturesDir() : saved, TR("Obraz PNG (*.png);;Obraz JPEG (*.jpg *.jpeg);;Mapa bitowa (*.bmp)"));
        if (f.isEmpty()) return;
        if (QFileInfo(f).suffix().isEmpty()) f += ".png";
        if (!shot.save(f)) { QMessageBox::warning(this, windowTitle(), TR("Nie można zapisać pliku ") + f); return; }
        if (!saved.isEmpty() && saved != f && QFileInfo(saved).dir() == QFileInfo(f).dir()) QFile::remove(saved);   // zastępuje zapis automatyczny
        saved = f; statusBar()->showMessage(TR("Zapisano: ") + f, 6000);
    }
};
}

int screenshotMain(const QStringList &a) {
    Snip w;
    if (a.contains("--full") || a.contains("--region")) {
        QImage img = grabScreen();
        if (img.isNull()) { QMessageBox::warning(nullptr, TR("Zrzut ekranu"), TR("Nie udało się wykonać zrzutu ekranu (grim).")); return 1; }
        if (a.contains("--region")) { QRect r = Region(img).pick(); if (r.isEmpty()) return 0; img = img.copy(r); }
        w.setShot(img);
    } else w.show();
    return qApp->exec();
}
