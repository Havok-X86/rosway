// Przeglądarka obrazów i faksów (teksty, ikony, skróty i zachowanie z dll/win32/shimgvw).
#include "ros.h"
#include <QPrintDialog>
#include <QPrinter>
using namespace ros;
static QString S(const char *id) { return str("shimgvw", id); }
static QStringList masks() { QStringList r; for (auto &f : QImageReader::supportedImageFormats()) if (f != "pdf") r << "*." + QString::fromLatin1(f); return r; }

class ZoomView : public QAbstractScrollArea {
public:
    QImage base, im, small; QMovie *mov = nullptr; int rot = 0, zoom = 100; bool fit = true, full = false; QPoint drag; QTimer hide; std::function<void()> changed, dbl;
    ZoomView() { setFrameShape(QFrame::NoFrame); viewport()->setMouseTracking(true); setFocusPolicy(Qt::StrongFocus); hide.setSingleShot(true); hide.setInterval(3000); connect(&hide, &QTimer::timeout, this, [this] { if (full) viewport()->setCursor(Qt::BlankCursor); }); }
    void load(const QString &f) {
        delete mov; mov = nullptr; rot = 0; QImageReader r(f); r.setAutoTransform(true); r.setDecideFormatFromContent(true); base = f.isEmpty() ? QImage() : r.read();
        if (!base.isNull() && r.supportsAnimation() && r.imageCount() != 1) { mov = new QMovie(f, {}, this); connect(mov, &QMovie::frameChanged, this, [this] { base = mov->currentImage(); refresh(); }); mov->start(); }
        refresh(); best();
    }
    void refresh() { im = rot ? base.transformed(QTransform().rotate(90 * rot)) : base; small = {}; viewport()->update(); }
    void turn(int d) { rot = (rot + d) & 3; refresh(); if (fit) best(); else set(zoom, false); }
    void best() { fit = true; int z = 100; QSize v = maximumViewportSize(); if (!im.isNull() && (im.width() > v.width() || im.height() > v.height())) z = qMax(1, int(qMin(100.0 * v.width() / im.width(), 100.0 * v.height() / im.height()))); set(z, true); }
    void set(int z, bool f) {
        double cx = horizontalScrollBar()->maximum() ? horizontalScrollBar()->value() / double(horizontalScrollBar()->maximum()) : .5, cy = verticalScrollBar()->maximum() ? verticalScrollBar()->value() / double(verticalScrollBar()->maximum()) : .5;
        if (z != zoom) small = {};
        zoom = z; fit = f; bars(); horizontalScrollBar()->setValue(cx * horizontalScrollBar()->maximum()); verticalScrollBar()->setValue(cy * verticalScrollBar()->maximum()); viewport()->update(); if (changed) changed();
    }
    static QList<int> steps() { return {5, 10, 25, 50, 100, 200, 300, 500, 1000, 2000, 4000}; }
    void step(bool in) { auto s = steps(); int z = in ? s.last() : s.first(); if (in) { for (int x : s) if (x > zoom) { z = x; break; } } else for (int x : s) if (x < zoom) z = x; if (!im.isNull()) set(z, false); }
    QSize scaled() const { return {qMax(1, int(qint64(im.width()) * zoom / 100)), qMax(1, int(qint64(im.height()) * zoom / 100))}; }
    void bars() {
        auto p = fit ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded; setHorizontalScrollBarPolicy(p); setVerticalScrollBarPolicy(p);
        QSize s = im.isNull() || fit ? QSize() : scaled(), v = viewport()->size(); horizontalScrollBar()->setRange(0, qMax(0, s.width() - v.width())); verticalScrollBar()->setRange(0, qMax(0, s.height() - v.height()));
        horizontalScrollBar()->setPageStep(v.width()); verticalScrollBar()->setPageStep(v.height()); horizontalScrollBar()->setSingleStep(40); verticalScrollBar()->setSingleStep(40); hand(false);
    }
    bool pans() const { return horizontalScrollBar()->maximum() || verticalScrollBar()->maximum(); }
    void hand(bool down) { if (pans()) viewport()->setCursor(down ? Qt::ClosedHandCursor : Qt::OpenHandCursor); else viewport()->unsetCursor(); if (full) hide.start(); }
    void resizeEvent(QResizeEvent *) override { if (fit) best(); else bars(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(viewport()); QRect v = viewport()->rect(); QColor bg = full ? QColor(Qt::black) : palette().color(QPalette::Base), fg = full ? QColor(Qt::white) : palette().color(QPalette::Text); p.fillRect(v, bg); p.setPen(fg);
        if (im.isNull()) { p.drawText(v, Qt::AlignCenter, S("IDS_NOPREVIEW")); return; }
        QSize s = scaled(); QRect r({(v.width() - s.width()) / 2, (v.height() - s.height()) / 2}, s); if (horizontalScrollBar()->maximum()) r.moveLeft(-horizontalScrollBar()->value()); if (verticalScrollBar()->maximum()) r.moveTop(-verticalScrollBar()->value());
        if (im.hasAlphaChannel()) { QPixmap c(16, 16); c.fill(Qt::white); QPainter q(&c); q.fillRect(0, 0, 8, 8, QColor(204, 204, 204)); q.fillRect(8, 8, 8, 8, QColor(204, 204, 204)); q.end(); p.drawTiledPixmap(r & v, c, (r & v).topLeft() - r.topLeft()); }
        if (zoom < 100) { if (small.isNull()) small = im.scaled(s, Qt::IgnoreAspectRatio, Qt::SmoothTransformation); p.drawImage(r.topLeft(), small); }
        else { p.setRenderHint(QPainter::SmoothPixmapTransform, zoom % 100); p.drawImage(r, im); }
        p.drawRect(r.adjusted(-1, -1, 0, 0));
    }
    void scrollContentsBy(int, int) override { viewport()->update(); }
    void wheelEvent(QWheelEvent *e) override { if (e->modifiers() & Qt::ControlModifier) { if (e->angleDelta().y()) step(e->angleDelta().y() > 0); e->accept(); } else QAbstractScrollArea::wheelEvent(e); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton || e->button() == Qt::MiddleButton) { drag = e->pos(); hand(true); } }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons() & (Qt::LeftButton | Qt::MiddleButton)) { QPoint d = e->pos() - drag; drag = e->pos(); horizontalScrollBar()->setValue(horizontalScrollBar()->value() - d.x()); verticalScrollBar()->setValue(verticalScrollBar()->value() - d.y()); } else hand(false); }
    void mouseReleaseEvent(QMouseEvent *) override { hand(false); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton && dbl) dbl(); }
    void keyPressEvent(QKeyEvent *e) override { e->ignore(); }
};

