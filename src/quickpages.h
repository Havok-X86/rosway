// Opcje szybkich ustawień na cały panel boczny: otwiera je prawy przycisk na kafelku albo ikona na pasku zadań (głośność, sieć, Bluetooth, bateria, jasność).
// Włączany w sidepanel.cpp wewnątrz przestrzeni anonimowej, po kafelkach, a przed panelem.
QString onOff(bool b) { return b ? TR("Włączone") : TR("Wyłączone"); }
void arrow(QPainter &p, QPointF m, double z, bool left, const QColor &c) { p.save(); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); const double d = left ? z / 2 : -z / 2; p.drawPolyline(QPolygonF{m + QPointF(d, -z), m + QPointF(-d, 0), m + QPointF(d, z)}); p.restore(); }
QLabel *caption(const QString &t) { auto l = new QLabel(t); l->setTextFormat(Qt::PlainText); l->setFont(metro(17, true)); l->setContentsMargins(0, 10, 0, 2); return row(l); }

struct BackButton : Button {
    BackButton() { setFixedSize(32, 32); setToolTip(TR("Wstecz")); setAccessibleName(TR("Wstecz")); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); squeeze(p); frame(p, wash(40 * hov.v)); arrow(p, QPointF(16, 16), 6, true, fore()); }
};
struct Opt : Button {   // wiersz opcji: symbol, nazwa z podpisem, a na końcu przełącznik, znak wyboru albo strzałka
    enum End { Plain, Check, Switch, Arrow }; End end; QString sub; const char *ic; QIcon pic; bool on = false; Fade lit{this, 200};
    Opt(const QString &t, const QString &s = {}, const char *i = nullptr, End e = Plain, bool o = false) : end(e), ic(i), on(o) { setText(t); lit.v = lit.goal = o; setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); setAccessibleName(t); setCursor(Qt::PointingHandCursor); say(s); row(this); }
    void say(const QString &s) { sub = s; setAccessibleDescription(sub); setToolTip(QFontMetrics(metro(12)).horizontalAdvance(s) > 200 ? s : QString()); setFixedHeight(s.isEmpty() ? 42 : 52); update(); }
    void set(bool o) { on = o; lit.to(o); update(); }
    void still() { setCursor(Qt::ArrowCursor); setFocusPolicy(Qt::NoFocus); setAttribute(Qt::WA_TransparentForMouseEvents); }   // sama informacja
    QSize sizeHint() const override { return {200, height()}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); if (!isEnabled()) p.setOpacity(.4); squeeze(p); frame(p, wash(isEnabled() ? 14 + 20 * hov.v + 10 * prs.v : 14)); int x = 12, r = width() - 12;
        if (!pic.isNull()) { pic.paint(&p, QRect(12, (height() - 24) / 2, 24, 24)); x = 46; } else if (ic) { p.drawPixmap(12, (height() - 24) / 2, glyph(ic, fore(), 24)); x = 46; }
        if (end == Switch) { knob(p, QRect(r - 40, (height() - 16) / 2, 40, 16), lit.v); r -= 50; }
        else if (end == Arrow) { arrow(p, QPointF(r - 5, height() / 2.0), 5, false, wash(170)); r -= 20; } else if (end == Check) { if (lit.v > 0) { p.save(); p.setOpacity(p.opacity() * lit.v); p.drawPixmap(r - 18, (height() - 18) / 2, glyph("rw_check", bright(), 18)); p.restore(); } r -= 26; }
        const QRect t(x, sub.isEmpty() ? 0 : 7, r - x, sub.isEmpty() ? height() : 19); p.setPen(fore()); p.setFont(metro(13)); p.drawText(t, Qt::AlignVCenter, QFontMetrics(metro(13)).elidedText(text(), Qt::ElideRight, t.width()));
        if (!sub.isEmpty()) { p.setPen(wash(170)); p.setFont(metro(12)); p.drawText(QRect(x, 26, r - x, 18), Qt::AlignVCenter, QFontMetrics(metro(12)).elidedText(sub, Qt::ElideRight, r - x)); }
    }
};
struct Chip : Button {
    bool on = false; Fade lit{this, 200}; Chip(const QString &t, bool o) : on(o) { lit.v = lit.goal = o; setText(t); setAccessibleName(t); setFixedHeight(32); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); setCursor(Qt::PointingHandCursor); }
    QSize sizeHint() const override { return {46, 32}; } QSize minimumSizeHint() const override { return {30, 32}; }
    void paintEvent(QPaintEvent *) override { QPainter p(this); if (!isEnabled()) p.setOpacity(.4); squeeze(p); frame(p, mix(wash(22 + 24 * hov.v), onBack(), lit.v)); p.setFont(metro(12)); p.setPen(mix(fore(), onFore(), lit.v)); p.drawText(rect(), Qt::AlignCenter, text()); }
};
QWidget *chips(const QList<std::pair<int, QString>> &l, int cur, std::function<void(int)> f) {
    auto w = row(new QWidget); auto h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(4); auto all = std::make_shared<QList<Chip *>>();
    for (auto &[v, n] : l) { auto c = new Chip(n, v == cur); *all << c; h->addWidget(c, 1); QObject::connect(c, &Button::clicked, w, [all, c, f, v] { for (auto x : *all) { x->on = x == c; x->lit.to(x->on); } f(v); }); } return w;
}
struct Level : QWidget {   // nazwa, wyciszenie i suwak
    Small *mute; Slider *s = new Slider; QLabel *pct = new QLabel, *name = new QLabel; bool busy = false, quiet = false; QElapsedTimer touched; QString title; const char *on, *off; std::function<void(int)> moved; std::function<void(bool)> muted;
    Level(const QString &t, const char *a, const char *b, const QIcon &pic = {}) : mute(new Small(a, TR("Wycisz"))), title(t), on(a), off(b) {
        row(this); auto v = new QVBoxLayout(this); v->setContentsMargins(0, 2, 0, 2); v->setSpacing(0); auto h0 = new QHBoxLayout; h0->setSpacing(8); if (!pic.isNull()) { auto i = new QLabel; i->setPixmap(pic.pixmap(20, 20)); i->setFixedSize(32, 20); i->setAlignment(Qt::AlignCenter); h0->addWidget(i); }
        name->setTextFormat(Qt::PlainText); name->setFont(metro(13)); name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed); name->setText(QFontMetrics(metro(13)).elidedText(t, Qt::ElideRight, pic.isNull() ? 300 : 260)); name->setToolTip(t); h0->addWidget(name, 1); if (!t.isEmpty()) v->addLayout(h0); else name->setParent(this), name->hide();
        auto h = new QHBoxLayout; h->setSpacing(8); h->addWidget(mute); h->addWidget(s, 1); pct->setFixedWidth(38); pct->setAlignment(Qt::AlignRight | Qt::AlignVCenter); h->addWidget(pct); v->addLayout(h); s->setRange(0, 100); s->setAccessibleName(t); pct->setText("0%");
        connect(s, &QSlider::valueChanged, this, [this](int x) { pct->setText(QString("%1%").arg(x)); if (!busy) { touched.start(); if (moved) moved(x); } }); connect(mute, &Button::clicked, this, [this] { touched.start(); sign(!quiet); if (muted) muted(quiet); });
    }
    void sign(bool q) { quiet = q; mute->ic = q ? off : on; mute->setToolTip(q ? TR("Włącz dźwięk") : TR("Wycisz")); mute->setAccessibleName(mute->toolTip()); mute->update(); pct->setEnabled(!q); }
    void set(int v, bool q) { if (s->isSliderDown() || (touched.isValid() && touched.elapsed() < 1500)) return; busy = true; s->setValue(v); busy = false; pct->setText(QString("%1%").arg(v)); if (q != quiet) sign(q); }
};
struct Section : QWidget {   // część strony budowana od nowa tylko wtedy, gdy zmieniła się jej zawartość
    QVBoxLayout *v = new QVBoxLayout(this); QString key = "-"; Section() { v->setContentsMargins(0, 0, 0, 0); v->setSpacing(4); }
    bool renew(const QString &k) { if (k == key) return false; key = k; while (auto i = v->takeAt(0)) { if (auto w = i->widget()) { w->hide(); w->deleteLater(); } else if (auto l = i->layout()) { while (auto j = l->takeAt(0)) { if (j->widget()) { j->widget()->hide(); j->widget()->deleteLater(); } delete j; } } delete i; } return true; }
    template <class W> W *add(W *w) { v->addWidget(w); return w; }
};

