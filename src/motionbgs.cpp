// „Animowane tapety”: przeglądanie i pobieranie z motionbgs.com. Strona nie ma API, więc czytamy jej zwykłe listy (dozwolone w robots.txt):
// strona następna ładuje się dopiero przy przewijaniu, miniatury trzyma pamięć podręczna, a film pobiera się tylko po wybraniu go przez użytkownika.
#include "ros.h"
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTextDocumentFragment>
#include <QUrlQuery>
using namespace ros;

namespace {
QString site() { static const QString s = [] { const QUrl t(qEnvironmentVariable("ROSWAY_MOTIONBGS_TEST")); return t.scheme() == "http" && t.host() == "127.0.0.1" ? t.toString() : QString("https://motionbgs.com"); }(); return s; }   // zmienna tylko do testów na tym komputerze
QString store() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/rosway/tapety"; }
QString plain(const QString &h) { return QTextDocumentFragment::fromHtml(h).toPlainText().simplified(); }
enum { Slug = Qt::UserRole, Thumb, File };
const QSize kThumb(208, 117);

struct Picker : QDialog {
    QNetworkAccessManager *net = new QNetworkAccessManager(this); QListWidget *list = new QListWidget; QLineEdit *find = new QLineEdit; QComboBox *cat = new QComboBox, *size = new QComboBox; VideoView *view = new VideoView; QLabel *name = new QLabel, *note = new QLabel, *state = new QLabel; QPushButton *set = new QPushButton(TR("&Ustaw jako tapetę")), *page = new QPushButton(TR("&Otwórz stronę")), *del = new QPushButton(TR("U&suń z dysku")); QProgressBar *bar = new QProgressBar;
    QString next, chosen; int gen = 0, pick = 0; bool busy = false; QPointer<QNetworkReply> dl; QTimer type;
    bool local() const { return cat->currentData().toString() == "@"; }

    QNetworkReply *get(const QString &path, qint64 cap, bool cached = false) {
        QNetworkRequest r(QUrl(site() + path)); r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy); r.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 (X11; Linux) FireDesktop/" ROSWAY_VERSION); r.setTransferTimeout(20000);
        r.setAttribute(QNetworkRequest::CacheLoadControlAttribute, cached ? QNetworkRequest::PreferCache : QNetworkRequest::PreferNetwork); r.setAttribute(QNetworkRequest::CacheSaveControlAttribute, cached);
        auto q = net->get(r); connect(q, &QNetworkReply::downloadProgress, q, [q, cap](qint64 n) { if (n > cap) q->abort(); }); connect(q, &QNetworkReply::finished, q, &QObject::deleteLater); return q;
    }
    static bool good(QNetworkReply *r) { return r->error() == QNetworkReply::NoError && r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200; }

