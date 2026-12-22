// Drukarki przez CUPS: folder „Drukarki i faksy” (rosway control printers), kolejka wydruku, kreator dodawania drukarki,
// ikona w zasobniku podczas drukowania i wspólne drukowanie dla Notatnika i Painta (Qt PrintSupport z wtyczką CUPS).
// Narzędzia CUPS (lpstat, lpadmin, lpinfo, lpoptions, cancel, cupsenable) wywoływane z LC_ALL=C, żeby dało się czytać ich wynik.
#include "ros.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QPageSetupDialog>
#include <QPainter>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPrinterInfo>
#include <QPushButton>
#include <QStatusBar>
#include <QTextDocument>
#include <QTreeWidget>
using namespace ros;

namespace {
QString cups(const QString &prog, const QStringList &args, int *code = nullptr, int ms = 8000) {
    QProcess p; auto env = QProcessEnvironment::systemEnvironment(); env.insert("LC_ALL", "C"); p.setProcessEnvironment(env);
    p.start(prog, args); if (!p.waitForFinished(ms)) { p.kill(); if (code) *code = -1; return {}; }
    if (code) *code = p.exitCode(); return QString::fromUtf8(p.readAllStandardOutput()) + (code && p.exitCode() ? QString::fromUtf8(p.readAllStandardError()) : QString());
}
void cupsAsync(QObject *ctx, const QString &prog, const QStringList &args, std::function<void(int, QString)> done) {
    auto p = new QProcess(ctx); auto env = QProcessEnvironment::systemEnvironment(); env.insert("LC_ALL", "C"); p->setProcessEnvironment(env);
    QObject::connect(p, &QProcess::finished, ctx, [p, done](int c) { p->deleteLater(); if (done) done(c, QString::fromUtf8(p->readAllStandardOutput() + p->readAllStandardError()).trimmed()); });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [p, done, prog](QProcess::ProcessError e) { if (e != QProcess::FailedToStart) return; p->deleteLater(); if (done) done(-1, TR("Nie znaleziono programu %1 (pakiet cups-client).").arg(prog)); });
    p->start(prog, args);
}

struct Printer { QString name, info, location, model, uri, state, reason; bool def = false, enabled = true, accepting = true, remote = false; int jobs = 0; };
struct Job { QString id, printer, user, title, size, when; int rank = 0; bool active = false; };

