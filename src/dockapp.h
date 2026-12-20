// Program w panelu bocznym. Wayland nie pozwala osadzić cudzego okna, więc panel jest ramką: ma otwór na całą wysokość, a pod nim labwc ustawia okno programu
// bez dekoracji. Okna ustawiają dwa skróty dopisywane do rc.xml (F19: pod panel, F20: z powrotem zwykłe okno), które wciska wtype; działa też na labwc bez łatki.
// Włączany w sidepanel.cpp wewnątrz przestrzeni anonimowej, przed panelem.
QHash<QString, QPointer<Toplevel>> g_docked;   // okna ustawione pod panel (także schowane), według kafelka

bool insidePanel(const QString &id) { return cfg().value("sidepanel/inside").toStringList().contains(id); }
void setInsidePanel(const QString &id, bool on) { auto l = cfg().value("sidepanel/inside").toStringList(); l.removeAll(id); if (on) l << id; cfg().setValue("sidepanel/inside", l); cfg().sync(); }
bool ownerOf(const QString &id, const Toplevel *t) { if (const QString w = webAppId(t->appId, t->title); !w.isEmpty()) return "app:" + w == id; return !t->appId.isEmpty() && ("app:" + entryIdForApp(t->appId) == id || cfg().value("sidepanel/appid/" + id.mid(4)).toString() == t->appId); }
bool dialogApp(const QString &a) { return a.contains("portal", Qt::CaseInsensitive) || a.contains("polkit", Qt::CaseInsensitive); }   // wybór pliku i hasło należą do programu w panelu

// Przyciągnięcie do krawędzi przed ustawieniem rozmiaru: bez niego okna GTK same kurczą się do obszaru bez paska zadań.
// „Zawsze na wierzchu” da się tylko przełączać, ale „na spodzie” + „na wierzchu” daje wierzch, a dwa razy „na spodzie” zwykłe okno, niezależnie od stanu przed.
// skróty ustawiające okno; true: rc.xml się zmienił i labwc wczytuje go od nowa
bool dockKeys(const QRect &in, const QRect &scr) {
    QFile f(qEnvironmentVariable("ROSWAY_LABWC_DIR", QDir::homePath() + "/.config/labwc") + "/rc.xml"); if (!f.open(QIODevice::ReadOnly)) return false; const QString was = f.readAll(); f.close(); QString s = was;
    s.remove(QRegularExpression("\\s*<keybind key=\"W-C-A-F(19|20)\">.*?</keybind>", QRegularExpression::DotMatchesEverythingOption)); const QSize z(scr.width() * 6 / 10, scr.height() * 7 / 10);
    const QString k = QString("\n    <keybind key=\"W-C-A-F19\"><action name=\"UnMaximize\"/><action name=\"SetDecorations\" decorations=\"none\" forceSSD=\"yes\"/><action name=\"SnapToEdge\" direction=\"right\"/><action name=\"ResizeTo\" width=\"%1\" height=\"%2\"/><action name=\"MoveTo\" x=\"%3\" y=\"%4\"/><action name=\"ToggleAlwaysOnBottom\"/><action name=\"ToggleAlwaysOnTop\"/></keybind>").arg(in.width()).arg(in.height()).arg(in.x()).arg(in.y())
        + QString("\n    <keybind key=\"W-C-A-F20\"><action name=\"UnSnap\"/><action name=\"SetDecorations\" decorations=\"full\"/><action name=\"ResizeTo\" width=\"%1\" height=\"%2\"/><action name=\"AutoPlace\" policy=\"center\"/><action name=\"ToggleAlwaysOnBottom\"/><action name=\"ToggleAlwaysOnBottom\"/></keybind>").arg(z.width()).arg(z.height());
    const int at = s.lastIndexOf("</keyboard>"); if (at < 0) return false; int b = at; while (b > 0 && s[b - 1].isSpace()) b--; s.insert(b, k); if (s == was) return false;
    QSaveFile o(f.fileName()); if (!o.open(QIODevice::WriteOnly)) return false; o.write(s.toUtf8()); if (!o.commit()) return false; QProcess::startDetached("labwc", {"--reconfigure"}); return true;
}
void dockPress(const char *key) { QProcess::startDetached("wtype", {"-M", "logo", "-M", "ctrl", "-M", "alt", "-k", key, "-m", "alt", "-m", "ctrl", "-m", "logo"}); }

