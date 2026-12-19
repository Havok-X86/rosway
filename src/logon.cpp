// Ekran logowania na wzór dll/win32/msgina z ReactOS: okno powitalne (dowolny klawisz) i okno „Logowanie do systemu”.
// Działa jako greeter dla greetd (protokół JSON przez gniazdo $GREETD_SOCK) w osobnej sesji labwc.
#include "ros.h"
#include <LayerShellQt/Window>
#include <QLocalSocket>
#include <pwd.h>
using namespace ros;
using LW = LayerShellQt::Window;

namespace {
class Greetd {
    QLocalSocket s;
    bool need(qint64 n) { while (s.bytesAvailable() < n) if (!s.waitForReadyRead(60000)) return false; return true; }
public:
    bool open() { s.connectToServer(qEnvironmentVariable("GREETD_SOCK")); return s.waitForConnected(3000); }
    QJsonObject call(const QJsonObject &o) {
        QByteArray b = QJsonDocument(o).toJson(QJsonDocument::Compact); quint32 n = b.size();
        s.write(reinterpret_cast<const char *>(&n), 4); s.write(b); s.flush();
        if (!need(4)) return {{"type", "error"}, {"description", TR("brak odpowiedzi usługi logowania")}};
        quint32 m; s.read(reinterpret_cast<char *>(&m), 4);
        if (!need(m)) return {{"type", "error"}, {"description", TR("przerwana odpowiedź usługi logowania")}};
        return QJsonDocument::fromJson(s.read(m)).object();
    }
};

// true: sesja zaakceptowana, greeter ma się zakończyć
bool authenticate(const QString &user, const QString &pw, QString &err) {
    Greetd g; if (!g.open()) { err = TR("Brak połączenia z usługą logowania (greetd)."); return false; }
    QJsonObject r = g.call({{"type", "create_session"}, {"username", user}});
    for (int i = 0; i < 6 && r["type"] == "auth_message"; i++) {
        QString t = r["auth_message_type"].toString();
        r = g.call({{"type", "post_auth_message_response"}, {"response", t == "secret" || t == "visible" ? QJsonValue(pw) : QJsonValue()}});
    }
    if (r["type"] == "success") {
        r = g.call({{"type", "start_session"}, {"cmd", QJsonArray{"/usr/local/bin/rosway-session"}}, {"env", QJsonArray{"ROSWAY_FROM_LOGON=1"}}});
        if (r["type"] == "success") return true;
    }
    g.call({{"type", "cancel_session"}});
    err = r["error_type"] == "auth_error" || r["type"] == "auth_message" ? str("msgina", "IDS_LOGONWRONGUSERORPWD") : r["description"].toString();
    if (err.isEmpty()) err = str("msgina", "IDS_LOGONWRONGUSERORPWD");
    return false;
}

}   // namespace

QColor logonBackground() {   // kolor pulpitu logowania: COLOR_BACKGROUND bieżącego schematu klasycznego
    QFile f(dataDir() + "/classic.json"); f.open(QIODevice::ReadOnly);
    auto a = QJsonDocument::fromJson(f.readAll()).array(); int n = Theme::get().classic() ? Theme::get().scheme() : 0; if (Theme::get().materia()) return Theme::get().sys("background");
    QColor c(a.at(n)["colors"]["COLOR_BACKGROUND"].toString()); return c.isValid() ? c : QColor("#3a6ea5");
}

