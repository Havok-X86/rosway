// Rozpakowywanie archiwów jednym kliknięciem („Rozpakuj tutaj”). Czyta je libarchive, wczytywana dopiero przy użyciu, więc do zbudowania pulpitu nie jest potrzebna.
// Zawartość trafia najpierw do ukrytego folderu obok archiwum, a na swoje miejsce dopiero w całości: błąd albo „Anuluj” nie zostawia śmieci i nic nie zostaje nadpisane.
#include "ros.h"
#include <QElapsedTimer>
#include <QLibrary>
#include <QStorageInfo>
#include <QStringDecoder>
#include <QThread>
#include <atomic>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
using namespace ros;

namespace {
struct archive; struct archive_entry; using Ask = const char *(*)(archive *, void *);
struct Lib {
    bool ok = false; QLibrary l;
#define FN(r, n, ...) r (*n)(__VA_ARGS__) = nullptr;
    FN(archive *, archive_read_new, ) FN(archive *, archive_write_disk_new, ) FN(int, archive_read_free, archive *) FN(int, archive_write_free, archive *) FN(int, archive_write_close, archive *) FN(int, archive_read_open_filenames, archive *, const char **, size_t) FN(int, archive_read_next_header, archive *, archive_entry **) FN(int, archive_read_data_block, archive *, const void **, size_t *, qint64 *)
    FN(ssize_t, archive_write_data_block, archive *, const void *, size_t, qint64) FN(int, archive_write_header, archive *, archive_entry *) FN(int, archive_write_finish_entry, archive *) FN(int, archive_write_disk_set_options, archive *, int) FN(const char *, archive_error_string, archive *) FN(qint64, archive_filter_bytes, archive *, int) FN(int, archive_read_set_passphrase_callback, archive *, void *, Ask) FN(int, archive_read_has_encrypted_entries, archive *)
    FN(const char *, archive_entry_pathname, archive_entry *) FN(const char *, archive_entry_pathname_utf8, archive_entry *) FN(void, archive_entry_set_pathname, archive_entry *, const char *) FN(const char *, archive_entry_hardlink, archive_entry *) FN(void, archive_entry_set_hardlink, archive_entry *, const char *) FN(mode_t, archive_entry_filetype, archive_entry *) FN(mode_t, archive_entry_perm, archive_entry *) FN(void, archive_entry_set_perm, archive_entry *, mode_t)
#undef FN
    QList<int (*)(archive *)> kinds, raw;
    Lib() {
        l.setFileNameAndVersion("archive", 13); if (!l.load()) return; bool all = true; auto get = [&](auto &f, const char *n) { f = reinterpret_cast<std::decay_t<decltype(f)>>(l.resolve(n)); if (!f) all = false; };
#define G(n) get(n, #n);
        G(archive_read_new) G(archive_write_disk_new) G(archive_read_free) G(archive_write_free) G(archive_write_close) G(archive_read_open_filenames) G(archive_read_next_header) G(archive_read_data_block) G(archive_write_data_block) G(archive_write_header) G(archive_write_finish_entry) G(archive_write_disk_set_options) G(archive_error_string) G(archive_filter_bytes) G(archive_read_set_passphrase_callback) G(archive_read_has_encrypted_entries)
        G(archive_entry_pathname) G(archive_entry_pathname_utf8) G(archive_entry_set_pathname) G(archive_entry_hardlink) G(archive_entry_set_hardlink) G(archive_entry_filetype) G(archive_entry_perm) G(archive_entry_set_perm)
#undef G
        // bez formatów, które każą czytać inne pliki z dysku (mtree), i bez filtrów uruchamiających zewnętrzne programy
        auto add = [&](QList<int (*)(archive *)> &to, const char *n) { if (auto f = reinterpret_cast<int (*)(archive *)>(l.resolve(n))) to << f; };
        for (auto n : {"archive_read_support_filter_gzip", "archive_read_support_filter_bzip2", "archive_read_support_filter_xz", "archive_read_support_filter_lzma", "archive_read_support_filter_zstd", "archive_read_support_filter_lz4", "archive_read_support_filter_lzip", "archive_read_support_filter_compress"}) { add(kinds, n); add(raw, n); }
        for (auto n : {"archive_read_support_format_zip", "archive_read_support_format_7zip", "archive_read_support_format_rar", "archive_read_support_format_rar5", "archive_read_support_format_tar", "archive_read_support_format_gnutar", "archive_read_support_format_cab", "archive_read_support_format_cpio", "archive_read_support_format_iso9660", "archive_read_support_format_lha"}) add(kinds, n);
        add(raw, "archive_read_support_format_raw"); ok = all;
    }
};
Lib &lib() { static Lib l; return l; }
enum { Eof = 1, Ok = 0, Warn = -20 }; enum { Time = 4, SafeLinks = 0x100, NoDots = 0x200, NoAbsolute = 0x10000 };

const QRegularExpression &pattern() { static const QRegularExpression r("(\\.part\\d+\\.rar|\\.tar\\.(gz|bz2|xz|zst|lzma|lz|lz4|z)|\\.(zip|7z|rar|tar|tgz|tbz|tbz2|txz|tzst|tlz|gz|bz2|xz|zst|lzma|lz|lz4|cab|lha|lzh|cpio|iso))$", QRegularExpression::CaseInsensitiveOption); return r; }
QString stem(const QString &path) { const QString n = QFileInfo(path).fileName(); return QString(n).remove(pattern()); }
QStringList volumes(const QString &path) {   // archiwum RAR w częściach: zawsze od pierwszej
    static const QRegularExpression r("^(.*\\.part)(\\d+)(\\.rar)$", QRegularExpression::CaseInsensitiveOption); auto m = r.match(path); if (!m.hasMatch()) return {path}; QStringList l;
    for (int i = 1; i < 10000; i++) { const QString p = m.captured(1) + QString::number(i).rightJustified(m.captured(2).size(), '0') + m.captured(3); if (!QFileInfo::exists(p)) break; l << p; } return l.isEmpty() ? QStringList{path} : l;
}
QString decode(const char *s) {   // stare pliki ZIP mają polskie nazwy w kodowaniu DOS
    const QByteArray b(s); QStringDecoder u(QStringDecoder::Utf8); const QString t = u(b); if (!u.hasError()) return t; QStringDecoder d("IBM852"); return d.isValid() ? QString(d(b)) : QString::fromLatin1(b);
}

class Job : public QThread {
    Q_OBJECT
public:
    QString path, error, result, dir; std::atomic<bool> stop{false}; std::atomic<int> pct{0}; QByteArray pass; int asked = 0; std::function<bool(bool)> password;
    explicit Job(const QString &p) : path(p) {}
    ~Job() override { stop = true; wait(); }
protected:
    void run() override {
        const QFileInfo f(path); dir = f.absolutePath(); if (!lib().ok) { error = TR("Brakuje biblioteki libarchive (pakiet libarchive13t64)."); return; } if (!f.isFile() || !f.isReadable()) { error = TR("Nie można odczytać pliku."); return; }
        QByteArray tmp = QFile::encodeName(dir + "/.rozpakowywanie-XXXXXX"); if (!mkdtemp(tmp.data())) { error = TR("Nie można zapisywać w tym folderze: %1").arg(QString::fromLocal8Bit(strerror(errno))); return; }
        const QString t = QFile::decodeName(tmp); int n = 0; if (chdir(tmp) != 0) error = QString::fromLocal8Bit(strerror(errno)); else { n = unpack(volumes(f.absoluteFilePath()), false); if (n < 0 && !stop) { static const QRegularExpression one("\\.(gz|bz2|xz|zst|lzma|lz|lz4)$", QRegularExpression::CaseInsensitiveOption); if (one.match(path).hasMatch()) { error.clear(); n = unpack({f.absoluteFilePath()}, true); } } }
        if (error.isEmpty() && !stop && n <= 0) error = n < 0 ? TR("To nie jest archiwum albo jego format nie jest obsługiwany.") : TR("Archiwum jest puste."); if (chdir("/") != 0) {}
        if (error.isEmpty() && !stop) place(t); QDir(t).removeRecursively();
    }
private:
    static const char *ask(archive *, void *me) { auto j = static_cast<Job *>(me); if (j->stop || !j->password(j->asked++ > 0)) { j->stop = true; return nullptr; } return j->pass.constData(); }
    QString why(archive *a) { const char *s = lib().archive_error_string(a); const QString e = s ? QString::fromLocal8Bit(s) : QString(); return e.contains("ncrypt") && !stop ? TR("Archiwum jest zaszyfrowane w sposób, którego nie da się tu otworzyć. Użyj „Otwórz za pomocą”.") : TR("Archiwum jest uszkodzone albo niepełne.") + (e.isEmpty() ? QString() : "\n(" + e + ")"); }
    int unpack(const QStringList &files, bool raw) {   // -1: to nie archiwum; inaczej liczba rozpakowanych elementów
        auto &L = lib(); archive *a = L.archive_read_new(), *w = L.archive_write_disk_new(); struct End { Lib &L; archive *a, *w; ~End() { L.archive_write_free(w); L.archive_read_free(a); } } end{L, a, w};
        for (auto k : raw ? L.raw : L.kinds) k(a); L.archive_read_set_passphrase_callback(a, this, ask); L.archive_write_disk_set_options(w, Time | SafeLinks | NoDots | NoAbsolute);
        QList<QByteArray> names; qint64 total = 0; for (auto &p : files) { names << QFile::encodeName(p); total += QFileInfo(p).size(); } std::vector<const char *> c; for (auto &n : names) c.push_back(n.constData()); c.push_back(nullptr); if (L.archive_read_open_filenames(a, c.data(), 128 << 10) != Ok) return -1;
        int n = 0; qint64 since = 0; const QByteArray here = "."; for (;;) {
            archive_entry *e = nullptr; int r = L.archive_read_next_header(a, &e); if (stop) return n; if (r == Eof) break; if (r < Warn) { if (!n && L.archive_filter_bytes(a, -1) <= 0) return -1; const char *s = L.archive_error_string(a); if (!n && s && QByteArray(s).contains("Unrecognized")) return -1; error = why(a); return n; }
            const mode_t kind = L.archive_entry_filetype(e); if (kind != S_IFREG && kind != S_IFDIR && kind != S_IFLNK && !L.archive_entry_hardlink(e)) continue;   // urządzenia i kolejki pomijamy
            const char *s = L.archive_entry_pathname(e); QString p = raw ? stem(path) : s ? decode(s) : QString::fromUtf8(L.archive_entry_pathname_utf8(e)); while (p.startsWith('/') || p.startsWith("./")) p.remove(0, p.startsWith('/') ? 1 : 2); if (p.isEmpty() || p == ".") continue;
            if (p == "__MACOSX" || p.startsWith("__MACOSX/")) continue;   // metadane Findera
            if (p.split('/').contains("..")) { error = TR("Archiwum próbuje zapisać pliki poza swoim folderem, więc nie zostało rozpakowane."); return n; }
            if (const char *h = L.archive_entry_hardlink(e)) { QString q = decode(h); while (q.startsWith("./")) q.remove(0, 2); if (q.startsWith('/') || q.split('/').contains("..")) { error = TR("Archiwum próbuje zapisać pliki poza swoim folderem, więc nie zostało rozpakowane."); return n; } L.archive_entry_set_hardlink(e, q.toUtf8().constData()); }
            L.archive_entry_set_pathname(e, p.toUtf8().constData()); L.archive_entry_set_perm(e, raw ? 0644 : kind == S_IFDIR ? (L.archive_entry_perm(e) & 0777) | 0700 : (L.archive_entry_perm(e) & 0777) | 0600);
            if (L.archive_write_header(w, e) < Warn) { error = TR("Nie można zapisać „%1”: %2").arg(p, QString::fromLocal8Bit(L.archive_error_string(w))); return n; }
            const void *b; size_t len; qint64 at; while ((r = L.archive_read_data_block(a, &b, &len, &at)) != Eof) {
                if (stop) return n; if (r < Warn) { error = why(a); return n; } if (L.archive_write_data_block(w, b, len, at) < Warn) { error = TR("Nie można zapisać „%1”: %2").arg(p, QString::fromLocal8Bit(L.archive_error_string(w))); return n; }
                since += qint64(len); if (since > (32 << 20)) { since = 0; if (QStorageInfo i(here); i.isValid() && i.bytesAvailable() < (256 << 20)) { error = TR("Na dysku kończy się miejsce."); return n; } }
                if (total > 0) pct = int(qBound(qint64(0), L.archive_filter_bytes(a, -1) * 100 / total, qint64(100)));
            }
            if (L.archive_write_finish_entry(w) < Warn) { error = TR("Nie można zapisać „%1”: %2").arg(p, QString::fromLocal8Bit(L.archive_error_string(w))); return n; } n++;
        }
        if (L.archive_write_close(w) < Warn) error = QString::fromLocal8Bit(L.archive_error_string(w)); return n;
    }
    void place(const QString &t) {   // jeden element na wierzchu trafia prosto do folderu, kilka dostaje własny folder o nazwie archiwum
        const auto top = QDir(t).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot); if (top.isEmpty()) { error = TR("Archiwum jest puste."); return; } const bool one = top.size() == 1 && !top[0].fileName().startsWith('.');
        const QString from = one ? top[0].filePath() : t; const bool folder = !one || (top[0].isDir() && !top[0].isSymLink()); QString name = one ? top[0].fileName() : stem(path); if (name.isEmpty() || name.startsWith('.')) name = TR("Rozpakowane");
        if (!one) { const mode_t m = umask(0); umask(m); ::chmod(QFile::encodeName(t).constData(), 0777 & ~m); }
        const int dot = folder ? -1 : int(name.lastIndexOf('.')); const QString base = dot > 0 ? name.left(dot) : name, ext = dot > 0 ? name.mid(dot) : QString();
        for (int i = 1; i < 10000; i++) { const QString to = dir + "/" + (i == 1 ? name : QString("%1 (%2)%3").arg(base).arg(i).arg(ext)); const QByteArray a = QFile::encodeName(from), b = QFile::encodeName(to); if (!syscall(SYS_renameat2, AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), 1u /* NOREPLACE */)) { result = to; return; }
            if (errno == EEXIST || errno == ENOTEMPTY) continue; if (errno == EINVAL || errno == ENOSYS) { struct stat st; if (!lstat(b.constData(), &st)) continue; if (!::rename(a.constData(), b.constData())) { result = to; return; } } error = QString::fromLocal8Bit(strerror(errno)); return; }
        error = TR("Nie można utworzyć folderu. Odmowa dostępu.");
    }
};
}