QList<Printer> printers() {
    QList<Printer> l; QHash<QString, int> at;
    const QString def = cups("lpstat", {"-d"}).section(':', 1).trimmed();
    Printer *cur = nullptr;
    for (auto &line : cups("lpstat", {"-l", "-p"}).split('\n')) {
        if (line.startsWith("printer ")) {
            Printer p; p.name = line.section(' ', 1, 1); p.def = p.name == def;
            if (line.contains(" is idle")) p.state = "idle"; else if (line.contains(" now printing")) p.state = "printing"; else if (line.contains(" disabled")) { p.state = "disabled"; p.enabled = false; }
            at[p.name] = l.size(); l << p; cur = &l.last(); continue;
        }
        if (!cur) continue; QString t = line.trimmed();
        if (t.startsWith("Description:")) cur->info = t.mid(12).trimmed();
        else if (t.startsWith("Location:")) cur->location = t.mid(9).trimmed();
        else if (t.startsWith("Connection: remote")) cur->remote = true;
        else if (line.startsWith("\t") && !line.startsWith("\t\t") && !t.contains(':') && !t.isEmpty() && cur->reason.isEmpty()) cur->reason = t;   // powód wyłączenia
    }
    for (auto &line : cups("lpstat", {"-v"}).split('\n')) {   // device for NAME: URI
        QString n = line.section(' ', 2, 2).chopped(line.section(' ', 2, 2).endsWith(':') ? 1 : 0); if (at.contains(n)) l[at[n]].uri = line.section(": ", 1).trimmed();
    }
    for (auto &line : cups("lpstat", {"-a"}).split('\n')) if (at.contains(line.section(' ', 0, 0))) l[at[line.section(' ', 0, 0)]].accepting = !line.contains("not accepting");
    for (auto &line : cups("lpstat", {"-o"}).split('\n')) { QString n = line.section(' ', 0, 0).section('-', 0, -2); if (at.contains(n)) l[at[n]].jobs++; }
    for (auto &p : l) for (auto o : cups("lpoptions", {"-p", p.name}).split(QRegularExpression(" (?=[a-z-]+=)"))) if (o.startsWith("printer-make-and-model=")) { p.model = o.section('=', 1).remove('\''); break; }
    return l;
}
QList<Job> jobs(const QString &printer = {}) {
    QList<Job> l;
    QStringList a{"-o"}; if (!printer.isEmpty()) a << printer;
    QString active;   // zadanie w toku: „printer X now printing X-12”
    for (auto &line : cups("lpstat", {"-p"}).split('\n')) if (line.contains("now printing")) active += " " + line.section("now printing ", 1).section('.', 0, 0).trimmed();
    int rank = 0;
    for (auto &line : cups("lpstat", a).split('\n', Qt::SkipEmptyParts)) {
        auto f = line.simplified().split(' '); if (f.size() < 3) continue;
        Job j; j.id = f[0]; j.printer = f[0].section('-', 0, -2); j.user = f[1]; j.size = f[2]; j.when = f.mid(3).join(' '); j.rank = ++rank; j.active = active.contains(j.id);
        l << j;
    }
    // tytuły dokumentów z lpq (kolumna „File(s)”)
    QSet<QString> ps; for (auto &j : l) ps << j.printer;
    for (auto &p : ps) for (auto &line : cups("lpq", {"-P", p}).split('\n')) {
        auto f = line.simplified().split(' '); if (f.size() < 5 || f[0] == "Rank") continue;
        for (auto &j : l) if (j.printer == p && j.id.section('-', -1) == f[2]) j.title = f.mid(3, f.size() - 5).join(' ');
    }
    return l;
}
QString stateText(const Printer &p) {
    if (!p.enabled) return p.reason.isEmpty() || p.reason == "-" ? TR("Wstrzymana") : TR("Wstrzymana (%1)").arg(p.reason == "Unplugged or turned off" ? TR("odłączona albo wyłączona") : p.reason);
    if (p.state == "printing") return TR("Drukowanie"); if (!p.accepting) return TR("Nie przyjmuje zadań");
    return TR("Gotowa");
}
QIcon printerIcon(const Printer &p, int size = 32) {
    QIcon base = icon(p.def ? "shell168" : "shell17");
    if (p.enabled) return base;
    QPixmap src = base.pixmap(size, size), i(src.size()); i.fill(Qt::transparent);   // wstrzymana: półprzezroczysta
    { QPainter g(&i); g.setOpacity(0.4); g.drawPixmap(0, 0, src); }
    return QIcon(i);
}
void fail(QWidget *w, const QString &what, const QString &out) {
    QString o = out; if (o.contains("Forbidden") || o.contains("not authorized") || o.contains("Unauthorized")) o += "\n\n" + TR("Do zarządzania drukarkami konto musi należeć do grupy lpadmin.");
    QMessageBox::warning(w, TR("Drukarki"), what + (o.isEmpty() ? QString() : "\n\n" + o));
}