// okno stanu z msgina (IDD_STATUS, „Czekaj...”): logo, przesuwający się pasek i komunikat; bez ramki, wspólne dla ekranu logowania i pulpitu
QWidget *logonStatus(QWidget *parent, const QString &text) {
    struct Bar : QWidget {
        QPixmap px; int off = 0;
        Bar(QWidget *p, int w) : QWidget(p), px(bmp("msginaline").scaled(w, 5)) { auto t = new QTimer(this); connect(t, &QTimer::timeout, this, [this] { off = (off + 4) % qMax(1, width()); update(); }); t->start(30); }
        void paintEvent(QPaintEvent *) override { QPainter p(this); p.drawPixmap(off, 0, px); p.drawPixmap(off - px.width(), 0, px); }
    };
    auto f = new QFrame(parent); f->setFrameStyle(QFrame::Panel | QFrame::Raised); f->setLineWidth(2); f->setAutoFillBackground(true); f->setBackgroundRole(QPalette::Window);
    auto in = new QWidget(f); fill(in, "msgina", "IDD_STATUS"); QSize s = dialogSize("msgina", "IDD_STATUS"); in->setFixedSize(s); in->move(2, 2); f->setFixedSize(s + QSize(4, 4));
    QPixmap logo = bmp("msginareactos").scaledToWidth(s.width(), Qt::SmoothTransformation);
    if (auto l = in->findChild<QLabel *>("IDC_ROSLOGO")) { l->setPixmap(logo); l->setGeometry(0, 0, logo.width(), logo.height()); }
    if (auto old = in->findChild<QWidget *>("IDC_BAR")) old->hide();
    auto bar = new Bar(in, s.width()); bar->setGeometry(0, logo.height(), s.width(), 5); bar->raise();
    if (auto l = in->findChild<QLabel *>("IDC_STATUS_MESSAGE")) { l->setText(text); l->setGeometry(l->x(), logo.height() + 14, s.width() - 2 * l->x(), 18); }
    return f;
}
namespace {

void banner(Dialog &d) {    // logo ReactOS i pasek pod nim (IDC_ROSLOGO, IDC_BAR)
    d.setFixedSize(d.size());
    QPixmap logo = bmp("msginareactos").scaledToWidth(d.width(), Qt::SmoothTransformation);
    if (auto l = d.get<QLabel>("IDC_ROSLOGO")) { l->setPixmap(logo); l->setGeometry(0, 0, logo.width(), logo.height()); }
    if (auto l = d.get<QLabel>("IDC_BAR")) { l->setPixmap(bmp("msginaline").scaled(d.width(), 5)); l->setGeometry(0, logo.height(), d.width(), 5); l->raise(); }
}

QString defaultUser() {
    QString last = cfg().value("logon/lastUser").toString(); if (!last.isEmpty() && getpwnam(last.toLocal8Bit())) return last;
    setpwent(); QString u; while (auto p = getpwent()) if (p->pw_uid >= 1000 && p->pw_uid < 60000) { u = p->pw_name; break; } endpwent(); return u;
}

class Welcome : public Dialog {
public:
    Welcome(QWidget *p) : Dialog("msgina", "IDD_WELCOME", p) {
        banner(*this);
        for (auto l : findChildren<QLabel *>()) {
            if (l->size() == QSize(32, 32)) l->setPixmap(icon("msgina109").pixmap(32));
            if (l->text().contains("Ctrl-Alt-Del")) l->setText(TR("Naciśnij dowolny klawisz, aby rozpocząć."));
        }
        setFocusPolicy(Qt::StrongFocus);
    }
    // w miejsce Ctrl+Alt+Del: dowolny klawisz (oprócz samych modyfikatorów) albo kliknięcie
    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) { case Qt::Key_Shift: case Qt::Key_Control: case Qt::Key_Alt: case Qt::Key_Meta: case Qt::Key_AltGr: case Qt::Key_Super_L: case Qt::Key_Super_R: return; }
        accept();
    }
    void mousePressEvent(QMouseEvent *) override { accept(); }
    void closeEvent(QCloseEvent *e) override { e->ignore(); }
};
}

int logonMain() {
    QWidget bg; bg.setWindowTitle(TR("Logowanie")); QPalette pal; pal.setColor(QPalette::Window, logonBackground()); bg.setPalette(pal); bg.setAutoFillBackground(true);
    bg.winId(); auto ls = LW::get(bg.windowHandle()); ls->setLayer(LW::LayerBackground); ls->setScope("logon-background");
    ls->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight)); ls->setExclusiveZone(-1); ls->setKeyboardInteractivity(LW::KeyboardInteractivityNone);
    bg.show();
    bool cad = !QFile::exists("/etc/rosway/logon-no-welcome");
    QTimer::singleShot(0, [cad, &bg] {
        for (bool welcome = cad;;) {
            if (welcome) { Welcome w(nullptr); w.exec(); }
            Dialog d("msgina", "IDD_LOGON"); banner(d);
            auto user = d.get<QLineEdit>("IDC_LOGON_USERNAME"), pw = d.get<QLineEdit>("IDC_LOGON_PASSWORD"); auto dom = d.get<QComboBox>("IDC_LOGON_DOMAIN");
            pw->setEchoMode(QLineEdit::Password); dom->addItem(QSysInfo::machineHostName()); user->setText(defaultUser());
            (user->text().isEmpty() ? user : pw)->setFocus();
            bool shut = false; d.press("IDC_LOGON_SHUTDOWN", [&] { shut = true; d.reject(); });
            d.press("IDOK", [&] {
                QString err; QApplication::setOverrideCursor(Qt::WaitCursor); d.setEnabled(false);
                bool ok = authenticate(user->text().trimmed(), pw->text(), err);
                QApplication::restoreOverrideCursor(); d.setEnabled(true);
                if (ok) {
                    cfg().setValue("logon/lastUser", user->text().trimmed()); cfg().sync(); d.accept();
                    // jak w ReactOS: okno stanu na tle logowania, potem greetd uruchamia sesję
                    auto st = logonStatus(&bg, str("winlogon", "IDS_LOADINGYOURPERSONALSETTINGS")); st->move((bg.width() - st->width()) / 2, (bg.height() - st->height()) / 2); st->show();
                    QTimer::singleShot(900, qApp, [] { qApp->exit(0); }); return;
                }
                QMessageBox::warning(&d, str("msgina", "IDS_LOGONTITLE"), err); pw->clear(); pw->setFocus();
            });
            int r = d.exec();
            if (r == QDialog::Accepted) return;
            if (shut) { shutdownDialog(true); welcome = false; continue; }
            welcome = cad;
        }
    });
    return qApp->exec();
}