bool isArchive(const QString &path) { return pattern().match(path).hasMatch() && QFileInfo(path).isFile(); }
void extractHere(const QStringList &files) {   // osobny proces: zamknięcie Eksploratora nie przerywa rozpakowywania
    static QElapsedTimer t; static QStringList last; if (files.isEmpty() || (files == last && t.isValid() && t.elapsed() < 1000)) return; last = files; t.start(); QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList{"extract"} + files);   // przypadkowy dwuklik liczy się raz
}
void extractMenu(QMenu *m, const QStringList &files) {
    if (files.isEmpty()) return; for (auto &f : files) if (!isArchive(f)) return; m->addAction(TR("&Rozpakuj tutaj"), m, [files] { extractHere(files); });
}
int extractMain(const QStringList &a) {
    QStringList files, bad; for (auto p : a) { if (p.startsWith("file://")) p = QUrl(p).toLocalFile(); p = QFileInfo(p).absoluteFilePath(); const QString first = volumes(p)[0]; if (!files.contains(first)) files << first; } if (files.isEmpty()) { qWarning("rosway extract PLIK…"); return 2; }
    QDialog d; d.setWindowTitle(TR("Rozpakowywanie")); d.setWindowIcon(icon("shell4")); auto v = new QVBoxLayout(&d); v->setContentsMargins(16, 14, 16, 14); v->setSpacing(10); auto l = new QLabel, sub = new QLabel; auto bar = new QProgressBar; bar->setRange(0, 100); auto no = new QPushButton(TR("Anuluj")); v->addWidget(l); v->addWidget(bar); auto h = new QHBoxLayout; h->addWidget(sub, 1); h->addWidget(no); v->addLayout(h); d.setFixedWidth(400); bool cancel = false;
    for (int i = 0; i < files.size() && !cancel; i++) {
        Job j(files[i]); l->setText(d.fontMetrics().elidedText(QFileInfo(files[i]).fileName(), Qt::ElideMiddle, 360)); sub->setText(files.size() > 1 ? TR("Archiwum %1 z %2").arg(i + 1).arg(files.size()) : QString()); bar->setValue(0); QEventLoop loop; QTimer t, late; late.setSingleShot(true); QObject::connect(&late, &QTimer::timeout, &d, [&] { d.show(); }); if (!d.isVisible()) late.start(500);   // małe archiwa rozpakowują się bez okna
        j.password = [&](bool again) { bool ok = false; QMetaObject::invokeMethod(&d, [&] { late.stop(); const QString s = QInputDialog::getText(d.isVisible() ? &d : nullptr, TR("Rozpakowywanie"), (again ? TR("Nieprawidłowe hasło.") + "\n" : QString()) + TR("Archiwum „%1” wymaga hasła:").arg(QFileInfo(files[i]).fileName()), QLineEdit::Password, {}, &ok); j.pass = s.toUtf8(); if (!d.isVisible()) late.start(500); }, Qt::BlockingQueuedConnection); return ok; };
        auto halt = [&] { cancel = true; j.stop = true; no->setEnabled(false); }; auto c1 = QObject::connect(no, &QPushButton::clicked, &d, halt), c2 = QObject::connect(&d, &QDialog::rejected, &d, halt); QObject::connect(&t, &QTimer::timeout, &d, [&] { bar->setValue(j.pct); }); t.start(100); QObject::connect(&j, &QThread::finished, &loop, &QEventLoop::quit); j.start(); loop.exec(); j.wait(); late.stop(); QObject::disconnect(c1); QObject::disconnect(c2);
        if (!j.error.isEmpty() && !j.stop) bad << QFileInfo(files[i]).fileName() + ":\n" + j.error;
    }
    d.hide(); if (!bad.isEmpty()) { QMessageBox::critical(nullptr, TR("Rozpakowywanie"), bad.join("\n\n")); return 1; } return cancel ? 1 : 0;
}
#include "extract.moc"