    void restart() {
        gen++; pick++; next.clear(); busy = false; list->clear(); clearSide(); del->setVisible(local()); size->setVisible(!local()); page->setVisible(!local());
        if (local()) { showLocal(); return; }
        const QString q = find->text().trimmed(); load(q.isEmpty() ? cat->currentData().toString() : "/search?" + [&] { QUrlQuery u; u.addQueryItem("q", QString(QUrl::toPercentEncoding(q))); return u.toString(QUrl::FullyEncoded); }());
    }
    void load(const QString &path) {
        busy = true; state->setText(TR("Wczytywanie…")); auto r = get(path, 4 << 20);
        connect(r, &QNetworkReply::finished, this, [this, r, g = gen] {
            if (g != gen) return; busy = false; if (!good(r)) { state->setText(TR("Nie udało się połączyć z motionbgs.com.")); return; }
            const QString s = QString::fromUtf8(r->readAll()); static const QRegularExpression card("<a title=(?:\"[^\"]*\"|[^ >]*) href=(/[a-z0-9-]+)>\\s*<figure>(.*?)</figure>(.*?)</a>", QRegularExpression::DotMatchesEverythingOption), img("<img [^>]*src=(/i/c/364x205/media/[^ \">]+)"), ttl("class=ttl>([^<]*)<"), frm("class=frm>([^<]*)<"), nx("<link href=https://motionbgs\\.com(/[a-z0-9:/-]+/) rel=next>|class=\"?link--arrowed\"? href=(/[0-9]+/)");
            QSet<QString> have; for (int i = 0; i < list->count(); i++) have << list->item(i)->data(Slug).toString(); int n = 0;
            for (auto it = card.globalMatch(s); it.hasNext();) { auto m = it.next(); const QString slug = m.captured(1), t = plain(ttl.match(m.captured(3)).captured(1)); if (t.isEmpty() || have.contains(slug)) continue; have << slug; add(t, frm.match(m.captured(3)).captured(1).trimmed(), slug, img.match(m.captured(2)).captured(1)); n++; }
            auto m = nx.match(s); next = n ? m.captured(1) + m.captured(2) : QString();
            state->setText(list->count() ? TR("Źródło: motionbgs.com") : TR("Nic nie znaleziono.")); QTimer::singleShot(0, this, [this] { more(); });
        });
    }
    void more() { auto b = list->verticalScrollBar(); if (!busy && !next.isEmpty() && !local() && b->value() >= b->maximum() - 2 * kThumb.height()) { QString n = next; next.clear(); load(n); } }
    QListWidgetItem *add(const QString &t, const QString &badge, const QString &slug, const QString &img) {
        QPixmap none(kThumb); none.fill(palette().color(QPalette::Mid)); auto i = new QListWidgetItem(QIcon(none), t, list); i->setToolTip(badge.isEmpty() ? t : t + " (" + badge + ")"); i->setData(Slug, slug); i->setData(Thumb, img); i->setSizeHint({kThumb.width() + 12, kThumb.height() + 2 * fontMetrics().height() + 14}); if (img.isEmpty()) return i;
        auto r = get(img, 4 << 20, true); connect(r, &QNetworkReply::finished, this, [this, r, g = gen, slug] { if (g != gen || !good(r)) return; QPixmap p; if (!p.loadFromData(r->readAll())) return; for (int k = 0; k < list->count(); k++) if (list->item(k)->data(Slug).toString() == slug) { icon(list->item(k), p); if (list->item(k)->isSelected() && !playing) view->show(p.toImage()); } });
        return i;
    }
    void icon(QListWidgetItem *i, const QPixmap &p) { QPixmap s = p.scaled(kThumb, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation); QPixmap c = s.copy((s.width() - kThumb.width()) / 2, (s.height() - kThumb.height()) / 2, kThumb.width(), kThumb.height()); QIcon k; k.addPixmap(c); k.addPixmap(c, QIcon::Selected); i->setIcon(k); }
    void showLocal() {
        for (auto &f : QDir(store()).entryInfoList({"*.mp4"}, QDir::Files, QDir::Time)) { QString b = f.completeBaseName(), q = b.section('.', -1); QString t = b.section('.', 0, 0).replace('-', ' '); if (!t.isEmpty()) t[0] = t[0].toUpper(); if (!find->text().trimmed().isEmpty() && !t.contains(find->text().trimmed(), Qt::CaseInsensitive)) continue; auto i = add(t, q.toUpper(), f.filePath(), {}); i->setData(File, f.filePath()); QPixmap p(videoPoster(f.filePath())); if (!p.isNull()) icon(i, p); }
        state->setText(list->count() ? TR("Pobrane tapety: %1").arg(list->count()) : find->text().trimmed().isEmpty() ? TR("Nie ma jeszcze pobranych tapet.") : TR("Nic nie znaleziono."));
    }