// wyłączniki czasowe działające także po schowaniu panelu
struct Later { QTimer t; QDateTime at; void start(const QDateTime &d, std::function<void()> f) { stop(); at = d; t.setSingleShot(true); t.disconnect(); QObject::connect(&t, &QTimer::timeout, &t, [this, f] { at = {}; f(); }); t.start(int(qBound(qint64(0), QDateTime::currentDateTime().msecsTo(d), qint64(86400000) * 2))); } void stop() { t.stop(); at = {}; } };
Later &awakeLater() { static auto l = new Later; return *l; } Later &quietLater() { static auto l = new Later; return *l; }
void setQuiet(bool on, const QDateTime &until = {}) {
    cfg().setValue("notify/dnd", on); if (on && until.isValid()) cfg().setValue("notify/dndUntil", until.toSecsSinceEpoch()); else cfg().remove("notify/dndUntil"); cfg().sync(); if (on) notifyHide();
    if (on && until.isValid()) quietLater().start(until, [] { setQuiet(false); }); else quietLater().stop();
}
void resumeQuiet() { if (const qint64 s = cfg().value("notify/dndUntil").toLongLong(); s > 0) { const auto d = QDateTime::fromSecsSinceEpoch(s); const bool on = cfg().value("notify/dnd").toBool(); setQuiet(on && d > QDateTime::currentDateTime(), d); } }   // po ponownym uruchomieniu powłoki
void setAwake(bool on, int minutes = 0) { keepAwake(on); if (on && minutes) awakeLater().start(QDateTime::currentDateTime().addSecs(minutes * 60), [] { keepAwake(false); }); else awakeLater().stop(); }

QString pageOf(const QString &tile) { if (tile == "mic" || tile == "mixer") return "sound"; if (tile == "region") return "shot"; if (tile == "sleep") return "power"; return tile; }