// ------------------------------------------------------------------ kolejka wydruku jednej drukarki
class Queue : public QMainWindow {
public:
    QString name; QTreeWidget *t = new QTreeWidget; QTimer poll; QAction *pause = nullptr;
    explicit Queue(const QString &n) : name(n) {
        setWindowTitle(QString(n).replace('_', ' ')); setWindowIcon(icon("shell17")); resize(620, 280); setAttribute(Qt::WA_DeleteOnClose);
        t->setHeaderLabels({TR("Nazwa dokumentu"), TR("Stan"), TR("Właściciel"), TR("Rozmiar"), TR("Złożono")}); t->setRootIsDecorated(false); t->setSelectionMode(QAbstractItemView::ExtendedSelection);
        t->header()->setSectionResizeMode(0, QHeaderView::Stretch); t->header()->setStretchLastSection(false); setCentralWidget(t);
        auto pm = menuBar()->addMenu(TR("&Drukarka"));
        pause = pm->addAction(TR("&Wstrzymaj drukowanie"), [this] { bool on = pause->isChecked(); cupsAsync(this, on ? "cupsdisable" : "cupsenable", {name}, [this](int c, QString o) { if (c) fail(this, TR("Nie można zmienić stanu drukarki."), o); refresh(); }); });
        pause->setCheckable(true);
        pm->addAction(TR("&Anuluj wszystkie dokumenty"), [this] {
            if (QMessageBox::question(this, name, TR("Czy anulować wszystkie dokumenty w kolejce?")) != QMessageBox::Yes) return;
            cupsAsync(this, "cancel", {"-a", name}, [this](int c, QString o) { if (c) fail(this, TR("Nie można anulować dokumentów."), o); refresh(); });
        });
        pm->addSeparator(); pm->addAction(TR("&Zamknij"), this, &QWidget::close);
        auto dm = menuBar()->addMenu(TR("D&okument"));
        auto cancel = dm->addAction(TR("&Anuluj"), [this] { for (auto i : t->selectedItems()) cupsAsync(this, "cancel", {i->data(0, Qt::UserRole).toString()}, [this](int c, QString o) { if (c) fail(this, TR("Nie można anulować dokumentu."), o); refresh(); }); });
        cancel->setShortcut(QKeySequence::Delete);
        t->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(t, &QWidget::customContextMenuRequested, this, [this, cancel](QPoint p) { if (!t->itemAt(p)) return; QMenu m; m.addAction(cancel); m.exec(t->viewport()->mapToGlobal(p)); });
        poll.setInterval(2000); connect(&poll, &QTimer::timeout, this, [this] { refresh(); }); poll.start(); refresh();
    }
    void refresh() {
        Printer pr; for (auto &p : printers()) if (p.name == name) pr = p;
        pause->setChecked(!pr.enabled); setWindowTitle(QString(name).replace('_', ' ') + (pr.enabled ? QString() : " - " + TR("Wstrzymana")));
        QSet<QString> sel; for (auto i : t->selectedItems()) sel << i->data(0, Qt::UserRole).toString();
        t->clear(); auto l = jobs(name);
        for (auto &j : l) {
            auto i = new QTreeWidgetItem(t, {j.title.isEmpty() ? j.id : j.title, j.active ? TR("Drukowanie") : !pr.enabled ? TR("Wstrzymany") : TR("W kolejce"), j.user, QLocale().formattedDataSize(j.size.toLongLong()), j.when});
            i->setIcon(0, icon("shell152")); i->setData(0, Qt::UserRole, j.id); i->setSelected(sel.contains(j.id));
        }
        for (int c = 1; c < 5; c++) t->resizeColumnToContents(c);
        statusBar()->showMessage(TR("Dokumentów w kolejce: %1").arg(l.size()));
    }
};

