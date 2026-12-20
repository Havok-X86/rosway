// Regulacja głośności (układ z base/applications/sndvol32) na PipeWire.
// Kanał główny = wybrane urządzenie (głośnik albo mikrofon), dalsze kolumny = programy, które grają (albo nagrywają).
// Stan z pw-dump; zmiany przez wpctl (głośność, wyciszenie, urządzenie domyślne) i pw-cli (balans, czyli różne kanały).
#include "ros.h"
#include <cmath>
using namespace ros;

namespace {
struct Node {
    int id = 0; QString cls, name, desc, app, icon, binary; QStringList pos; QList<double> ch; bool mute = false;
    bool sink() const { return cls == "Audio/Sink"; } bool source() const { return cls == "Audio/Source"; }
    // wpctl pokazuje głośność w skali sześciennej (jak suwaki pavucontrol), pw-dump podaje liniową
    double vol() const { double m = 0; for (double v : ch) m = qMax(m, v); return std::cbrt(m); }
    double balance() const {   // -1 = tylko lewy, 1 = tylko prawy
        double l = 0, r = 0; for (int i = 0; i < ch.size(); i++) { QString p = pos.value(i); if (p.endsWith('L')) l = qMax(l, std::cbrt(ch[i])); else if (p.endsWith('R')) r = qMax(r, std::cbrt(ch[i])); }
        if (l <= 0 && r <= 0) return 0; if (qFuzzyCompare(l, r)) return 0; return r < l ? -(1 - r / l) : 1 - l / r;
    }
    bool stereo() const { return pos.contains("FL") && pos.contains("FR"); }
    QString title() const { return !app.isEmpty() ? app : !desc.isEmpty() ? desc : name; }
};
struct Graph { QList<Node> nodes; QString defSink, defSource; QString key; };

Graph readGraph(const QByteArray &json) {
    Graph g; const QJsonArray all = QJsonDocument::fromJson(json).array();
    for (const auto &v : all) {
        QJsonObject o = v.toObject(); QString type = o["type"].toString();
        if (type == "PipeWire:Interface:Metadata" && o["props"].toObject()["metadata.name"] == "default") {
            for (const auto &m : o["metadata"].toArray()) {
                QJsonObject e = m.toObject(); QString n = e["value"].toObject()["name"].toString();
                if (e["key"] == "default.audio.sink") g.defSink = n; if (e["key"] == "default.audio.source") g.defSource = n;
            }
            continue;
        }
        if (type != "PipeWire:Interface:Node") continue;
        QJsonObject info = o["info"].toObject(), p = info["props"].toObject(); Node n; n.id = o["id"].toInt(); n.cls = p["media.class"].toString();
        if (n.cls != "Audio/Sink" && n.cls != "Audio/Source" && n.cls != "Stream/Output/Audio" && n.cls != "Stream/Input/Audio") continue;   // bez */Internal (Bluetooth) i wideo
        if (p["stream.monitor"].toBool() || p["node.virtual"].toBool() && n.cls.startsWith("Stream")) continue;                            // podglądy poziomu innych mikserów
        n.name = p["node.name"].toString(); n.desc = p["node.description"].toString(); n.binary = p["application.process.binary"].toString();
        n.app = n.cls.startsWith("Stream") ? p["application.name"].toString() : QString(); n.icon = p["application.icon-name"].toString();
        for (const auto &pr : info["params"].toObject()["Props"].toArray()) {
            QJsonObject x = pr.toObject(); if (!x.contains("channelVolumes")) continue;
            for (const auto &c : x["channelVolumes"].toArray()) n.ch << c.toDouble();
            for (const auto &c : x["channelMap"].toArray()) n.pos << c.toString();
            n.mute = x["mute"].toBool(); break;
        }
        if (n.ch.isEmpty()) continue;
        g.nodes << n; g.key += QString("%1:%2:%3;").arg(n.id).arg(n.cls, n.title());
    }
    g.key += g.defSink + "|" + g.defSource;
    return g;
}
Graph graphNow() { QProcess p; p.start("pw-dump", {}); p.waitForFinished(1500); return readGraph(p.readAllStandardOutput()); }

void setMute(int id, bool m) { QProcess::startDetached("wpctl", {"set-mute", QString::number(id), m ? "1" : "0"}); }
void setVolume(const Node &n, double v, double b) {   // v w skali wpctl (0–1), b od -1 do 1
    if (qAbs(b) < 0.02) { QProcess::startDetached("wpctl", {"set-volume", QString::number(n.id), QString::number(v, 'f', 3)}); return; }
    QStringList c; for (int i = 0; i < n.ch.size(); i++) {
        QString p = n.pos.value(i); double x = v; if (p.endsWith('L') && b > 0) x = v * (1 - b); if (p.endsWith('R') && b < 0) x = v * (1 + b);
        c << QString::number(x * x * x, 'f', 6);
    }
    QProcess::startDetached("pw-cli", {"set-param", QString::number(n.id), "Props", "{ channelVolumes: [ " + c.join(", ") + " ] }"});
}
void setDefault(int id) { QProcess::startDetached("wpctl", {"set-default", QString::number(id)}); }

QIcon streamIcon(const Node &n) {
    for (const QString &c : {n.icon, n.binary, n.app.toLower()}) if (!c.isEmpty()) { QIcon i = entryIcon(c); if (!i.isNull() && !i.availableSizes().isEmpty()) return i; }
    return icon("sndvol32");
}

// ---- kolumna miksera: IDD_NORMAL_MASTER albo IDD_NORMAL_LINE
class Line : public QWidget {
public:
    Node n; QSlider *vol, *bal; QCheckBox *mute; QLabel *name; qint64 touched = 0; bool busy = false;
    Line(const Node &node, bool master, QWidget *p) : QWidget(p), n(node) {
        const char *id = master ? "IDD_NORMAL_MASTER" : "IDD_NORMAL_LINE"; fill(this, "sndvol32", id); QSize s = dialogSize("sndvol32", id);
        auto adv = findChild<QWidget *>("IDC_LINE_ADVANCED"); adv->hide(); setFixedSize(s.width(), adv->geometry().top());
        name = findChild<QLabel *>("IDC_LINE_NAME"); vol = findChild<QSlider *>("IDC_LINE_SLIDER_VERT"); bal = findChild<QSlider *>("IDC_LINE_SLIDER_HORZ"); mute = findChild<QCheckBox *>("IDC_LINE_SWITCH");
        if (auto sep = findChild<QLabel *>("IDC_LINE_SEP")) { sep->setFrameStyle(QFrame::VLine | QFrame::Sunken); sep->setFixedHeight(height() - sep->y()); sep->move(width() - 2, sep->y()); }
        for (auto l : findChildren<QLabel *>()) if (l->text().isEmpty() && l->size() == QSize(32, 32)) {   // ikony głośników przy balansie
            bool left = l->x() < bal->x(); l->setPixmap(icon(left ? "sndvol32_left" : "sndvol32_right").pixmap(16)); l->resize(16, 16); l->move(l->x(), bal->y() + (bal->height() - 16) / 2);
        }
        vol->setRange(0, 100); vol->setPageStep(10); vol->setTickPosition(QSlider::TicksBothSides); vol->setTickInterval(10);
        bal->setRange(-100, 100); bal->setPageStep(20); bal->setTickPosition(QSlider::TicksBelow); bal->setTickInterval(100);
        if (!master) { name->setText(name->fontMetrics().elidedText(n.title(), Qt::ElideRight, name->width())); name->setToolTip(n.title()); }
        auto apply = [this] { if (busy) return; touched = QDateTime::currentMSecsSinceEpoch(); setVolume(n, vol->value() / 100.0, n.stereo() ? bal->value() / 100.0 : 0); };
        connect(vol, &QSlider::valueChanged, this, apply); connect(bal, &QSlider::valueChanged, this, apply);
        connect(bal, &QSlider::sliderReleased, this, [this] { if (qAbs(bal->value()) < 8) bal->setValue(0); });   // przyciąga do środka
        connect(mute, &QCheckBox::toggled, this, [this](bool m) { if (busy) return; touched = QDateTime::currentMSecsSinceEpoch(); setMute(n.id, m); });
        connect(vol, &QSlider::sliderReleased, this, [this] { if (n.sink()) playSound("ReactOS_Notify.wav"); });
        show(n);
    }
    void show(const Node &x) {
        n = x; if (vol->isSliderDown() || bal->isSliderDown() || QDateTime::currentMSecsSinceEpoch() - touched < 1500) return;   // nie skacze pod palcem
        busy = true; vol->setValue(qRound(qMin(1.0, n.vol()) * 100)); bal->setValue(qRound(n.balance() * 100)); bal->setEnabled(n.stereo()); mute->setChecked(n.mute); busy = false;
    }
};

class Mixer : public QMainWindow {
public:
    bool rec; QHBoxLayout *row; QList<Line *> lines; QString key = "-"; QProcess dump; QLabel *status; QWidget *none = nullptr;
    explicit Mixer(bool recording) : rec(recording) {
        setWindowTitle(str("sndvol32", "IDS_SNDVOL32")); setWindowIcon(icon("sndvol32"));
        Menus m; m.build(menuBar(), "sndvol32", "IDM_MAINMENU");
        m.on("IDM_PROPERTIES", [this] { properties(); }); m.on("IDM_EXIT", [this] { close(); });
        m.on("IDM_ABOUT", [this] { about(this, windowTitle(), icon("sndvol32")); });
        auto c = new QWidget; row = new QHBoxLayout(c); row->setContentsMargins(4, 4, 4, 4); row->setSpacing(0); row->setSizeConstraint(QLayout::SetFixedSize); setCentralWidget(c);
        status = new QLabel; statusBar()->addWidget(status, 1); statusBar()->setSizeGripEnabled(false);
        layout()->setSizeConstraint(QLayout::SetFixedSize);
        connect(&dump, &QProcess::finished, this, [this] { update(readGraph(dump.readAllStandardOutput())); });
        auto t = new QTimer(this); connect(t, &QTimer::timeout, this, [this] { if (dump.state() == QProcess::NotRunning) dump.start("pw-dump", {}); }); t->start(700);
        update(graphNow());
    }
    QStringList hidden() const { return cfg().value(rec ? "sndvol/hiddenRec" : "sndvol/hidden").toStringList(); }
    void update(const Graph &g) {
        QString def = rec ? g.defSource : g.defSink; const Node *dev = nullptr; QList<Node> apps;
        for (const auto &n : g.nodes) {
            if ((rec ? n.source() : n.sink()) && n.name == def) dev = &n;
            if (n.cls == (rec ? "Stream/Input/Audio" : "Stream/Output/Audio") && !hidden().contains(n.title())) apps << n;
        }
        QString k = (dev ? dev->name : QString()) + "|"; for (const auto &a : apps) k += QString::number(a.id) + ";";
        if (k != key) {   // nowy zestaw kolumn
            key = k; qDeleteAll(lines); lines.clear();
            if (dev && !hidden().contains("@master")) lines << new Line(*dev, true, this);
            for (const auto &a : apps) lines << new Line(a, false, this);
            for (auto l : lines) row->addWidget(l);
            delete none; none = nullptr; if (lines.isEmpty()) { none = new QWidget; none->setFixedSize(260, 120); row->addWidget(none); }   // bez urządzeń okno nie zapada się do zera
            if (!lines.isEmpty()) if (auto sep = lines.last()->findChild<QLabel *>("IDC_LINE_SEP")) sep->hide();
            if (dev && !lines.isEmpty() && lines.first()->n.id == dev->id) lines.first()->name->setText(rec ? TR("Nagrywanie") : TR("Głośniki"));
            status->setText(dev ? dev->desc : str("sndvol32", "IDS_NOMIXERDEVICES").section('!', 0, 0));
        } else {
            for (auto l : lines) for (const auto &n : g.nodes) if (n.id == l->n.id) l->show(n);
        }
    }
    // IDD_PREFERENCES: urządzenie (głośnik/mikrofon zostaje domyślnym w systemie), odtwarzanie/nagrywanie, widoczne kolumny
    void properties() {
        Dialog d("sndvol32", "IDD_PREFERENCES", this); Graph g = graphNow();
        auto dev = d.get<QComboBox>("IDC_MIXERDEVICE"); auto play = d.get<QRadioButton>("IDC_PLAYBACK"), recb = d.get<QRadioButton>("IDC_RECORDING");
        d.get<QRadioButton>("IDC_OTHER")->setEnabled(false); d.get<QComboBox>("IDC_LINE")->setEnabled(false);
        dev->setEditable(false); d.get<QComboBox>("IDC_LINE")->setEditable(false); auto list = d.get<QTreeWidget>("IDC_CONTROLS"); list->setHeaderHidden(true);
        (rec ? recb : play)->setChecked(true);
        auto fillDev = [&] {
            bool r = recb->isChecked(); dev->clear();
            for (const auto &n : g.nodes) if (r ? n.source() : n.sink()) { dev->addItem(n.desc, n.id); if (n.name == (r ? g.defSource : g.defSink)) dev->setCurrentIndex(dev->count() - 1); }
            QStringList h = cfg().value(r ? "sndvol/hiddenRec" : "sndvol/hidden").toStringList(); list->clear();
            QStringList names = {r ? TR("Nagrywanie") : TR("Głośniki")}; for (const auto &n : g.nodes) if (n.cls == (r ? "Stream/Input/Audio" : "Stream/Output/Audio") && !names.contains(n.title())) names << n.title();
            for (const QString &x : h) if (x != "@master" && !names.contains(x)) names << x;   // ukryte, choć teraz nie grają
            for (int i = 0; i < names.size(); i++) {
                auto it = new QTreeWidgetItem(list, {names[i]}); it->setData(0, Qt::UserRole, i ? names[i] : QString("@master"));
                it->setCheckState(0, h.contains(it->data(0, Qt::UserRole).toString()) ? Qt::Unchecked : Qt::Checked);
            }
            d.get<QLabel>("IDC_LABELCONTROLS")->setText(TR("Pokaż następujące kontrolki głośności:"));
        };
        fillDev(); connect(play, &QRadioButton::toggled, &d, fillDev);
        d.press("IDOK", [&] {
            bool r = recb->isChecked(); QStringList h;
            for (int i = 0; i < list->topLevelItemCount(); i++) if (list->topLevelItem(i)->checkState(0) == Qt::Unchecked) h << list->topLevelItem(i)->data(0, Qt::UserRole).toString();
            cfg().setValue(r ? "sndvol/hiddenRec" : "sndvol/hidden", h);
            int id = dev->currentData().toInt(); for (const auto &n : g.nodes) if (n.id == id && n.name != (r ? g.defSource : g.defSink)) setDefault(id);
            rec = r; key.clear(); d.accept();
            QTimer::singleShot(300, this, [this] { update(graphNow()); });
        });
        d.press("IDCANCEL", [&] { d.reject(); });
        d.exec();
    }
};
}

