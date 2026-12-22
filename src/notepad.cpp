// Notatnik (menu, okna i teksty z base/applications/notepad).
#include "ros.h"
#include <QStringConverter>
using namespace ros;
static QString S(const char *id) { return str("notepad", id); }
class Notepad : public QMainWindow {
public:
    QPlainTextEdit *e = new QPlainTextEdit; QString file; Menus x; QLabel *pos = new QLabel, *enc = new QLabel, *eol = new QLabel; bool crlf = false, bom = false, latin = false, u16 = false, u16be = false; QString find; bool cs = false; QDialog *fd = nullptr;
    Notepad() {
        setCentralWidget(e); resize(620, 440); e->setFrameShape(QFrame::NoFrame); QFont f; f.fromString(cfg().value("notepad/font", QFont("Lucida Console", 10).toString()).toString()); e->setFont(f);
        x.build(menuBar(), "notepad", "MAIN_MENU"); x.on("CMD_NEW", [this] { if (ask()) { file.clear(); e->clear(); title(); } }); x.on("CMD_NEW_WINDOW", [] { launch("notepad"); })->setText(TR("Nowe &okno")); x.on("CMD_OPEN", [this] { if (!ask()) return; QString f = QFileDialog::getOpenFileName(this, {}, dir(), S("STRING_TEXT_FILES_TXT") + ";;" + TR("Wszystkie pliki (*)")); if (!f.isEmpty()) load(f); });
        x.on("CMD_SAVE", [this] { save(); }); x.on("CMD_SAVE_AS", [this] { saveAs(); }); x.on("CMD_PRINT", [this] { appPrintText(this, e->toPlainText(), e->font(), file.isEmpty() ? QString() : QFileInfo(file).fileName()); }); x.on("CMD_PAGE_SETUP", [this] { appPageSetup(this); }); x.on("CMD_EXIT", [this] { close(); });
        x.on("CMD_UNDO", [this] { e->undo(); }); x.on("CMD_CUT", [this] { e->cut(); }); x.on("CMD_COPY", [this] { e->copy(); }); x.on("CMD_PASTE", [this] { e->paste(); }); x.on("CMD_DELETE", [this] { auto c = e->textCursor(); c.hasSelection() ? c.removeSelectedText() : c.deleteChar(); }); x.on("CMD_SELECT_ALL", [this] { e->selectAll(); });
        x.on("CMD_TIME_DATE", [this] { e->insertPlainText(QDateTime::currentDateTime().toString("HH:mm yyyy-MM-dd")); }); x.on("CMD_SEARCH", [this] { finder(false); }); x.on("CMD_REPLACE", [this] { finder(true); }); x.on("CMD_SEARCH_NEXT", [this] { find.isEmpty() ? finder(false) : void(next(false)); });
        x.on("CMD_GOTO", [this] { bool ok; int n = QInputDialog::getInt(this, TR("Przejdź do wiersza"), TR("Numer wiersza:"), e->textCursor().blockNumber() + 1, 1, e->blockCount(), 1, &ok); if (ok) e->setTextCursor(QTextCursor(e->document()->findBlockByNumber(n - 1))); });
        bool wr = cfg().value("notepad/wrap", false).toBool(), sb = cfg().value("notepad/status", true).toBool(); auto wrap = [this](bool b) { e->setLineWrapMode(b ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap); cfg().setValue("notepad/wrap", b); }; wrap(wr); x.toggle("CMD_WRAP", wr, wrap); x.toggle("CMD_STATUSBAR", sb, [this](bool b) { statusBar()->setVisible(b); cfg().setValue("notepad/status", b); }); statusBar()->setVisible(sb);
        x.on("CMD_FONT", [this] { bool ok; QFont f = QFontDialog::getFont(&ok, e->font(), this); if (ok) { e->setFont(f); cfg().setValue("notepad/font", f.toString()); } }); x.on("CMD_HELP_ABOUT_NOTEPAD", [this] { about(this, S("STRING_NOTEPAD"), icon("notepad"), S("STRING_NOTEPAD_AUTHORS").trimmed()); });
        for (auto l : {pos, eol, enc}) { l->setMinimumWidth(120); statusBar()->addPermanentWidget(l); } connect(e, &QPlainTextEdit::cursorPositionChanged, this, [this] { status(); }); connect(e->document(), &QTextDocument::modificationChanged, this, [this] { title(); }); title(); status();
    }
    QString dir() { return file.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(file).path(); }
    void title() { setWindowTitle(QString("%1%2 - %3").arg(e->document()->isModified() ? "*" : "", file.isEmpty() ? S("STRING_UNTITLED") : QFileInfo(file).fileName(), S("STRING_NOTEPAD"))); }
    void status() { auto c = e->textCursor(); pos->setText(S("STRING_LINE_COLUMN").replace("%d", "%1").replace(QRegularExpression("%1$"), "%2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1)); eol->setText(S(crlf ? "STRING_CRLF" : "STRING_LF")); enc->setText(u16be ? S("STRING_UNICODE_BE") : u16 ? S("STRING_UNICODE") : latin ? "ISO-8859-1" : bom ? TR("UTF-8 z BOM") : "UTF-8"); }
    void load(const QString &p) {
        QFile f(p); if (!f.exists()) { if (QMessageBox::question(this, S("STRING_NOTEPAD"), S("STRING_DOESNOTEXIST").replace("%s", p)) == QMessageBox::Yes) { file = p; title(); } return; }
        if (f.size() > 100 << 20) { QMessageBox::warning(this, S("STRING_NOTEPAD"), S("STRING_TOOLARGE").replace("%s", p)); return; } if (!f.open(QIODevice::ReadOnly)) { QMessageBox::critical(this, S("STRING_ERROR"), f.errorString()); return; }
        QByteArray b = f.readAll(); bom = b.startsWith("\xEF\xBB\xBF"); u16 = b.startsWith("\xFF\xFE"); u16be = b.startsWith("\xFE\xFF"); QStringDecoder d(u16 ? QStringDecoder::Utf16LE : u16be ? QStringDecoder::Utf16BE : QStringDecoder::Utf8); QString t = d(b); latin = d.hasError(); if (latin) t = QString::fromLatin1(b);
        crlf = t.contains("\r\n"); t.replace("\r\n", "\n"); e->setPlainText(t); file = QFileInfo(p).absoluteFilePath(); e->document()->setModified(false); title(); status();
    }
    bool save() {
        if (file.isEmpty()) return saveAs(); QString t = e->toPlainText(); if (crlf) t.replace("\n", "\r\n"); QSaveFile f(file); f.setDirectWriteFallback(true); if (latin) for (QChar c : t) if (c.unicode() > 255) { latin = false; break; }
        QStringEncoder en(u16 ? QStringConverter::Utf16LE : u16be ? QStringConverter::Utf16BE : latin ? QStringConverter::Latin1 : QStringConverter::Utf8, bom || u16 || u16be ? QStringConverter::Flag::WriteBom : QStringConverter::Flag::Default);
        if (!f.open(QIODevice::WriteOnly) || f.write(en(t)) < 0 || !f.commit()) { QMessageBox::critical(this, S("STRING_ERROR"), f.errorString()); return false; } e->document()->setModified(false); title(); status(); return true;
    }
    bool saveAs() { QString f = QFileDialog::getSaveFileName(this, {}, file.isEmpty() ? dir() + "/" + S("STRING_UNTITLED") + ".txt" : file, S("STRING_TEXT_FILES_TXT") + TR(";;Wszystkie pliki (*)")); if (f.isEmpty()) return false; file = f; return save(); }
    bool ask() { if (!e->document()->isModified()) return true; auto r = QMessageBox::warning(this, S("STRING_NOTEPAD"), S("STRING_NOTSAVED").replace("%s", file.isEmpty() ? S("STRING_UNTITLED") : file), QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel); return r == QMessageBox::Yes ? save() : r == QMessageBox::No; }
    void closeEvent(QCloseEvent *v) override { ask() ? v->accept() : v->ignore(); }
    bool next(bool up, bool quiet = false) { QTextDocument::FindFlags f; if (up) f |= QTextDocument::FindBackward; if (cs) f |= QTextDocument::FindCaseSensitively; if (e->find(find, f)) return true; if (!quiet) QMessageBox::information(this, S("STRING_NOTEPAD"), S("STRING_CANNOTFIND").replace("%s", find)); return false; }
    void finder(bool rep) {
        delete fd; fd = new QDialog(this); fd->setWindowTitle(rep ? TR("Zamienianie") : TR("Znajdowanie")); auto g = new QGridLayout(fd); auto a = new QLineEdit(e->textCursor().hasSelection() ? e->textCursor().selectedText() : find), b = new QLineEdit; g->addWidget(new QLabel(TR("Znajdź:")), 0, 0); g->addWidget(a, 0, 1); if (rep) { g->addWidget(new QLabel(TR("Zamień na:")), 1, 0); g->addWidget(b, 1, 1); } a->setMinimumWidth(220); a->selectAll();
        auto c = new QCheckBox(TR("&Uwzględniaj wielkość liter")), u = new QCheckBox(TR("Szukaj w &górę")); c->setChecked(cs); g->addWidget(c, 2, 0, 1, 2); g->addWidget(u, 3, 0, 1, 2); auto set = [=, this] { find = a->text(); cs = c->isChecked(); return !find.isEmpty(); }; int r = 0; auto bt = [&](const QString &t, std::function<void()> f) { auto p = new QPushButton(t); g->addWidget(p, r++, 2); connect(p, &QPushButton::clicked, fd, [f] { f(); }); return p; };
        bt(TR("Znajdź &następny"), [=, this] { if (set()) next(u->isChecked()); })->setDefault(true); auto one = [=, this] { auto t = e->textCursor(); if (t.hasSelection() && t.selectedText().compare(find, cs ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0) t.insertText(b->text()); };
        if (rep) { bt(TR("Za&mień"), [=, this] { if (set()) { one(); next(false); } }); bt(TR("Zamień &wszystko"), [=, this] { if (!set()) return; int n = 0; auto t = e->textCursor(); t.beginEditBlock(); e->moveCursor(QTextCursor::Start); while (next(false, true)) { one(); n++; } t.endEditBlock(); statusBar()->showMessage(QString(TR("Zamieniono: %1")).arg(n), 4000); }); } bt(TR("Anuluj"), [this] { fd->close(); }); fd->show();
    }
};
int notepadMain(const QStringList &a) { Notepad n; n.show(); if (!a.isEmpty()) n.load(a[0].startsWith("file://") ? QUrl(a[0]).toLocalFile() : a[0]); return qApp->exec(); }