// ------------------------------------------------------------------ kreator „Dodaj drukarkę”
void addPrinter(QWidget *parent, const QString &pre = {}) {
    QDialog d(parent); d.setWindowTitle(TR("Kreator dodawania drukarki")); d.setWindowIcon(icon("shell139")); d.resize(560, 470);
    auto v = new QVBoxLayout(&d);
    auto head = new QLabel(TR("Wybierz drukarkę podłączoną do komputera albo dostępną w sieci. Wyszukiwanie trwa kilka sekund.")); head->setWordWrap(true); v->addWidget(head);
    auto list = new QListWidget; list->setIconSize({32, 32}); v->addWidget(list, 1);
    auto form = new QFormLayout; v->addLayout(form);
    auto uri = new QLineEdit; uri->setPlaceholderText("ipp://drukarka.local/ipp/print, socket://192.168.1.50, usb://…"); form->addRow(TR("&Adres urządzenia:"), uri);
    auto nm = new QLineEdit; form->addRow(TR("&Nazwa drukarki:"), nm);
    auto drvSearch = new QLineEdit; drvSearch->setPlaceholderText(TR("Szukaj sterownika (np. HL-3040)")); form->addRow(TR("&Sterownik:"), drvSearch);
    auto drv = new QComboBox; drv->setMaxVisibleItems(16); drv->setMinimumContentsLength(40); drv->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); form->addRow("", drv);
    auto def = new QCheckBox(TR("&Ustaw jako drukarkę domyślną")); form->addRow("", def);
    auto status = new QLabel(TR("Wyszukiwanie drukarek…")); v->addWidget(status);
    auto bb = new QDialogButtonBox(QDialogButtonBox::Cancel); auto ok = bb->addButton(TR("&Dodaj"), QDialogButtonBox::AcceptRole); auto web = bb->addButton(TR("CUPS w &przeglądarce"), QDialogButtonBox::HelpRole); v->addWidget(bb);
    QObject::connect(web, &QPushButton::clicked, &d, [] { QProcess::startDetached("xdg-open", {"http://localhost:631/admin"}); });
    QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    auto models = std::make_shared<QList<QPair<QString, QString>>>();   // (ppd, opis)
    auto fillDrivers = [=] {
        QString want = drvSearch->text().trimmed(); QString keep = drv->currentData().toString(); drv->clear();
        bool network = uri->text().startsWith("ipp") || uri->text().startsWith("dnssd") || uri->text().startsWith("http");
        drv->addItem(TR("Bez sterownika (IPP Everywhere, drukarki sieciowe i AirPrint)"), "everywhere");
        int n = 0; QStringList words = want.split(' ', Qt::SkipEmptyParts);
        if (!words.isEmpty()) for (auto &[ppd, desc] : *models) {
            bool all = true; for (auto &w : words) all &= desc.contains(w, Qt::CaseInsensitive); if (!all) continue;
            drv->addItem(desc, ppd); if (++n >= 300) break;
        }
        int k = drv->findData(keep); drv->setCurrentIndex(k >= 0 ? k : !network && drv->count() > 1 ? 1 : 0);
    };
    QObject::connect(drvSearch, &QLineEdit::textChanged, &d, fillDrivers);
    QObject::connect(uri, &QLineEdit::textChanged, &d, [ok, uri] { ok->setEnabled(uri->text().contains(':')); }); ok->setEnabled(false);
    QObject::connect(list, &QListWidget::currentItemChanged, &d, [=](QListWidgetItem *i) {
        if (!i) return; uri->setText(i->data(Qt::UserRole).toString());
        QString info = i->data(Qt::UserRole + 1).toString(); QString n = info; n.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "_"); n.remove(QRegularExpression("^_+|_+$")); nm->setText(n.left(60));
        // model do wyszukania sterownika: „Brother HL-3040CN series” → „HL-3040CN”
        QString make = info.section(' ', 0, 0), mdl = info.section(' ', 1, 1); drvSearch->setText(mdl.isEmpty() ? make : mdl);
    });
    // urządzenia (lpinfo -v) i sterowniki (lpinfo -m) w tle
    cupsAsync(&d, "lpinfo", {"-l", "-v", "--timeout", "6"}, [=](int c, QString out) {
        if (c) { status->setText(TR("Nie udało się wyszukać drukarek: %1").arg(out)); return; }
        QString u, cls, info;
        auto flush = [&] {
            if (u.contains("://") || u.startsWith("usb:")) {
                bool net = cls == "network"; auto i = new QListWidgetItem(icon(net ? "shell17" : "shell17"), (info.isEmpty() ? u : info) + "\n" + (net ? TR("Sieć: ") : TR("Podłączona: ")) + u.section('?', 0, 0), list);
                i->setData(Qt::UserRole, u); i->setData(Qt::UserRole + 1, info.isEmpty() ? u.section("://", 1).section('/', 0, 0) : info);
            }
            u.clear(); cls.clear(); info.clear();
        };
        for (auto &line : out.split('\n')) {
            QString t = line.trimmed();
            if (t.startsWith("Device: uri =")) { flush(); u = t.section('=', 1).trimmed(); }
            else if (t.startsWith("class =")) cls = t.section('=', 1).trimmed();
            else if (t.startsWith("info =")) info = t.section('=', 1).trimmed();
        }
        flush();
        for (int k = 0; k < list->count() && !pre.isEmpty(); k++) if (list->item(k)->data(Qt::UserRole).toString() == pre) list->setCurrentRow(k);   // z chmurki „Znaleziono drukarkę”
        if (!pre.isEmpty() && uri->text().isEmpty()) uri->setText(pre);
        if (list->count() && uri->text().isEmpty()) list->setCurrentRow(0);   // pierwsze znalezione od razu wybrane
        status->setText(list->count() ? TR("Znaleziono urządzeń: %1. Możesz też wpisać adres ręcznie.").arg(list->count()) : TR("Nie znaleziono drukarek. Wpisz adres ręcznie albo sprawdź, czy drukarka jest włączona."));
    });
    cupsAsync(&d, "lpinfo", {"-m"}, [=](int, QString out) {
        for (auto &line : out.split('\n', Qt::SkipEmptyParts)) { QString ppd = line.section(' ', 0, 0), desc = line.section(' ', 1); if (ppd != "everywhere" && !ppd.isEmpty()) models->append({ppd, desc}); }
        fillDrivers();
    });
    fillDrivers();
    QObject::connect(ok, &QPushButton::clicked, &d, [&, uri, nm, drv, def, status, ok] {
        QString n = nm->text().trimmed(); n.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "_");
        if (n.isEmpty()) { nm->setFocus(); return; }
        ok->setEnabled(false); status->setText(TR("Dodawanie drukarki…"));
        QString info = list->currentItem() ? list->currentItem()->data(Qt::UserRole + 1).toString() : n;
        cupsAsync(&d, "lpadmin", {"-p", n, "-E", "-v", uri->text().trimmed(), "-m", drv->currentData().toString(), "-D", info}, [&, n, def, status, ok](int c, QString o) {
            if (c) { ok->setEnabled(true); status->clear(); fail(&d, TR("Nie udało się dodać drukarki."), o); return; }
            if (def->isChecked()) cups("lpoptions", {"-d", n});
            d.accept();
        });
    });
    d.exec();
}