struct DockPage : QWidget {   // zasłona z ikoną do czasu, aż okno stanie na miejscu
    QIcon pic; QString note; const double *veil; DockPage(const AppEntry &e, const double *v) : pic(entryIcon(e.icon)), note(e.name + "\n" + TR("Uruchamianie…")), veil(v) {}
    void say(const QString &s) { note = s; update(); }
    void paintEvent(QPaintEvent *) override {
        if (*veil <= 0) return; QPainter p(this); p.setOpacity(*veil); const QPoint c(width() / 2, height() / 2); pic.paint(&p, QRect(c.x() - 32, c.y() - 64, 64, 64)); p.setPen(wash(200)); p.setFont(metro(13)); p.drawText(QRect(20, c.y() + 16, width() - 40, 80), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, note);
    }
};
QColor ground() { return back(); }
struct Edge : QWidget {   // lewa krawędź panelu z programem: przeciągnięcie zmienia szerokość
    Fade hot{this, 160}; bool drag = false; int off = 0; std::function<void()> begun, done; std::function<void(int)> moved; static constexpr int Z = 6;
    Edge(QWidget *p) : QWidget(p) { setCursor(Qt::SizeHorCursor); }
    void enterEvent(QEnterEvent *) override { hot.to(1); } void leaveEvent(QEvent *) override { if (!drag) hot.to(0); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() != Qt::LeftButton) return; drag = true; off = Z - qRound(e->position().x()); begun(); }
    void mouseMoveEvent(QMouseEvent *e) override { if (drag) moved(mapToParent(e->position().toPoint()).x() + off); }   // położenie krawędzi w panelu
    void mouseReleaseEvent(QMouseEvent *e) override { if (!drag || e->button() != Qt::LeftButton) return; drag = false; if (!underMouse()) hot.to(0); done(); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), QColor(0, 0, 0, 1)); if (hot.v > 0) { p.setOpacity(hot.v); p.fillRect(QRect(width() - 3, 0, 3, height()), bright()); } }
};
struct Grip : QWidget {   // uchwyt przy lewej krawędzi panelu: program zajmuje całą wysokość, więc przyciski wysuwają się obok niego
    Fade grow{this, 180}; QTimer away; QWidget *in = new QWidget(this); Small *back, *pop, *hide_, *shut; std::function<void()> moved; static constexpr int Thin = 16, Wide = 44, Tall = 4 * 40 + 8;
    Grip(QWidget *p) : QWidget(p) {
        auto v = new QVBoxLayout(in); v->setContentsMargins(4, 4, 4, 4); v->setSpacing(4); auto add = [&](const char *ic, const QString &t) { auto b = new Small(ic, t, 36); v->addWidget(b); return b; };
        hide_ = add("rw_minus", TR("Schowaj panel")); back = add("rw_apps", TR("Szybkie ustawienia")); pop = add("rw_style", TR("Otwórz we własnym oknie")); shut = add("rw_dismiss", TR("Zamknij program")); in->resize(Wide, Tall); in->hide(); pop->setEnabled(false);
        away.setSingleShot(true); away.setInterval(350); connect(&away, &QTimer::timeout, this, [this] { grow.to(0); }); connect(&grow.a, &QVariantAnimation::valueChanged, this, [this] { place(); });
    }
    void place() { const int w = qRound(Thin + (Wide - Thin) * grow.v), h = qRound(72 + (Tall - 72) * grow.v); auto p = parentWidget(); setGeometry(edge - w, (p->height() - h) / 2, w, h); in->move(0, (h - Tall) / 2); in->setVisible(grow.v > .6); if (moved) moved(); }
    int edge = 0; void at(int x) { edge = x; place(); }
    void open(bool b) { if (b) away.stop(); else { away.start(); return; } grow.to(1); if (!animationsOn()) place(); }
    void enterEvent(QEnterEvent *) override { open(true); } void leaveEvent(QEvent *) override { open(false); if (!animationsOn()) { grow.to(0); place(); } }
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), ground()); p.setPen(wash(60)); p.drawLine(0, 0, 0, height()); p.drawLine(0, 0, width(), 0); p.drawLine(0, height() - 1, width(), height() - 1); if (grow.v < .6) { p.setOpacity(1 - grow.v / .6); arrow(p, QPointF(width() / 2.0, height() / 2.0), 5, true, fore()); } }
};