class Viewer : public QMainWindow {
public:
    ZoomView *z = new ZoomView; QStringList files; int at = -1; QToolBar *tb; QTimer show_; QHash<QString, QAction *> a; QByteArray geo; bool wasMax = false;
    Viewer() {
        setWindowIcon(icon("shimgvw")); setCentralWidget(z); setAcceptDrops(true); setContextMenuPolicy(Qt::NoContextMenu); setMinimumSize(300, 200); resize(cfg().value("shimgvw/size", QSize(640, 520)).toSize()); if (cfg().value("shimgvw/max").toBool()) setWindowState(Qt::WindowMaximized);
        tb = new QToolBar; tb->setMovable(false); tb->setIconSize({16, 16}); addToolBar(Qt::BottomToolBarArea, tb);
        auto gap = [this] { auto w = new QWidget; w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred); tb->addWidget(w); }; gap();   // pasek wyśrodkowany u dołu, jak w ReactOS
        auto b = [this](const char *pic, const char *tip, QList<QKeySequence> k, std::function<void()> f) { auto x = new QAction(QIcon(bmp(QString("shimgvw_") + pic)), S(tip), this); x->setToolTip(S(tip)); x->setShortcuts(k); connect(x, &QAction::triggered, this, [f] { f(); }); tb->addAction(x); addAction(x); a[pic] = x; };
        b("prev", "IDS_TOOLTIP_PREV_PIC", {Qt::Key_Left, Qt::Key_PageUp}, [this] { next(-1); }); b("next", "IDS_TOOLTIP_NEXT_PIC", {Qt::Key_Right, Qt::Key_PageDown, Qt::Key_Space}, [this] { next(1); }); tb->addSeparator();
        b("best_fit", "IDS_TOOLTIP_BEST_FIT", {QKeySequence("Ctrl+B")}, [this] { z->best(); }); b("real_size", "IDS_TOOLTIP_REAL_SIZE", {QKeySequence("Ctrl+A")}, [this] { z->set(100, false); }); b("slide_show", "IDS_TOOLTIP_SLIDE_SHOW", {Qt::Key_F11}, [this] { full(!isFullScreen(), true); }); tb->addSeparator();
        b("zoomp", "IDS_TOOLTIP_ZOOM_IN", {Qt::Key_Plus, Qt::Key_Equal, QKeySequence("Ctrl++"), QKeySequence("Ctrl+=")}, [this] { z->step(true); }); b("zoomm", "IDS_TOOLTIP_ZOOM_OUT", {Qt::Key_Minus, QKeySequence("Ctrl+-")}, [this] { z->step(false); }); tb->addSeparator();
        // w ReactOS obrazki rot1 i rot2 są zamienione względem podpisów; tu strzałka pokazuje prawdziwy kierunek
        b("rot2", "IDS_TOOLTIP_ROT_CLOCKW", {QKeySequence("Ctrl+K")}, [this] { z->turn(1); }); b("rot1", "IDS_TOOLTIP_ROT_COUNCW", {QKeySequence("Ctrl+L")}, [this] { z->turn(-1); }); tb->addSeparator();
        b("rot2save", "IDS_TOOLTIP_ROT_CWSAVE", {}, [this] { turnSave(1); }); b("rot1save", "IDS_TOOLTIP_ROT_CCWSAVE", {}, [this] { turnSave(-1); }); tb->addSeparator();
        b("delete", "IDS_TOOLTIP_DELETE", {Qt::Key_Delete, QKeySequence("Shift+Del")}, [this] { del(QApplication::keyboardModifiers() & Qt::ShiftModifier); }); b("print", "IDS_TOOLTIP_PRINT", {QKeySequence("Ctrl+P")}, [this] { print(); }); b("save", "IDS_TOOLTIP_SAVEAS", {QKeySequence("Ctrl+S")}, [this] { saveAs(); });
        b("modify", "IDS_TOOLTIP_MODIFY", {QKeySequence("Ctrl+E")}, [this] { if (QProcess::startDetached("mspaint", {file()})) close(); }); tb->addSeparator();
        b("help_toc", "IDS_TOOLTIP_HELP_TOC", {Qt::Key_F1}, [this] { about(this, S("IDS_APPTITLE"), icon("shimgvw")); }); gap();
        auto key = [this](QKeySequence k, std::function<void()> f) { auto x = new QAction(this); x->setShortcut(k); connect(x, &QAction::triggered, this, [f] { f(); }); addAction(x); };
        key(QKeySequence("Alt+Return"), [this] { full(!isFullScreen(), false); }); key(Qt::Key_Escape, [this] { if (isFullScreen()) full(false, false); });
        z->dbl = [this] { full(!isFullScreen(), false); }; z->changed = [this] { update_(); };
        show_.setInterval(5000); connect(&show_, &QTimer::timeout, this, [this] { next(1); });
        z->setContextMenuPolicy(Qt::CustomContextMenu); connect(z, &QWidget::customContextMenuRequested, this, [this](QPoint p) { if (at < 0) return; QMenu m(this); for (auto n : {"slide_show", "", "rot2", "rot1", "", "print", "save", "modify", "", "delete"}) if (*n) m.addAction(a[n]); else m.addSeparator(); m.exec(z->viewport()->mapToGlobal(p)); });
    }
    QString file() const { return files.value(at); }
    void open(const QString &p) {   // plik albo folder: przeglądamy wszystkie obrazy z tego samego folderu
        QFileInfo f(p); QDir d(f.isDir() ? f.absoluteFilePath() : f.absolutePath()); files.clear(); for (auto &n : d.entryList(masks(), QDir::Files)) files << d.filePath(n);
        QCollator c; c.setNumericMode(true); c.setCaseSensitivity(Qt::CaseInsensitive); std::sort(files.begin(), files.end(), c);
        at = files.indexOf(f.absoluteFilePath()); if (at < 0 && f.isFile()) { files.prepend(f.absoluteFilePath()); at = 0; } if (at < 0 && !files.isEmpty()) at = 0; load();
    }
    void load() { z->load(file()); setWindowTitle(S("IDS_APPTITLE") + (at < 0 ? QString() : " - " + QFileInfo(file()).fileName())); update_(); }
    void next(int d) { if (files.size() < 2) return; at = (at + d + files.size()) % files.size(); load(); if (show_.isActive()) show_.start(); }
    void update_() {
        bool ok = !z->im.isNull(), wr = ok && !z->mov && QImageWriter::supportedImageFormats().contains(QFileInfo(file()).suffix().toLower().toLatin1()) && QFileInfo(file()).isWritable();
        for (auto n : {"slide_show", "rot1", "rot2", "print", "save"}) a[n]->setEnabled(ok); for (auto n : {"delete", "modify"}) a[n]->setEnabled(at >= 0); for (auto n : {"prev", "next"}) a[n]->setEnabled(files.size() > 1); for (auto n : {"rot1save", "rot2save"}) a[n]->setEnabled(wr);
        a["best_fit"]->setEnabled(ok && !z->fit); a["real_size"]->setEnabled(ok && z->zoom != 100); a["zoomp"]->setEnabled(ok && z->zoom < 4000); a["zoomm"]->setEnabled(ok && z->zoom > 5);
    }
    void full(bool on, bool slides) {
        if (on == isFullScreen()) return; z->full = on; tb->setVisible(!on);
        if (on) { wasMax = isMaximized(); showFullScreen(); if (slides) show_.start(); z->hide.start(); } else { show_.stop(); z->hide.stop(); if (wasMax) showMaximized(); else showNormal(); }
        z->best(); z->bars();
    }
    bool write(const QString &f, const QImage &im) {   // najpierw plik tymczasowy, żeby błąd zapisu nie zniszczył oryginału
        QSaveFile o(f); QString e; QByteArray fmt = QFileInfo(f).suffix().toLower().toLatin1();
        if (o.open(QIODevice::WriteOnly)) { QImageWriter w(&o, fmt); if (fmt == "jpg" || fmt == "jpeg") w.setQuality(95); if (w.write(im) && o.commit()) return true; e = w.error() ? w.errorString() : o.errorString(); } else e = o.errorString();
        QMessageBox::critical(this, S("IDS_APPTITLE"), TR("Nie można zapisać pliku „") + QFileInfo(f).fileName() + "”.\n\n" + e); return false;
    }
    void turnSave(int d) { QImage n = z->im.transformed(QTransform().rotate(90 * d)); if (!write(file(), n)) return; z->base = n; z->rot = 0; z->refresh(); z->best(); }
    void saveAs() {
        QStringList f; auto sup = QImageWriter::supportedImageFormats(); const QList<std::pair<QByteArray, QString>> all = {{"png", S("IDS_PNG_FILE") + " (*.png)"}, {"jpg", S("IDS_JPG_FILE") + " (*.jpg *.jpeg)"}, {"bmp", S("IDS_BMP_FILE") + " (*.bmp)"}, {"tiff", S("IDS_TIF_FILE") + " (*.tif *.tiff)"}, {"webp", TR("Obraz WebP (*.webp)")}};
        QString ext = QFileInfo(file()).suffix().toLower(), pick, start = file(); for (auto &x : all) if (sup.contains(x.first)) { f << x.second; if (x.second.contains("*." + ext + ")") || x.second.contains("*." + ext + " ")) pick = x.second; }
        if (pick.isEmpty()) { pick = f.value(0); start = QFileInfo(file()).path() + "/" + QFileInfo(file()).completeBaseName() + ".png"; }
        QString p = QFileDialog::getSaveFileName(this, {}, start, f.join(";;"), &pick); if (p.isEmpty()) return; if (QFileInfo(p).suffix().isEmpty()) p += "." + pick.section("*.", 1, 1).section(QRegularExpression("[ )]"), 0, 0); write(p, z->im);
    }
    void del(bool trwale) {
        if (at < 0) return; QString q = str("shell32", "IDS_DELETEITEM_TEXT").replace("%1", QFileInfo(file()).fileName()); if (trwale) q += TR("\n\nElementy zostaną usunięte trwale.");
        bool sl = show_.isActive(); show_.stop(); bool yes = QMessageBox::question(this, str("shell32", "IDS_DELETEITEM_CAPTION"), q) == QMessageBox::Yes; if (sl) show_.start(); if (!yes) return;
        if (!(trwale ? QFile::remove(file()) : QFile::moveToTrash(file()))) { QMessageBox::critical(this, TR("Błąd"), TR("Nie udało się usunąć pliku.")); return; }
        playSound("ReactOS_Recycle.wav"); files.removeAt(at); if (at >= files.size()) at = files.isEmpty() ? -1 : 0; load();
    }
    void print() {
        QPrinter pr(QPrinter::HighResolution); pr.setPageOrientation(z->im.width() > z->im.height() ? QPageLayout::Landscape : QPageLayout::Portrait); pr.setDocName(QFileInfo(file()).fileName()); QPrintDialog d(&pr, this); if (d.exec() != QDialog::Accepted) return;
        QPainter p(&pr); QRect v = p.viewport(); QSize s = z->im.size().scaled(v.size(), Qt::KeepAspectRatio); p.setRenderHint(QPainter::SmoothPixmapTransform); p.drawImage(QRect({(v.width() - s.width()) / 2, (v.height() - s.height()) / 2}, s), z->im);
    }
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override { QString p = e->mimeData()->urls().value(0).toLocalFile(); if (!p.isEmpty()) open(p); }
    void closeEvent(QCloseEvent *e) override { if (!isFullScreen()) { cfg().setValue("shimgvw/max", isMaximized()); if (!isMaximized()) cfg().setValue("shimgvw/size", size()); } e->accept(); }
};
int viewerMain(const QStringList &a) {
    QImageReader::setAllocationLimit(1024); Viewer v; QString p = a.value(0); if (p.startsWith("file://")) p = QUrl(p).toLocalFile();
    v.open(p.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : p); v.show(); v.z->setFocus(); return qApp->exec();
}