// ------------------------------------------------------------------ folder „Drukarki i faksy”
class Folder : public QMainWindow {
public:
    QListWidget *l = new QListWidget; QList<Printer> ps; QTimer poll;
    Folder() {
        setWindowTitle(TR("Drukarki i faksy")); setWindowIcon(icon("shell138")); resize(560, 360);
        l->setViewMode(QListView::IconMode); l->setIconSize({32, 32}); l->setGridSize({128, 84}); l->setResizeMode(QListView::Adjust); l->setMovement(QListView::Static); l->setWordWrap(true);
        setCentralWidget(l);
        auto fm = menuBar()->addMenu(TR("&Plik"));
        fm->addAction(icon("shell139"), TR("&Dodaj drukarkę"), [this] { addPrinter(this); refresh(); });
        fm->addAction(TR("&Wyszukaj drukarki w sieci..."), [this] { addPrinter(this); refresh(); });
        auto disc = fm->addAction(TR("W&ykrywaj drukarki w sieci"), [](bool on) { cfg().setValue("printers/discover", on); cfg().sync(); });
        disc->setCheckable(true); disc->setChecked(cfg().value("printers/discover", true).toBool());
        fm->addSeparator(); fm->addAction(TR("&Zamknij"), this, &QWidget::close);
        auto vm = menuBar()->addMenu(TR("&Widok")); vm->addAction(TR("&Odśwież"), QKeySequence::Refresh, [this] { refresh(); });
        connect(l, &QListWidget::itemActivated, this, [this](QListWidgetItem *i) { open(i); });
        l->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(l, &QWidget::customContextMenuRequested, this, [this](QPoint p) { menu(l->itemAt(p), l->viewport()->mapToGlobal(p)); });
        connect(l, &QListWidget::currentItemChanged, this, [this] { status(); });
        poll.setInterval(4000); connect(&poll, &QTimer::timeout, this, [this] { refresh(); }); poll.start();
        refresh();
    }
    const Printer *at(QListWidgetItem *i) { if (!i) return nullptr; QString n = i->data(Qt::UserRole).toString(); for (auto &p : ps) if (p.name == n) return &p; return nullptr; }
    void open(QListWidgetItem *i) { if (!i) return; if (i->data(Qt::UserRole).toString().isEmpty()) { addPrinter(this); refresh(); return; } (new Queue(i->data(Qt::UserRole).toString()))->show(); }
    void menu(QListWidgetItem *i, QPoint g) {
        QMenu m; auto p = at(i);
        if (!p) { m.addAction(icon("shell139"), TR("&Dodaj drukarkę"), [this] { addPrinter(this); refresh(); }); m.addAction(TR("&Odśwież"), [this] { refresh(); }); m.exec(g); return; }
        Printer pr = *p; QString n = pr.name;
        m.setDefaultAction(m.addAction(TR("&Otwórz"), [this, i] { open(i); }));
        auto d = m.addAction(TR("&Ustaw jako drukarkę domyślną"), [this, n] { cups("lpoptions", {"-d", n}); refresh(); }); d->setCheckable(true); d->setChecked(pr.def);
        auto pa = m.addAction(TR("&Wstrzymaj drukowanie"), [this, n, pr] { cupsAsync(this, pr.enabled ? "cupsdisable" : "cupsenable", {n}, [this](int c, QString o) { if (c) fail(this, TR("Nie można zmienić stanu drukarki."), o); refresh(); }); }); pa->setCheckable(true); pa->setChecked(!pr.enabled);
        m.addAction(TR("Anuluj &wszystkie dokumenty"), [this, n] { if (QMessageBox::question(this, n, TR("Czy anulować wszystkie dokumenty w kolejce?")) == QMessageBox::Yes) cupsAsync(this, "cancel", {"-a", n}, [this](int, QString) { refresh(); }); })->setEnabled(pr.jobs > 0);
        m.addSeparator();
        m.addAction(TR("Drukuj stronę &testową"), [this, n] {
            QString f = QFile::exists("/usr/share/cups/data/default-testpage.pdf") ? "/usr/share/cups/data/default-testpage.pdf" : "/usr/share/cups/data/testprint";
            cupsAsync(this, "lp", {"-d", n, "-t", TR("Strona testowa"), f}, [this, n](int c, QString o) { if (c) fail(this, TR("Nie można wydrukować strony testowej."), o); else QMessageBox::information(this, n, TR("Strona testowa została wysłana do drukarki.")); refresh(); });
        });
        m.addSeparator();
        m.addAction(TR("&Usuń"), [this, n] {
            if (QMessageBox::question(this, TR("Drukarki"), TR("Czy na pewno usunąć drukarkę „%1”?").arg(n)) != QMessageBox::Yes) return;
            cupsAsync(this, "lpadmin", {"-x", n}, [this](int c, QString o) { if (c) fail(this, TR("Nie udało się usunąć drukarki."), o); refresh(); });
        });
        m.addAction(TR("&Właściwości"), [n] { if (!QStandardPaths::findExecutable("system-config-printer").isEmpty()) QProcess::startDetached("system-config-printer", {"--show-jobs", n}); else QProcess::startDetached("xdg-open", {"http://localhost:631/printers/" + n}); });
        m.exec(g);
    }
    void refresh() {
        QString sel = l->currentItem() ? l->currentItem()->data(Qt::UserRole).toString() : QString();
        ps = printers(); l->clear();
        auto add = new QListWidgetItem(icon("shell139"), TR("Dodaj drukarkę"), l); add->setData(Qt::UserRole, QString());
        for (auto &p : ps) {
            auto i = new QListWidgetItem(printerIcon(p), QString(p.name).replace('_', ' '), l); i->setData(Qt::UserRole, p.name);
            i->setToolTip(QString("%1\n%2: %3\n%4: %5%6").arg(p.info.isEmpty() ? p.name : p.info, TR("Stan"), stateText(p), TR("Dokumenty"), QString::number(p.jobs), p.location.isEmpty() ? QString() : "\n" + TR("Lokalizacja: ") + p.location));
            if (p.name == sel) l->setCurrentItem(i);
        }
        status();
    }
    void status() {
        auto p = at(l->currentItem());
        if (!p) { statusBar()->showMessage(TR("Obiektów: %1").arg(ps.size())); return; }
        QStringList s{TR("Stan: %1").arg(stateText(*p)), TR("Dokumenty: %1").arg(p->jobs)};
        if (!p->location.isEmpty()) s << TR("Lokalizacja: %1").arg(p->location); if (!p->model.isEmpty()) s << TR("Model: %1").arg(p->model);
        statusBar()->showMessage(s.join("   "));
    }
};