// dla zasobnika: lista głośników z zaznaczonym domyślnym i wybór
QList<std::tuple<int, QString, bool>> audioOutputs() {
    Graph g = graphNow(); QList<std::tuple<int, QString, bool>> r;
    for (const auto &n : g.nodes) if (n.sink()) r << std::make_tuple(n.id, n.desc, n.name == g.defSink);
    return r;
}
void setAudioOutput(int id) { setDefault(id); }
void audioNodes(QObject *ctx, std::function<void(QList<AudioNode>)> f) {   // dla panelu bocznego, bez czekania na pw-dump
    auto p = new QProcess(ctx); QObject::connect(p, &QProcess::errorOccurred, ctx, [p, f](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { f({}); p->deleteLater(); } });
    QObject::connect(p, &QProcess::finished, ctx, [p, f] {
        const Graph g = readGraph(p->readAllStandardOutput()); p->deleteLater(); QList<AudioNode> r;
        for (const auto &n : g.nodes) { const int k = n.sink() ? 0 : n.source() ? 1 : n.cls == "Stream/Output/Audio" ? 2 : 3; r << AudioNode{n.id, k, n.title(), k > 1 ? streamIcon(n) : QIcon(), qRound(qMin(1.0, n.vol()) * 100), n.mute, k == 0 ? n.name == g.defSink : n.name == g.defSource}; }
        f(r);
    }); p->start("pw-dump", {});
}

int sndvolMain(const QStringList &args) {
    auto w = new Mixer(args.contains("-r") || args.contains("/r")); w->setAttribute(Qt::WA_DeleteOnClose); w->show();
    return qApp->exec();
}