struct OptionsPage : QWidget {
    QString id, tile; QVBoxLayout *v; QTimer poll; std::function<void()> back, changed, drop; std::function<void(QString)> embed; std::function<void()> tick; std::function<void(std::function<void()>)> leave = g_leave; QScrollArea *area = new QScrollArea;
    OptionsPage(const QString &t, bool removable, std::function<void()> b) : id(pageOf(t)), tile(t), back(b) {
        auto o = new QVBoxLayout(this); o->setContentsMargins(0, 0, 0, 0); o->setSpacing(0); auto h = new QHBoxLayout; h->setContentsMargins(12, 18, 20, 8); h->setSpacing(8); auto bk = new BackButton; h->addWidget(bk); auto head = new QLabel; head->setTextFormat(Qt::PlainText); head->setFont(metro(22, true)); head->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); h->addWidget(head, 1); o->addLayout(h); connect(bk, &Button::clicked, this, [this] { back(); });
        area->setWidgetResizable(true); area->setFrameShape(QFrame::NoFrame); area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); area->setFocusPolicy(Qt::NoFocus); area->viewport()->setAutoFillBackground(false); thinBars(area); o->addWidget(area, 1); auto in = new QWidget; v = new QVBoxLayout(in); v->setContentsMargins(20, 8, 20, 12); v->setSpacing(4);
        QString name = build(); head->setText(QFontMetrics(metro(22, true)).elidedText(name, Qt::ElideRight, 270)); v->addStretch(); area->setWidget(in); in->setAutoFillBackground(false);
        if (removable) { auto f = new QHBoxLayout; f->setContentsMargins(20, 10, 20, 20); auto x = new Small(nullptr, TR("Usuń z szybkich ustawień")); x->link = true; x->setCursor(Qt::PointingHandCursor); f->addWidget(x); f->addStretch(); o->addLayout(f); connect(x, &Button::clicked, this, [this] { if (drop) drop(); back(); }); }
        if (tick) { connect(&poll, &QTimer::timeout, this, [this] { tick(); }); poll.start(id == "sound" || id == "rec" ? 1000 : 4000); tick(); }
    }
    void done() { if (changed) changed(); }
    Opt *add(Opt *o) { v->addWidget(o); return o; }
    Opt *open(const QString &name, const QString &cmd, const char *ic = nullptr, const QString &sub = {}) { auto o = add(new Opt(name, sub, ic, Opt::Arrow)); connect(o, &Button::clicked, this, [this, cmd] { leave([cmd] { launch(cmd); }); }); return o; }
    Opt *toggle(const QString &name, const QString &sub, const char *ic, bool on, std::function<void(bool)> f) { auto o = add(new Opt(name, sub, ic, Opt::Switch, on)); connect(o, &Button::clicked, o, [o, f] { o->set(!o->on); f(o->on); }); return o; }
    Section *part() { auto s = new Section; v->addWidget(s); return s; }
    Opt *twice(const QString &name, const char *ic, std::function<void()> f) {   // wyłączenie komputera: dopiero drugie kliknięcie
        auto o = add(new Opt(name, {}, ic)); auto t = new QTimer(o); t->setSingleShot(true); connect(t, &QTimer::timeout, o, [o] { o->say({}); }); connect(o, &Button::clicked, this, [this, o, t, f] { if (t->isActive()) { t->stop(); leave(f); } else { o->say(TR("Kliknij jeszcze raz, aby potwierdzić")); t->start(4000); } }); return o;
    }
    static QList<std::pair<int, QString>> minutes() { return {{5, "5 min"}, {15, "15 min"}, {30, "30 min"}, {60, TR("1 godz.")}, {0, TR("Nigdy")}}; }
    void timeout(const QString &name, const QString &key) { v->addWidget(caption(name)); const int cur = powerMinutes(key); auto l = minutes(); bool has = false; for (auto &x : l) has = has || x.first == cur; if (!has) l[1] = {cur, QString("%1 min").arg(cur)}; v->addWidget(chips(l, cur, [key](int m) { setPowerMinutes(key, m); })); }
    QString build() {
        if (id == "sound") return sound(); if (id == "net") return net(); if (id == "bt") return bluetooth(); if (id == "power") return power(); if (id == "display") return display();
        if (id == "dnd") return quiet(); if (id == "awake") return awake(); if (id == "anim") return effects(); if (id == "dark") return dark(); if (id == "night") return night(); if (id == "shot") return shot(); if (id == "rec") return record(); if (id == "lock") return lock(); if (id == "off") return off(); if (id == "update") return update_();
        if (id.startsWith("ha:")) return home(); if (id.startsWith("app:")) return program();
        if (auto k = quickKind(id)) { open(TR("Otwórz"), k->cmd, k->ic, k->about); return k->name; } return {};
    }

    // ---- dźwięk: głośnik, programy, mikrofon
    QString sound() {
        auto list = part(); auto lv = std::make_shared<QHash<int, Level *>>(); open(TR("Regulacja głośności"), "sndvol32", "speaker_2", TR("Okno miksera z balansem"));
        tick = [this, list, lv] { audioNodes(this, [this, list, lv](const QList<AudioNode> &l) {
            QString key; for (auto &n : l) key += QString("%1:%2:%3:%4;").arg(n.id).arg(n.kind).arg(n.def).arg(n.title);
            if (list->renew(key)) {
                lv->clear(); auto level = [&](const AudioNode &n, const QString &t, const char *a, const char *b, const QIcon &pic) { auto x = list->add(new Level(t, a, b, pic)); (*lv)[n.id] = x; x->moved = [id = n.id](int p) { QProcess::startDetached("wpctl", {"set-volume", QString::number(id), QString::number(p) + "%"}); }; x->muted = [id = n.id](bool m) { QProcess::startDetached("wpctl", {"set-mute", QString::number(id), m ? "1" : "0"}); }; };
                auto device = [&](int kind, const QString &head, const char *a, const char *b) {
                    QList<AudioNode> d; for (auto &n : l) if (n.kind == kind) d << n; if (d.isEmpty()) return; list->add(caption(head)); bool any = false; for (auto &n : d) if (n.def) { level(n, d.size() > 1 ? QString() : n.title, a, b, {}); any = true; } if (!any) level(d[0], d[0].title, a, b, {});
                    if (d.size() > 1) for (auto &n : d) { auto o = list->add(new Opt(n.title, {}, nullptr, Opt::Check, n.def)); connect(o, &Button::clicked, this, [this, id = n.id] { setAudioOutput(id); QTimer::singleShot(250, this, [this] { tick(); }); }); }
                };
                device(0, TR("Głośnik"), "speaker_2", "speaker_mute"); if (!l.isEmpty()) { list->add(caption(TR("Programy"))); bool any = false; for (auto &n : l) if (n.kind == 2) { level(n, n.title, "speaker_2", "speaker_mute", n.icon); any = true; } if (!any) list->add(para(TR("Żaden program teraz nie odtwarza dźwięku."), 170, 300)); }
                device(1, TR("Mikrofon"), "rw_mic", "speaker_mute"); if (l.isEmpty()) list->add(para(TR("Nie znaleziono urządzeń dźwiękowych."), 170, 300)); list->v->addSpacing(8);
            }
            for (auto &n : l) if (auto x = lv->value(n.id)) x->set(n.vol, n.mute); done();
        }); };
        return TR("Dźwięk");
    }

    // ---- sieć: Wi-Fi z hasłem wpisywanym w panelu, VPN i adresy (nmcli)
    struct NetState { bool wifi = false, radio = false; QStringList known; QList<QStringList> air, vpn; QString info; };
    QString asking, joining, trouble;   // sieć, dla której wpisuje się hasło; łączona; ostatni błąd
    void join(const QString &ssid, const QString &pw, bool known) {
        asking.clear(); trouble.clear(); joining = ssid; auto p = new QProcess(this); p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::finished, this, [this, p, ssid](int code) { joining.clear(); if (code) { trouble = TR("Nie udało się połączyć z siecią ") + ssid + "."; qWarning("nmcli: %s", p->readAll().constData()); } p->deleteLater(); tick(); });
        if (known) p->start("nmcli", {"connection", "up", "id", ssid}); else { p->start("nmcli", {"--ask", "device", "wifi", "connect", ssid}); p->waitForStarted(2000); p->write((pw + "\n").toUtf8()); p->closeWriteChannel(); } tick();
    }
    QString net() {
        auto top = part(), list = part(), vpn = part(), info = part(); open(TR("Połączenia sieciowe…"), "nm-connection-editor", "rw_settings", TR("Adresy, VPN i zapisane sieci"));
        auto show = [=, this](const NetState &s) {
            if (top->renew(QString("%1%2").arg(s.wifi).arg(s.radio))) { if (s.wifi) { auto o = top->add(new Opt("Wi-Fi", onOff(s.radio), "wifi_1", Opt::Switch, s.radio)); connect(o, &Button::clicked, this, [this, o, top] { o->set(!o->on); QProcess::startDetached("nmcli", {"radio", "wifi", o->on ? "on" : "off"}); QTimer::singleShot(900, this, [this, top] { top->key = "-"; tick(); }); }); } else top->add(para(TR("Brak karty sieci bezprzewodowej"), 170, 300)); }
            QString k = asking + "|" + joining + "|" + trouble + "|"; for (auto &a : s.air) k += a.join(':') + ";"; if (!asking.isEmpty()) k = "?" + asking;   // w trakcie wpisywania hasła lista stoi
            if (!s.wifi || !s.radio) k.clear();
            if (list->renew(k) && !k.isEmpty()) {
                auto h = new QHBoxLayout; h->addWidget(caption(TR("Sieci w zasięgu")), 1); auto r = new Small("rw_update", TR("Odśwież listę")); h->addWidget(r, 0, Qt::AlignBottom); list->v->addLayout(h); connect(r, &Button::clicked, this, [this, r] { r->setEnabled(false); ask(this, "nmcli", {"device", "wifi", "rescan"}, [this](const QString &) { QTimer::singleShot(1500, this, [this] { tick(); }); }); QTimer::singleShot(5000, r, [r] { r->setEnabled(true); }); });
                if (!trouble.isEmpty()) list->add(para(trouble, 230, 300)); if (s.air.isEmpty()) list->add(para(TR("(nie znaleziono sieci bezprzewodowych)"), 170, 300));
                for (auto &f : s.air) {
                    const QString ssid = f[1]; const bool on = f[0] == "*", sec = !f[3].isEmpty() && f[3] != "--", known = s.known.contains(ssid); const QString sig = f[2] + "%";
                    auto o = list->add(new Opt(ssid, ssid == joining ? TR("Łączenie…") : on ? TR("Połączono") + " · " + sig : (known ? TR("Zapisana") : sec ? TR("Zabezpieczona") : TR("Otwarta")) + " · " + sig, "wifi_1", Opt::Check, on)); o->setToolTip(on ? TR("Kliknij, aby rozłączyć") : TR("Kliknij, aby połączyć"));
                    connect(o, &Button::clicked, this, [=, this] { if (!joining.isEmpty()) return; if (on) { ask(this, "nmcli", {"connection", "down", "id", ssid}, [this](const QString &) { tick(); }); return; } if (known || !sec) join(ssid, {}, known); else { asking = asking == ssid ? QString() : ssid; trouble.clear(); tick(); } });
                    if (ssid == asking) {
                        auto e = new QLineEdit; metroEdit(e, TR("Klucz sieciowy (hasło)")); e->setEchoMode(QLineEdit::Password); auto g = new QHBoxLayout; g->setSpacing(6); g->addWidget(e, 1); auto b = new Small(nullptr, TR("Połącz")); g->addWidget(b); list->v->addLayout(g);
                        auto go = [this, e, ssid] { if (e->text().size() >= 8) join(ssid, e->text(), false); }; connect(b, &Button::clicked, this, go); connect(e, &QLineEdit::returnPressed, this, go); QTimer::singleShot(0, e, [e, this] { e->setFocus(); area->ensureWidgetVisible(e, 0, 60); });
                    }
                }
            }
            k.clear(); for (auto &x : s.vpn) k += x.join(':') + ";"; if (vpn->renew(k) && !s.vpn.isEmpty()) { vpn->add(caption("VPN")); for (auto &x : s.vpn) { auto o = vpn->add(new Opt(x[0], {}, "rw_lock", Opt::Switch, x[2] == "yes")); connect(o, &Button::clicked, this, [this, o, vpn, n = x[0]] { o->set(!o->on); ask(this, "nmcli", {"connection", o->on ? "up" : "down", "id", n}, [this, vpn](const QString &) { vpn->key = "-"; tick(); }); }); } }
            if (info->renew(s.info) && !s.info.isEmpty()) { info->add(caption(TR("Stan połączenia"))); for (auto &l : s.info.split('\n', Qt::SkipEmptyParts)) { auto o = info->add(new Opt(l.section('\t', 1), l.section('\t', 0, 0))); o->still(); } info->v->addSpacing(8); }
            done();
        };
        tick = [this, show] {
            ask(this, "nmcli", {"-t", "-f", "WIFI", "general"}, [this, show](const QString &r) { ask(this, "nmcli", {"-t", "-f", "NAME,TYPE,ACTIVE", "connection", "show"}, [this, show, r](const QString &c) { ask(this, "nmcli", {"-t", "-f", "GENERAL.DEVICE,GENERAL.TYPE,GENERAL.CONNECTION,IP4.ADDRESS,IP4.GATEWAY,IP4.DNS", "device", "show"}, [this, show, r, c](const QString &d) { ask(this, "nmcli", {"-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "device", "wifi", "list", "--rescan", "no"}, [show, r, c, d](const QString &w) {
                NetState s; s.radio = r.trimmed() == "enabled";
                for (auto &l : c.split('\n', Qt::SkipEmptyParts)) { auto f = nmFields(l); if (f.size() < 3) continue; if (f[1] == "vpn" || f[1] == "wireguard") s.vpn << f; else s.known << f[0]; }
                for (auto &b : d.split("\n\n", Qt::SkipEmptyParts)) { QString dev, type, con, ip, gw, dns; for (auto &l : b.split('\n')) { const QString k = l.section(':', 0, 0), x = l.section(':', 1).replace("\\:", ":"); if (k == "GENERAL.DEVICE") dev = x; else if (k == "GENERAL.TYPE") type = x; else if (k == "GENERAL.CONNECTION") con = x; else if (k.startsWith("IP4.ADDRESS") && ip.isEmpty()) ip = x.section('/', 0, 0); else if (k == "IP4.GATEWAY") gw = x; else if (k.startsWith("IP4.DNS")) dns += (dns.isEmpty() ? "" : ", ") + x; }
                    if (type == "wifi") s.wifi = true; if ((type != "wifi" && type != "ethernet") || ip.isEmpty()) continue; s.info += (type == "wifi" ? QString("Wi-Fi") : TR("Sieć przewodowa")) + "\t" + (con.startsWith("netplan-") || con.isEmpty() ? dev : con) + "\n" + TR("Adres IP") + "\t" + ip + "\n"; if (!gw.isEmpty() && gw != "--") s.info += TR("Brama") + "\t" + gw + "\n"; if (!dns.isEmpty()) s.info += "DNS\t" + dns + "\n"; }
                QSet<QString> seen; for (auto &l : w.split('\n', Qt::SkipEmptyParts)) { auto f = nmFields(l); if (f.size() < 4 || f[1].isEmpty() || seen.contains(f[1])) continue; seen << f[1]; s.air << f; if (s.air.size() == 20) break; }
                std::stable_sort(s.air.begin(), s.air.end(), [](auto &a, auto &b) { return (a[0] == "*") > (b[0] == "*"); }); show(s);
            }); }); }); });
        };
        return TR("Sieć");
    }

    QString bluetooth() {
        auto list = part(); auto why = std::make_shared<QString>(); open(TR("Dodaj urządzenie…"), "control bluetooth scan", "rw_add", TR("Włącz w urządzeniu tryb parowania")); open(TR("Urządzenia Bluetooth…"), "control bluetooth", "rw_settings");
        auto fill = [this, list, why] {
            const int s = btState(); auto l = btDevices(); QString k = QString("%1%2%3").arg(s).arg(btVisible()).arg(*why); for (auto &d : l) k += QString("%1:%2:%3:%4;").arg(d.path, d.name).arg(d.connected).arg(d.battery); if (!list->renew(k)) return;
            if (s < 0) { list->add(para(TR("Nie znaleziono adaptera Bluetooth"), 170, 300)); return done(); }
            auto sw = list->add(new Opt("Bluetooth", onOff(s), "bluetooth", Opt::Switch, s)); connect(sw, &Button::clicked, sw, [sw] { sw->set(!sw->on); btPower(sw->on); });
            if (s) {
                auto vi = list->add(new Opt(TR("Widoczny dla innych urządzeń"), {}, nullptr, Opt::Switch, btVisible())); connect(vi, &Button::clicked, vi, [vi] { vi->set(!vi->on); btVisible(vi->on); }); list->add(caption(TR("Urządzenia"))); if (!why->isEmpty()) list->add(para(*why, 230, 300)); if (l.isEmpty()) list->add(para(TR("(brak sparowanych urządzeń)"), 170, 300));
                for (auto &d : l) { auto o = list->add(new Opt(d.name, d.kind + " · " + (d.connected ? TR("Połączone") : TR("Sparowane")) + (d.battery >= 0 ? QString(" · %1%").arg(d.battery) : QString()), nullptr, Opt::Check, d.connected)); o->pic = d.icon; o->setToolTip(d.connected ? TR("Kliknij, aby rozłączyć") : TR("Kliknij, aby połączyć"));
                    connect(o, &Button::clicked, this, [this, o, d, why] { o->say(d.connected ? TR("Rozłączanie") + "…" : TR("Łączenie…")); o->setEnabled(false); QPointer<OptionsPage> me(this); btConnect(d.path, !d.connected, [me, d, why](const QString &e) { if (!me) return; *why = e.isEmpty() ? QString() : (d.connected ? TR("Nie można rozłączyć urządzenia") : TR("Nie można połączyć z urządzeniem")) + ": " + d.name; QTimer::singleShot(300, me, [me] { if (me->refill_) me->refill_(); }); }); }); }
            }
            list->v->addSpacing(8); done();
        };
        refill_ = [list, fill] { list->key = "-"; fill(); }; btWatch(this, fill); fill(); return "Bluetooth";
    }
    std::function<void()> refill_;

    QString power() {
        const QString ps = "/sys/class/power_supply/"; const QString bat = QDir(ps).entryList({"BAT*"}).value(0); const bool ac = powerOnAC(); const QString src = ac ? "AC" : "DC";
        if (!bat.isEmpty()) { auto o = add(new Opt(TR("Bateria"), " ", "battery_10")); o->still(); tick = [o, p = ps + bat, ac] { auto rd = [&](const char *f) { QFile x(p + "/" + f); return x.open(QIODevice::ReadOnly) ? QString(x.readAll()).trimmed() : QString(); }; const QString st = rd("status"); o->say(rd("capacity") + "% · " + (st == "Charging" ? TR("Ładowanie") : ac ? TR("Zasilanie z sieci") : TR("Praca na baterii"))); }; }
        if (brightnessPct() >= 0) light();
        toggle(TR("Nie usypiaj"), TR("Komputer i ekran nie zasypiają"), "rw_cup", keepAwake(), [](bool b) { setAwake(b); });
        timeout(bat.isEmpty() ? TR("Wyłącz ekran po") : ac ? TR("Wyłącz ekran po (zasilacz)") : TR("Wyłącz ekran po (bateria)"), "mon" + src); timeout(bat.isEmpty() ? TR("Uśpij komputer po") : ac ? TR("Uśpij komputer po (zasilacz)") : TR("Uśpij komputer po (bateria)"), "sb" + src);
        v->addSpacing(10); password(); open(TR("Uśpij teraz"), "systemctl suspend", "rw_moon"); open(TR("Opcje zasilania…"), "control powercfg", "rw_settings", TR("Schematy, pokrywa i przyciski")); return TR("Zasilanie");
    }
    void password() { toggle(TR("Hasło po wybudzeniu"), TR("Blokuje ekran przed uśpieniem"), "rw_lock", cfg().value("power/password", true).toBool(), [](bool b) { cfg().setValue("power/password", b); cfg().sync(); applyPower(); }); }
    void light() { v->addWidget(caption(TR("Jasność ekranu"))); auto l = new Level({}, "brightness_high", "brightness_high"); l->mute->setEnabled(false); l->mute->setToolTip({}); l->s->setMinimum(5); l->s->setAccessibleName(TR("Jasność ekranu")); v->addWidget(l); l->set(brightnessPct(), false); l->moved = [](int x) { QProcess::startDetached("brightnessctl", {"-q", "set", QString::number(x) + "%"}); }; auto t = new QTimer(l); connect(t, &QTimer::timeout, l, [l] { l->set(brightnessPct(), false); }); t->start(2000); v->addSpacing(6); }
    void apps() { toggle(TR("Ciemne programy"), TR("Ciemny wygląd programów GTK i Qt"), "rw_dark", cfg().value("apps/dark", false).toBool(), [](bool b) { cfg().setValue("apps/dark", b); cfg().sync(); applyAppScheme(); }); }
    void motion() { auto o = toggle(TR("Animacje"), TR("Animacje okien i pulpitu"), "rw_motion", animationsOn(), [](bool b) { cfg().setValue("effects/animations", b); cfg().sync(); applyAnimations(); }); needsVulkan(o); }
    QString display() {
        if (brightnessPct() >= 0) light(); apps(); motion(); timeout(TR("Wyłącz ekran po"), powerOnAC() ? "monAC" : "monDC"); v->addSpacing(10);
        open(TR("Tapeta"), "control desk", "rw_image", TR("Obraz, film i kolor pulpitu")); open(TR("Motyw i ikony"), "control desk appearance", "rw_brush"); open(TR("Rozdzielczość i odświeżanie"), "control desk settings", "desktop"); return TR("Ekran");
    }
    QString night() {   // nocne światło: włącznik, barwa i harmonogram
        const int m = cfg().value("nightlight/mode", 0).toInt();
        toggle(TR("Nocne światło"), TR("Cieplejsze barwy, mniej światła niebieskiego"), "rw_night", m != 0, [](bool b) { if (b != (cfg().value("nightlight/mode", 0).toInt() != 0)) nightLightToggle(); applyNightLight(); });
        v->addWidget(para(m == 2 ? TR("Włącza się według godzin z ustawień.") : m == 3 ? TR("Włącza się od zachodu do wschodu słońca.") : TR("Harmonogram (godziny albo od zachodu słońca) i barwę ustawisz w opcjach."), 170, 300)); v->addSpacing(8);
        open(TR("Ustawienia nocnego światła…"), "control desk nightlight", "rw_settings", TR("Barwa i harmonogram")); return TR("Nocne światło");
    }
    QString dark() { apps(); v->addWidget(para(TR("Dotyczy programów uruchomionych od teraz. Kolory okien i paska zadań zależą od motywu."), 170, 300)); v->addSpacing(8); open(TR("Motyw i ikony"), "control desk appearance", "rw_brush"); return TR("Ciemne programy"); }
    QString effects() { motion(); open(TR("Efekty…"), "control desk appearance", "rw_settings", TR("Flip 3D i inne opcje wyglądu")); return TR("Animacje"); }
    static QString until(const QDateTime &d) { return d.isValid() ? TR("Do %1").arg(d.toString("HH:mm")) : QString(); }
    QString quiet() {
        const bool on = cfg().value("notify/dnd", false).toBool(); auto o = toggle(TR("Nie przeszkadzać"), on && quietLater().at.isValid() ? until(quietLater().at) : TR("Chmurki powiadomień się nie pokazują"), "alert_snooze", on, [](bool b) { setQuiet(b); });
        v->addWidget(caption(TR("Włącz na czas"))); auto now = QDateTime::currentDateTime(); QDateTime eight(now.date().addDays(now.time() < QTime(8, 0) ? 0 : 1), QTime(8, 0));
        v->addWidget(chips({{30, "30 min"}, {60, TR("1 godz.")}, {120, TR("2 godz.")}, {-1, TR("Do 8:00")}}, 0, [o, eight](int m) { const auto d = m < 0 ? eight : QDateTime::currentDateTime().addSecs(m * 60); setQuiet(true, d); o->set(true); o->say(until(d)); }));
        v->addSpacing(10); auto c = add(new Opt(TR("Wyczyść powiadomienia"), {}, "rw_dismiss")); c->setEnabled(!notifyHistory().isEmpty()); connect(c, &Button::clicked, c, [c] { notifyForget(0); c->setEnabled(false); }); return TR("Nie przeszkadzać");
    }
    QString awake() {
        auto o = toggle(TR("Nie usypiaj"), keepAwake() && awakeLater().at.isValid() ? until(awakeLater().at) : TR("Komputer i ekran nie zasypiają"), "rw_cup", keepAwake(), [](bool b) { setAwake(b); });
        v->addWidget(caption(TR("Włącz na czas"))); v->addWidget(chips({{30, "30 min"}, {60, TR("1 godz.")}, {120, TR("2 godz.")}, {240, TR("4 godz.")}}, 0, [o](int m) { setAwake(true, m); o->set(true); o->say(until(awakeLater().at)); })); v->addSpacing(10); open(TR("Opcje zasilania…"), "control powercfg", "rw_settings"); return TR("Nie usypiaj");
    }
    QString shot() { open(TR("Cały ekran"), "rosway screenshot --full", "desktop"); open(TR("Zaznaczony obszar"), "rosway screenshot --region", "rw_crop"); open(TR("Program do zrzutów"), "rosway screenshot", "rw_camera", TR("Opóźnienie, zapis i kopiowanie")); return TR("Zrzut ekranu"); }
    QString record() {   // nagrywanie ekranu: start, źródło dźwięku i okno programu
        if (recordingSince()) { auto o = add(new Opt(TR("Zakończ nagrywanie"), " ", "rw_record")); connect(o, &Button::clicked, this, [this] { stopRecording(); leave([] {}); }); tick = [o] { const qint64 s = recordingSince(); o->say(s ? TR("Trwa od %1").arg(recordingTime(s)) : TR("Zapisywanie…")); o->setEnabled(s); };}
        else { open(TR("Cały ekran"), "rosway record --full --screen=" + (g_panelScreen ? g_panelScreen->name() : QString()), "desktop"); open(TR("Zaznaczony obszar"), "rosway record --region", "rw_crop"); v->addWidget(caption(TR("Dźwięk")));
            v->addWidget(chips({{0, TR("Brak")}, {1, TR("Komputer")}, {2, TR("Mikrofon")}, {3, TR("Oba")}}, cfg().value("record/sound", 1).toInt(), [](int x) { cfg().setValue("record/sound", x); cfg().sync(); })); v->addSpacing(10); open(TR("Program do nagrywania"), "rosway record", "rw_film", TR("Opóźnienie, płynność i wskaźnik")); }
        return TR("Nagraj ekran");
    }
    QString lock() { open(TR("Zablokuj teraz"), "rosway lock", "rw_lock"); password(); open(TR("Opcje zasilania…"), "control powercfg", "rw_settings"); return TR("Blokada ekranu"); }
    QString off() {
        open(TR("Uśpij"), "systemctl suspend", "rw_moon"); open(TR("Zablokuj"), "rosway lock", "rw_lock"); twice(TR("Wyloguj"), "rw_side", [] { QProcess::startDetached("labwc", {"--exit"}); }); twice(TR("Uruchom ponownie"), "rw_update", [] { QProcess::startDetached("systemctl", {"reboot"}); }); twice(TR("Wyłącz komputer"), "rw_power", [] { QProcess::startDetached("systemctl", {"poweroff"}); }); open(TR("Okno zamykania systemu"), "rosway shutdown", "desktop"); return TR("Zamknij system");
    }
    QString update_() { for (auto [k, n] : {std::pair("update/rosway", TR("Nowe wersje AtomDE")), std::pair("update/apt", TR("Pakiety deb, Snap i Flatpak"))}) toggle(n, TR("Sprawdzaj raz na dobę i powiadamiaj"), "rw_update", cfg().value(k, true).toBool(), [k = QString(k)](bool b) { cfg().setValue(k, b); cfg().sync(); }); open(TR("Sprawdź teraz"), "wupdmgr", "rw_globe"); return TR("Aktualizacje"); }
    QString program() {
        for (auto &e : appEntries()) if (appId(e) == id) { auto o = add(new Opt(TR("Otwórz"), {}, "window", Opt::Arrow)); o->pic = entryIcon(e.icon); connect(o, &Button::clicked, this, [this, e] { if (insidePanel(id) && embed) embed(id); else leave([e] { runEntry(e); }); });
            v->addWidget(caption(TR("Uruchamiaj"))); v->addWidget(chips({{0, TR("We własnym oknie")}, {1, TR("W panelu bocznym")}}, insidePanel(id), [id = id](int x) { setInsidePanel(id, x); })); v->addSpacing(10);
            toggle(TR("Uruchamiaj po zalogowaniu"), {}, "rw_start", startsUp(e), [e](bool b) { setStartsUp(e, b); }); return e.name; } return {};
    }
    QString home() {   // urządzenie Home Assistant
        const QString e = id.mid(3); auto o = add(new Opt(TR("Włączone"), {}, hassSign(e.section('.', 0, 0)), hassTwo(e.section('.', 0, 0)) ? Opt::Switch : Opt::Plain)); if (hassFire(e.section('.', 0, 0))) o->setText(TR("Uruchom")); connect(o, &Button::clicked, o, [e] { hassAct(Hass::get().ents.value(e)); });
        const QString d = e.section('.', 0, 0); Level *l = nullptr; if (d == "light" || d == "cover") { v->addWidget(caption(d == "light" ? TR("Jasność") : TR("Położenie"))); l = new Level({}, hassSign(d), hassSign(d)); l->mute->setEnabled(false); l->mute->setToolTip({}); if (d == "light") l->s->setMinimum(1); v->addWidget(l); auto t = new QTimer(l); t->setSingleShot(true); t->setInterval(200); l->moved = [t](int) { t->start(); }; connect(t, &QTimer::timeout, l, [l, e, d] { if (d == "light") Hass::get().call(e, "turn_on", {{"brightness_pct", l->s->value()}}); else Hass::get().call(e, "set_cover_position", {{"position", l->s->value()}}); }); }
        auto show = [this, o, l, e, d] { auto x = Hass::get().ents.value(e); o->setEnabled(x.ok()); o->set(hassOn(x)); o->say(x.ok() ? hassTwo(d) ? onOff(hassOn(x)) : QString() : TR("Niedostępne")); if (l) { l->setEnabled(x.ok()); const auto a = d == "light" ? x.attr["brightness"] : x.attr["current_position"]; l->set(a.isDouble() ? d == "light" ? qMax(1, qRound(a.toDouble() / 2.55)) : a.toInt() : 0, false); } done(); };
        connect(&Hass::get(), &Hass::changed, this, show); show(); return Hass::get().ents.value(e, {e, {}, {}}).name();
    }
};