QPrinter &appPrinter() { static QPrinter p(QPrinter::HighResolution); return p; }
}

void printersFolder(const QStringList &a) {
    if (a.value(0) == "queue" && !a.value(1).isEmpty()) { auto q = new Queue(a.value(1)); q->setAttribute(Qt::WA_DeleteOnClose, false); q->show(); qApp->exec(); delete q; return; }
    if (a.value(0) == "add") { addPrinter(nullptr, a.value(1)); return; }
    Folder f; f.show(); qApp->exec();
}

// ------------------------------------------------------------------ drukowanie z programów RosWay
void appPageSetup(QWidget *w) { QPageSetupDialog d(&appPrinter(), w); d.exec(); }
bool appPrintDialog(QWidget *w, const QString &doc) {
    auto &p = appPrinter(); p.setDocName(doc.isEmpty() ? TR("Bez tytułu") : doc);
    if (QPrinterInfo::availablePrinters().isEmpty()) { if (QMessageBox::question(w, TR("Drukuj"), TR("Nie ma zainstalowanych drukarek. Czy dodać drukarkę teraz?")) == QMessageBox::Yes) launch("control printers add"); return false; }
    QPrintDialog d(&p, w); d.setOption(QAbstractPrintDialog::PrintToFile, true); return d.exec() == QDialog::Accepted;
}
void appPrintText(QWidget *w, const QString &text, const QFont &font, const QString &doc) {
    if (!appPrintDialog(w, doc)) return;
    QTextDocument t; t.setDefaultFont(font); t.setPlainText(text); t.print(&appPrinter());   // bez rozmiaru strony Qt sam łamie strony i numeruje je na dole
}
static void paintImage(QPrinter *p, const QImage &im) {
    QPainter g(p); QRect r = g.viewport(); QSize s = im.size();
    // jak w Paincie: rzeczywisty rozmiar (96 dpi), a za duże zmniejszone do strony
    QSizeF real(s.width() * p->resolution() / 96.0, s.height() * p->resolution() / 96.0); if (real.width() > r.width() || real.height() > r.height()) real.scale(r.size(), Qt::KeepAspectRatio);
    g.setRenderHint(QPainter::SmoothPixmapTransform); g.drawImage(QRectF(r.topLeft(), real), im);
}
void appPrintImage(QWidget *w, const QImage &im, const QString &doc) { if (appPrintDialog(w, doc)) paintImage(&appPrinter(), im); }
void appPrintPreview(QWidget *w, const QImage &im, const QString &doc) {
    appPrinter().setDocName(doc); QPrintPreviewDialog d(&appPrinter(), w); d.setWindowTitle(TR("Podgląd wydruku")); d.resize(800, 700);
    QObject::connect(&d, &QPrintPreviewDialog::paintRequested, &d, [&im](QPrinter *p) { paintImage(p, im); }); d.exec();
}