    bool playing = false;
    void clearSide() { playing = false; view->show({}); name->clear(); note->setText(TR("Wybierz tapetę z listy.")); size->clear(); set->setEnabled(false); page->setEnabled(false); del->setEnabled(false); }
    void choose(QListWidgetItem *i) {
        pick++; clearSide(); if (!i) return; name->setText(i->text()); view->show(i->icon().pixmap(kThumb).toImage()); const QString f = i->data(File).toString();
        if (!f.isEmpty()) { note->setText(QLocale().formattedDataSize(QFileInfo(f).size())); set->setEnabled(!dl); del->setEnabled(!dl); playing = true; view->play(f); return; }
        page->setEnabled(true); note->setText(TR("Wczytywanie…")); const QString slug = i->data(Slug).toString(); auto r = get(slug, 4 << 20);
        connect(r, &QNetworkReply::finished, this, [this, r, p = pick] {
            if (p != pick) return; if (!good(r)) { note->setText(TR("Nie udało się połączyć z motionbgs.com.")); return; } const QString s = QString::fromUtf8(r->readAll());
            static const QRegularExpression d("href=(/dl/(hd|4k)/[0-9]+)[ >].*?Wallpaper \\(([^)<]*)\\).*?([0-9]+x[0-9]+)", QRegularExpression::DotMatchesEverythingOption), v("<source src=(/media/[^ \">]+\\.mp4)");
            for (auto it = d.globalMatch(s); it.hasNext();) { auto m = it.next(); size->addItem(QString("%1 · %2 · %3").arg(m.captured(2).toUpper(), m.captured(4).replace('x', "×"), m.captured(3).replace("Mb", " MB")), m.captured(1)); }
            if (!size->count()) { note->setText(TR("Tej tapety nie można pobrać.")); return; } note->setText(TR("Jakość:")); const bool big = screen() && screen()->size().height() * screen()->devicePixelRatio() > 1200; for (int k = 0; k < size->count(); k++) if (size->itemData(k).toString().startsWith(big ? "/dl/4k" : "/dl/hd")) size->setCurrentIndex(k); set->setEnabled(!dl);
            if (auto m = v.match(s); m.hasMatch()) { auto q = get(m.captured(1), 40 << 20, true); connect(q, &QNetworkReply::finished, this, [this, q, p] { if (p != pick || !good(q)) return; QDir().mkpath(cache()); const QString f = cache() + "/podglad-" + QString::number(QCoreApplication::applicationPid()) + (p % 2 ? "a" : "b") + ".mp4"; view->stop(); QFile o(f); if (o.open(QIODevice::WriteOnly)) { o.write(q->readAll()); o.close(); playing = true; view->play(f); } }); }
        });
    }
    static QString cache() { return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/rosway/motionbgs"; }

    void apply(const QString &f) { chosen = f; cfg().setValue("wallpaper", f); cfg().sync(); state->setText(TR("Tapeta ustawiona.")); }
    void use() {
        auto i = list->currentItem(); if (!i || dl) return; if (QString f = i->data(File).toString(); !f.isEmpty()) return apply(f);
        const QString path = size->currentData().toString(); if (path.isEmpty()) return; const QString f = store() + i->data(Slug).toString() + (path.startsWith("/dl/4k") ? ".4k.mp4" : ".hd.mp4"); if (QFile::exists(f)) return apply(f);
        QDir().mkpath(store()); auto o = std::make_shared<QSaveFile>(f); if (!o->open(QIODevice::WriteOnly)) { state->setText(TR("Nie udało się zapisać pliku.")); return; }
        auto r = get(path, qint64(2) << 30); dl = r; set->setText(TR("&Przerwij pobieranie")); bar->setRange(0, 0); bar->show(); state->setText(TR("Pobieranie: %1").arg(i->text()));
        connect(r, &QNetworkReply::downloadProgress, this, [this](qint64 n, qint64 all) { if (all > 0) { bar->setRange(0, 1000); bar->setValue(n * 1000 / all); } });
        connect(r, &QNetworkReply::readyRead, this, [r, o] { if (o->write(r->readAll()) < 0) r->abort(); });
        connect(r, &QNetworkReply::finished, this, [this, r, o, f] {
            dl = nullptr; bar->hide(); set->setText(TR("&Ustaw jako tapetę")); set->setEnabled(size->count() || (list->currentItem() && !list->currentItem()->data(File).toString().isEmpty())); del->setEnabled(local() && list->currentItem());
            if (r->error() == QNetworkReply::OperationCanceledError) { state->setText(TR("Pobieranie przerwane.")); return; } o->write(r->readAll()); const bool film = r->header(QNetworkRequest::ContentTypeHeader).toString().startsWith("video/"); if (!good(r) || !film) { state->setText(TR("Nie udało się pobrać tapety.")); return; } if (!o->commit()) { state->setText(TR("Nie udało się zapisać pliku.")); return; }
            int code = 0; if (videoPoster(f, true, &code).isEmpty()) { if (code == 3) { state->setText(TR("Brakuje pakietów gstreamer1.0-plugins-good i gstreamer1.0-libav.")); return; } QFile::remove(f); state->setText(TR("Pobrany plik nie jest poprawnym filmem.")); return; } apply(f); if (local()) restart();
        });
    }
    void erase() {
        auto i = list->currentItem(); const QString f = i ? i->data(File).toString() : QString(); if (f.isEmpty()) return; if (f == cfg().value("wallpaper").toString()) { state->setText(TR("Ta tapeta jest teraz używana. Najpierw ustaw inną.")); return; }
        view->stop(); if (!QFile::moveToTrash(f)) { state->setText(TR("Nie udało się usunąć pliku.")); return; } restart();
    }
    explicit Picker(QWidget *p) : QDialog(p) {
        setWindowTitle(TR("Animowane tapety")); setWindowIcon(ros::icon("shell224")); setWindowFlag(Qt::WindowMaximizeButtonHint); auto dc = new QNetworkDiskCache(net); dc->setCacheDirectory(cache()); dc->setMaximumCacheSize(80 << 20); net->setCache(dc);
        auto v = new QVBoxLayout(this), side = new QVBoxLayout; auto top = new QHBoxLayout, mid = new QHBoxLayout, row = new QHBoxLayout; v->addLayout(top); v->addLayout(mid, 1); v->addLayout(row);
        for (auto &[n, u] : QList<std::pair<QString, QString>>{{TR("Najnowsze"), "/"}, {"4K", "/4k/"}, {TR("Natura"), "/tag:nature/"}, {TR("Kosmos"), "/tag:space/"}, {TR("Gry"), "/tag:games/"}, {"Anime", "/tag:anime/"}, {TR("Samochody"), "/tag:car/"}, {"Fantasy", "/tag:fantasy/"}, {TR("Superbohaterowie"), "/tag:superhero/"}, {TR("Filmy i seriale"), "/tag:tv/"}, {TR("Zwierzęta"), "/tag:animal/"}, {TR("Technologia"), "/tag:technology/"}, {TR("Japonia"), "/tag:japan/"}, {TR("Święta"), "/tag:holiday/"}, {TR("Horror"), "/tag:horror/"}, {TR("Pobrane"), "@"}}) cat->addItem(n, u);
        auto cl = new QLabel(TR("&Kategoria:")); cl->setBuddy(cat); find->setPlaceholderText(TR("Szukaj (po angielsku)")); find->setClearButtonEnabled(true); cat->setMaxVisibleItems(20); top->addWidget(cl); top->addWidget(cat); top->addWidget(find, 1);
        list->setViewMode(QListView::IconMode); list->setIconSize(kThumb); list->setResizeMode(QListView::Adjust); list->setMovement(QListView::Static); list->setWordWrap(true); list->setUniformItemSizes(true); list->setSpacing(4); list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel); list->verticalScrollBar()->setSingleStep(30); mid->addWidget(list, 1); mid->addLayout(side);
        view->setFixedSize(320, 180); QFont b = name->font(); b.setBold(true); name->setFont(b); for (auto l : {name, note}) { l->setWordWrap(true); l->setFixedWidth(320); } side->addWidget(view); side->addWidget(name); side->addWidget(note); side->addWidget(size); side->addWidget(set); side->addWidget(page); side->addWidget(del); side->addStretch();
        bar->setFixedWidth(220); bar->setTextVisible(false); bar->hide(); auto close = new QPushButton(TR("Zamknij")); row->addWidget(state, 1); row->addWidget(bar); row->addWidget(close); for (auto w : {set, page, del, close}) w->setAutoDefault(false); connect(close, &QPushButton::clicked, this, &QDialog::reject);
        connect(list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *i) { choose(i); }); connect(list, &QListWidget::itemActivated, this, [this] { if (set->isEnabled() && !dl) use(); }); connect(list->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { more(); });
        connect(set, &QPushButton::clicked, this, [this] { if (dl) dl->abort(); else use(); }); connect(del, &QPushButton::clicked, this, [this] { erase(); }); connect(page, &QPushButton::clicked, this, [this] { if (auto i = list->currentItem()) QProcess::startDetached("xdg-open", {"https://motionbgs.com" + i->data(Slug).toString()}); });
        type.setSingleShot(true); type.setInterval(600); connect(&type, &QTimer::timeout, this, [this] { restart(); }); connect(find, &QLineEdit::textChanged, this, [this] { type.start(); }); connect(find, &QLineEdit::returnPressed, this, [this] { type.stop(); restart(); }); connect(cat, &QComboBox::currentIndexChanged, this, [this] { QSignalBlocker q(find); type.stop(); find->clear(); restart(); });
        resize(1090, 640); restart(); list->setFocus();
    }
    ~Picker() { gen++; pick++; if (dl) { dl->disconnect(this); dl->abort(); } view->stop(); for (auto x : {"a", "b"}) QFile::remove(cache() + "/podglad-" + QString::number(QCoreApplication::applicationPid()) + x + ".mp4"); }
};
}
QString motionDialog(QWidget *p) { Picker d(p); d.exec(); return d.chosen; }