// ------------------------------------------------------------------ zasobnik: ikona drukarki, gdy są własne zadania
void startPrintMonitor(QToolButton *btn, std::function<void()> changed) {
    if (QStandardPaths::findExecutable("lpstat").isEmpty()) { btn->hide(); return; }
    btn->setIcon(icon("shell17")); btn->hide();
    auto known = std::make_shared<QHash<QString, QString>>();   // id → tytuł
    auto timer = new QTimer(btn); timer->setInterval(3000);
    auto me = qEnvironmentVariable("USER");
    auto check = [btn, known, changed, me] {
        cupsAsync(btn, "lpstat", {"-o", "-u", me}, [btn, known, changed, me](int, QString out) {
            QStringList ids, printersWithJobs; for (auto &line : out.split('\n', Qt::SkipEmptyParts)) { QString id = line.section(' ', 0, 0); ids << id; printersWithJobs << id.section('-', 0, -2); }
            printersWithJobs.removeDuplicates();
            for (auto &id : ids) if (!known->contains(id)) {   // tytuł nowego zadania z lpq
                QString title; for (auto &l : cups("lpq", {"-P", id.section('-', 0, -2)}).split('\n')) { auto f = l.simplified().split(' '); if (f.size() >= 5 && f[2] == id.section('-', -1)) title = f.mid(3, f.size() - 5).join(' '); }
                (*known)[id] = title.isEmpty() ? id : title;
            }
            for (auto it = known->begin(); it != known->end();) {
                if (ids.contains(it.key())) { ++it; continue; }
                QString id = it.key(), title = it.value(); it = known->erase(it);
                // skończone: sprawdź, czy wydrukowane, czy anulowane/przerwane
                cupsAsync(btn, "lpstat", {"-W", "completed", "-o", id.section('-', 0, -2)}, [id, title](int, QString done) {
                    bool ok = false; for (auto &l : done.split('\n')) if (l.section(' ', 0, 0) == id) ok = true;
                    notify(TR("Drukarki"), "printer", ok ? TR("Dokument wydrukowany") : TR("Drukowanie przerwane"), ok ? TR("„%1” został wysłany do drukarki %2.").arg(title, QString(id.section('-', 0, -2)).replace('_', ' ')) : TR("„%1” nie został wydrukowany (anulowano albo wystąpił błąd).").arg(title));
                });
            }
            bool vis = !ids.isEmpty();
            btn->setToolTip(vis ? TR("Dokumentów oczekujących na wydruk: %1").arg(ids.size()) : QString()); btn->setProperty("printers", printersWithJobs);
            if (vis != btn->isVisible()) { btn->setVisible(vis); changed(); }
        });
    };
    QObject::connect(timer, &QTimer::timeout, btn, check); timer->start(); check();
    QObject::connect(btn, &QToolButton::clicked, btn, [btn] {
        QStringList ps = btn->property("printers").toStringList();
        if (ps.size() == 1) launch("control printers queue " + ps[0]); else launch("control printers");
    });
}

// ------------------------------------------------------------------ wykrywanie drukarek w sieci (powłoka)
// co 5 minut lpinfo szuka drukarek sieciowych (DNS-SD/IPP); nowa, jeszcze niedodana drukarka daje chmurkę z przyciskiem „Dodaj”
// (kolejka bez sterownika, IPP Everywhere). Każda drukarka jest zgłaszana raz (shell.conf [printers] seen). Wyłącznik: [printers] discover.
void startPrinterDiscovery() {
    if (QStandardPaths::findExecutable("lpinfo").isEmpty()) return;
    auto norm = [](QString s) { return s.toLower().remove(QRegularExpression("[^a-z0-9]")); };
    auto scan = [norm] {
        if (!cfg().value("printers/discover", true).toBool()) return;
        cupsAsync(qApp, "lpinfo", {"-l", "-v", "--timeout", "5", "--include-schemes", "dnssd,ipp,ipps"}, [norm](int c, QString out) {
            if (c) return;
            QList<QPair<QString, QString>> devs; QString u, info, cls;   // (uri, opis); tylko drukarki sieciowe
            auto flush = [&] { if (u.contains("://") && cls == "network") devs << qMakePair(u, info.isEmpty() ? u.section("://", 1).section('/', 0, 0) : info); u.clear(); info.clear(); cls.clear(); };
            for (auto &line : out.split('\n')) { QString t = line.trimmed(); if (t.startsWith("Device: uri =")) { flush(); u = t.section('=', 1).trimmed(); } else if (t.startsWith("info =")) info = t.section('=', 1).trimmed(); else if (t.startsWith("class =")) cls = t.section('=', 1).trimmed(); }
            flush();
            QStringList quris, qnames; for (auto &line : cups("lpstat", {"-v"}).split('\n', Qt::SkipEmptyParts)) { qnames << norm(line.section(' ', 2, 2)); quris << line.section(": ", 1).trimmed(); }
            QStringList seen = cfg().value("printers/seen").toStringList(); bool changed = false;
            for (auto &[uri, desc] : devs) {
                if (seen.contains(uri) || quris.contains(uri) || qnames.contains(norm(desc))) continue;
                bool dup = false; for (auto &q : qnames) dup |= !q.isEmpty() && (norm(desc).contains(q) || q.contains(norm(desc))); if (dup) continue;
                seen << uri; changed = true;
                QString name = desc; name.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "_"); name.remove(QRegularExpression("^_+|_+$")); name = name.left(60);
                notifyAct(TR("Drukarki"), "printer", TR("Znaleziono drukarkę w sieci"), desc, {"default", TR("Otwórz kreator"), "add", TR("Dodaj")}, [uri, desc, name](QString k) {
                    if (k != "add") { launch("control printers add " + uri); return; }
                    cupsAsync(qApp, "lpadmin", {"-p", name, "-E", "-v", uri, "-m", "everywhere", "-D", desc}, [uri, desc](int c, QString o) {
                        if (!c) notify(TR("Drukarki"), "printer", TR("Dodano drukarkę"), desc);
                        else notifyAct(TR("Drukarki"), "printer", TR("Nie udało się dodać drukarki"), desc + "\n" + o.left(160), {"default", TR("Otwórz kreator")}, [uri](QString) { launch("control printers add " + uri); });
                    });
                });
            }
            if (changed) { cfg().setValue("printers/seen", seen); cfg().sync(); }
        });
    };
    auto t = new QTimer(qApp); t->setInterval(5 * 60000); QObject::connect(t, &QTimer::timeout, qApp, scan); t->start();
    QTimer::singleShot(30000, qApp, scan);   // po starcie sesji (sieć zdąży wstać)
}
