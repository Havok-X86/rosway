// Odpowiednik uxtheme: czyta theme.ini i mapy bitowe z ReactOS .msstyles i rysuje nimi kontrolki Qt.
#include "ros.h"
#include <QStyleFactory>
namespace ros {
Theme &Theme::get() { static Theme t; return t; }
QStringList Theme::available() { return QDir(dataDir() + "/themes").entryList(QDir::Dirs | QDir::NoDotAndDotDot) << materiaName() << materiaDarkName() << liberName() << liberDarkName() << classicName(); }
QStringList Theme::schemesOf(const QString &t) { return t == classicName() ? schemeNames() : QStringList(); }
void Theme::load(const QString &n, int scheme) {
    if (n == classicName()) { loadClassic(scheme); return; }
    if (n == materiaName() || n == materiaDarkName()) { loadMateria(n == materiaDarkName()); return; }
    if (n == liberName() || n == liberDarkName()) { loadLiber(n == liberDarkName()); return; }
    QFile f(dataDir() + "/themes/" + n + "/theme.ini");
    if (!f.open(QIODevice::ReadOnly)) { qWarning() << "brak motywu" << n; return; }
    m_name = n; m_scheme = 0; m_sec.clear(); m_img.clear();
    QHash<QString, QString> *cur = nullptr;
    for (QString l : QString::fromUtf8(f.readAll()).split('\n')) {
        l = l.trimmed();
        if (l.startsWith('[')) cur = &m_sec[l.mid(1, l.indexOf(']') - 1).toLower()];
        else if (int i = l.indexOf('='); i > 0 && cur) { QString k = l.left(i).trimmed().toLower(); if (!cur->contains(k)) (*cur)[k] = l.mid(i + 1).trimmed(); }
    }
}
const QHash<QString, QString> *Theme::sec(QString c) const {
    c = c.toLower();
    auto it = m_sec.find(c);
    if (it == m_sec.end() && c.contains("::")) it = m_sec.find(c.mid(c.indexOf("::") + 2));   // klasa bazowa
    return it == m_sec.end() ? nullptr : &*it;
}
QString Theme::value(const QString &c, const QString &k) const { auto s = sec(c); return s ? s->value(k) : QString(); }
QColor Theme::color(const QString &c, const QString &k, const QColor &def) const {
    QStringList v = value(c, k).simplified().split(' ');
    return v.size() < 3 ? def : QColor(v[0].toInt(), v[1].toInt(), v[2].toInt());
}
QFont Theme::font(const QString &c, const QString &k) const {
    QStringList v = value(c, k).split(',');
    if (v.size() < 2) v = {"Tahoma", "8"};
    QFont f(v[0].trimmed()); f.setPointSize(qMax(8, v[1].trimmed().toInt())); f.setBold(v.value(2).trimmed().toLower() == "bold");
    return f;
}
QPixmap Theme::image(QString file) const {
    QString n = file.replace('\\', '_').toUpper(); n.truncate(n.lastIndexOf('.'));
    auto it = m_img.find(n);
    if (it != m_img.end()) return *it;
    return m_img[n] = QPixmap(dataDir() + "/themes/" + m_name + "/" + n + ".png");
}
QSize Theme::partSize(const QString &c) const {
    if (classic()) return c.startsWith("Start") ? QSize(38 + QFontMetrics(startFont()).horizontalAdvance("Start"), 24) : QSize();
    if (liber()) return c.startsWith("Start") ? QSize(40, 30) : QSize();
    if (materia()) return c.startsWith("Start") ? QSize(44 + QFontMetrics(startFont()).horizontalAdvance("Start"), 30) : QSize();
    auto s = sec(c); if (!s) return {};
    QPixmap p = image(s->value("imagefile", s->value("imagefile1")));
    return {p.width(), p.height() / qMax(1, s->value("imagecount", "1").toInt())};
}
bool Theme::draw(QPainter *p, const QRect &r, const QString &cls, int st) const {
    if (classic()) return !r.isEmpty() && drawClassic(p, r, cls, st);
    if (liber()) return !r.isEmpty() && drawLiber(p, r, cls, st);
    if (materia()) return !r.isEmpty() && drawMateria(p, r, cls, st);
    auto s = sec(cls);
    if (!s || r.isEmpty()) return false;
    QString bg = s->value("bgtype").toLower();
    if (bg == "none") return true;
    if (bg == "borderfill") {
        p->fillRect(r, color(cls, "fillcolor", Qt::white));
        if (s->value("bordersize", "1").toInt()) { p->setPen(color(cls, "bordercolor", Qt::gray)); p->drawRect(r.adjusted(0, 0, -1, -1)); }
        return true;
    }
    QString file = s->value("imagefile");
    if (file.isEmpty()) file = s->value("imagefile1");
    QPixmap im = image(file);
    if (im.isNull()) return false;
    int n = qMax(1, s->value("imagecount", "1").toInt()); st = qBound(1, st, n);
    bool horiz = s->value("imagelayout").toLower() == "horizontal";
    int W = horiz ? im.width() / n : im.width(), H = horiz ? im.height() : im.height() / n;
    QRect src = horiz ? QRect(W * (st - 1), 0, W, H) : QRect(0, H * (st - 1), W, H);
    if (s->value("sizingtype").toLower() == "truesize")
        p->drawPixmap(QPoint(r.x() + (r.width() - W) / 2, r.y() + (r.height() - H) / 2), im, src);
    else {
        QStringList m = s->value("sizingmargins", "0,0,0,0").split(',');
        int L = qMin(m.value(0).toInt(), r.width() / 2), R = qMin(m.value(1).toInt(), r.width() - L), T = qMin(m.value(2).toInt(), r.height() / 2), B = qMin(m.value(3).toInt(), r.height() - T);
        L = qMin(L, W - 1); R = qMin(R, W - L); T = qMin(T, H - 1); B = qMin(B, H - T);
        int sx[4] = {0, L, W - R, W}, sy[4] = {0, T, H - B, H}, dx[4] = {0, L, r.width() - R, r.width()}, dy[4] = {0, T, r.height() - B, r.height()};
        for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) {
            QRect d(r.x() + dx[i], r.y() + dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]), q(src.x() + sx[i], src.y() + sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j]);
            if (d.isEmpty()) continue;
            if (q.width() <= 0) { q.setWidth(1); q.moveLeft(qMin(q.left(), src.right())); }
            if (q.height() <= 0) { q.setHeight(1); q.moveTop(qMin(q.top(), src.bottom())); }
            p->drawPixmap(d, im, q);
        }
    }
    QString g = s->value("glyphimagefile");
    if (g.isEmpty() && s->value("glyphtype").toLower() == "imageglyph" && s->contains("imagefile1") && s->contains("imagefile")) g = s->value(r.width() > 13 && s->contains("imagefile2") ? "imagefile2" : "imagefile1");
    if (!g.isEmpty()) {
        QPixmap gi = image(g);
        if (!gi.isNull()) { int gh = gi.height() / n; p->drawPixmap(r.x() + (r.width() - gi.width()) / 2, r.y() + (r.height() - gh) / 2, gi, 0, gh * (st - 1), gi.width(), gh); }
    }
    return true;
}
QPalette Theme::palette() const {
    QPalette p(sys("btnface", {240, 240, 240}));
    QColor face = sys("btnface", {240, 240, 240}), gray = sys("graytext", {160, 160, 160});
    for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(g, QPalette::Window, face); p.setColor(g, QPalette::Button, face); p.setColor(g, QPalette::Base, Qt::white); p.setColor(g, QPalette::AlternateBase, {245, 245, 245});
        p.setColor(g, QPalette::Text, Qt::black); p.setColor(g, QPalette::WindowText, Qt::black); p.setColor(g, QPalette::ButtonText, Qt::black);
        p.setColor(g, QPalette::Highlight, sys("highlight", {0, 102, 214})); p.setColor(g, QPalette::HighlightedText, sys("highlighttext", Qt::white));
        p.setColor(g, QPalette::ToolTipBase, {255, 255, 225}); p.setColor(g, QPalette::ToolTipText, Qt::black);
    }
    if (classic()) for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(g, QPalette::Base, sys("window")); p.setColor(g, QPalette::AlternateBase, sys("window")); p.setColor(g, QPalette::Text, sys("windowtext")); p.setColor(g, QPalette::WindowText, sys("btntext")); p.setColor(g, QPalette::ButtonText, sys("btntext"));
        p.setColor(g, QPalette::Light, sys("btnhighlight")); p.setColor(g, QPalette::Midlight, sys("light3d")); p.setColor(g, QPalette::Dark, sys("btnshadow")); p.setColor(g, QPalette::Mid, sys("btnshadow")); p.setColor(g, QPalette::Shadow, sys("dkshadow3d"));
        p.setColor(g, QPalette::ToolTipBase, sys("infobk")); p.setColor(g, QPalette::ToolTipText, sys("infotext")); p.setColor(g, QPalette::Link, sys("hotlight"));
    }
    if (flat()) for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        for (auto r : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) p.setColor(g, r, sys("windowtext"));
        p.setColor(g, QPalette::Base, sys("window")); p.setColor(g, QPalette::AlternateBase, sys("btnface")); p.setColor(g, QPalette::PlaceholderText, sys("graytext")); p.setColor(g, QPalette::Accent, sys("primary"));
        p.setColor(g, QPalette::Light, sys("btnhighlight")); p.setColor(g, QPalette::Midlight, sys("light3d")); p.setColor(g, QPalette::Dark, sys("btnshadow")); p.setColor(g, QPalette::Mid, sys("btnshadow")); p.setColor(g, QPalette::Shadow, sys("dkshadow3d"));
        p.setColor(g, QPalette::ToolTipBase, sys("infobk")); p.setColor(g, QPalette::ToolTipText, sys("infotext")); p.setColor(g, QPalette::Link, sys("primary"));
    }
    for (auto r : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, gray);
    return p;
}

class RosStyle : public QProxyStyle {
public:
    RosStyle() : QProxyStyle(QStyleFactory::create("Windows")) {}
    static Theme &t() { return Theme::get(); }
    static int st4(const QStyleOption *o) { return !(o->state & State_Enabled) ? 4 : o->state & State_Sunken ? 3 : o->state & State_MouseOver ? 2 : 1; }
    void polish(QPalette &p) override { p = t().palette(); }
    using QProxyStyle::polish;
    void polish(QWidget *w) override {
        if (qobject_cast<QAbstractButton *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QScrollBar *>(w) || qobject_cast<QTabBar *>(w) || qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QSlider *>(w) || qobject_cast<QHeaderView *>(w))
            w->setAttribute(Qt::WA_Hover);
        QProxyStyle::polish(w);
    }
    static void border(QPainter *p, QRect r, QColor c) { p->save(); p->setBrush(Qt::NoBrush); p->setPen(c); p->drawRect(r.adjusted(0, 0, -1, -1)); p->restore(); }
    static QColor edge() { QColor c = t().color("edit", "bordercolor", {180, 180, 180}); return c.darker(118); }
    int pixelMetric(PixelMetric m, const QStyleOption *o, const QWidget *w) const override {
        switch (m) {
        case PM_ScrollBarExtent: return 16;
        case PM_ScrollBarSliderMin: return 16;
        case PM_DefaultFrameWidth: return t().classic() ? 2 : 1;
        case PM_SmallIconSize: case PM_ListViewIconSize: return w && w->property("bigIcons").toBool() ? 24 : 16;
        case PM_ToolBarIconSize: return 24;
        case PM_MenuPanelWidth: return t().classic() ? 2 : 1;
        case PM_MenuHMargin: case PM_MenuVMargin: return 1;
        case PM_IndicatorWidth: case PM_IndicatorHeight: case PM_ExclusiveIndicatorWidth: case PM_ExclusiveIndicatorHeight: return 13;
        case PM_ButtonShiftHorizontal: case PM_ButtonShiftVertical: return t().classic() ? 1 : 0;
        case PM_TabBarTabShiftVertical: return 0;
        case PM_SliderThickness: return 22;
        case PM_SliderLength: return 11;
        case PM_SubMenuOverlap: return -1;
        default: return QProxyStyle::pixelMetric(m, o, w);
        }
    }
    int styleHint(StyleHint h, const QStyleOption *o, const QWidget *w, QStyleHintReturn *r) const override {
        switch (h) {
        case SH_MenuBar_MouseTracking: case SH_Menu_MouseTracking: return 1;
        case SH_Menu_SubMenuPopupDelay: return 200;
        case SH_ComboBox_Popup: return 0;
        case SH_UnderlineShortcut: return 0;
        case SH_EtchDisabledText: return 0;
        case SH_ItemView_ShowDecorationSelected: return 0;
        default: return QProxyStyle::styleHint(h, o, w, r);
        }
    }
    QSize sizeFromContents(ContentsType c, const QStyleOption *o, const QSize &sz, const QWidget *w) const override {
        if (c == CT_MenuItem) {
            auto m = static_cast<const QStyleOptionMenuItem *>(o);
            bool big = w && w->property("bigIcons").toBool();
            if (m->menuItemType == QStyleOptionMenuItem::Separator) return {10, 7};
            QStringList tx = m->text.split('\t'); QFontMetrics fm(m->font);
            return {(big ? 40 : 28) + fm.horizontalAdvance(tx[0].remove('&')) + (tx.size() > 1 ? 24 + fm.horizontalAdvance(tx[1]) : 0) + 28, big ? 30 : 22};
        }
        if (c == CT_MenuBarItem) return sz + QSize(8, 2);
        if (c == CT_ItemViewItem) return QProxyStyle::sizeFromContents(c, o, sz, w).expandedTo({0, 18});
        if (c == CT_TabBarTab) return sz + QSize(4, 0);
        if (c == CT_PushButton) return QProxyStyle::sizeFromContents(c, o, sz, w).expandedTo({75, 23});
        return QProxyStyle::sizeFromContents(c, o, sz, w);
    }
    void drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        bool on = o->state & State_On;
        switch (e) {
        case PE_PanelButtonCommand: case PE_PanelButtonBevel: {
            bool def = false; if (auto b = qstyleoption_cast<const QStyleOptionButton *>(o)) def = b->features & QStyleOptionButton::DefaultButton;
            int s = !(o->state & State_Enabled) ? 4 : (o->state & State_Sunken) || on ? 3 : o->state & State_MouseOver ? 2 : def ? 5 : 1;
            if (t().draw(p, o->rect, "Button.Pushbutton", s)) return; break;
        }
        case PE_FrameDefaultButton: return;
        case PE_PanelButtonTool: {
            if (w && w->property("flatImage").toBool() && !t().classic()) return;
            int s = !(o->state & State_Enabled) ? 4 : on ? (o->state & State_MouseOver ? 6 : 5) : o->state & State_Sunken ? 3 : o->state & State_MouseOver ? 2 : 1;
            if (t().draw(p, o->rect, "Toolbar.Button", s)) return; break;
        }
        case PE_IndicatorCheckBox: if (t().draw(p, o->rect, "Button.Checkbox", st4(o) + (on ? 4 : o->state & State_NoChange ? 8 : 0))) return; break;
        case PE_IndicatorItemViewItemCheck: if (t().draw(p, o->rect, "Button.Checkbox", st4(o) + (on ? 4 : 0))) return; break;
        case PE_IndicatorRadioButton: if (t().draw(p, o->rect, "Button.Radiobutton", st4(o) + (on ? 4 : 0))) return; break;
        case PE_FrameGroupBox: if (t().draw(p, o->rect, "Button.Groupbox")) return; break;
        case PE_PanelLineEdit:
            p->fillRect(o->rect, o->palette.brush(QPalette::Base));
            if (auto f = qstyleoption_cast<const QStyleOptionFrame *>(o); t().classic()) { if (!(o->state & State_Enabled)) p->fillRect(o->rect, t().sys("btnface")); if (f && f->lineWidth > 0) t().edge(p, o->rect, Theme::Sunken); return; }
            if (auto f = qstyleoption_cast<const QStyleOptionFrame *>(o); f && f->lineWidth > 0) border(p, o->rect, o->state & State_HasFocus ? QColor(0, 102, 214) : edge());
            return;
        case PE_FrameLineEdit: case PE_Frame: if (t().classic()) { t().edge(p, o->rect, Theme::Sunken); return; } border(p, o->rect, edge()); return;
        case PE_FrameMenu: if (t().classic()) { t().edge(p, o->rect, Theme::Raised); return; } border(p, o->rect, {162, 162, 162}); return;
        case PE_PanelMenu: p->fillRect(o->rect, t().sys("menu", Qt::white)); return;
        case PE_FrameTabWidget: if (t().draw(p, o->rect, "Tab.Pane")) return; break;
        case PE_FrameTabBarBase: case PE_FrameStatusBarItem: return;
        case PE_PanelStatusBar: if (t().draw(p, o->rect, "Status")) return; break;
        case PE_IndicatorToolBarSeparator: if (t().classic()) { int x = o->rect.center().x(); p->setPen(t().sys("btnshadow")); p->drawLine(x, o->rect.top() + 2, x, o->rect.bottom() - 2); p->setPen(t().sys("btnhighlight")); p->drawLine(x + 1, o->rect.top() + 2, x + 1, o->rect.bottom() - 2); return; }
            p->setPen({205, 205, 205}); p->drawLine(o->rect.center().x(), o->rect.top() + 4, o->rect.center().x(), o->rect.bottom() - 4); return;
        case PE_IndicatorBranch:
            if (o->state & State_Children) { t().draw(p, o->rect, "TreeView.Glyph", o->state & State_Open ? 2 : 1); }
            return;
        default: break;
        }
        QProxyStyle::drawPrimitive(e, o, p, w);
    }
    void drawControl(ControlElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        switch (e) {
        case CE_MenuItem: drawMenuItem(static_cast<const QStyleOptionMenuItem *>(o), p, w); return;
        case CE_MenuEmptyArea: case CE_MenuHMargin: case CE_MenuVMargin: return;
        case CE_MenuBarEmptyArea: p->fillRect(o->rect, t().sys("menubar", {240, 240, 240})); return;
        case CE_MenuBarItem: {
            auto m = static_cast<const QStyleOptionMenuItem *>(o);
            bool s = (o->state & State_Selected) && (o->state & State_Enabled);
            if (t().classic()) {
                bool dn = s && (o->state & State_Sunken); p->fillRect(o->rect, t().sys("menubar")); if (s) t().edge(p, o->rect, dn ? Theme::ThinSunken : Theme::ThinRaised);
                p->setPen(t().sys(o->state & State_Enabled ? "menutext" : "graytext")); p->drawText(o->rect.translated(dn, dn), Qt::AlignCenter | Qt::TextHideMnemonic | Qt::TextSingleLine, m->text); return;
            }
            p->fillRect(o->rect, s ? t().sys("menuhilight", {220, 220, 220}) : t().sys("menubar", {240, 240, 240}));
            p->setPen(s && t().sys("menuhilight").lightness() < 128 ? Qt::white : Qt::black);
            p->drawText(o->rect, Qt::AlignCenter | Qt::TextHideMnemonic | Qt::TextSingleLine, m->text); return;
        }
        case CE_HeaderSection: if (t().draw(p, o->rect, "Header.HeaderItem", o->state & State_Sunken ? 3 : o->state & State_MouseOver ? 2 : 1)) return; break;
        case CE_HeaderEmptyArea: if (t().draw(p, o->rect, "Header")) return; break;
        case CE_TabBarTabShape: {
            bool sel = o->state & State_Selected;
            QRect r = o->rect; if (!sel) r.adjust(0, 2, 0, 0); else r.adjust(0, 0, 0, 1);
            if (t().draw(p, r, "Tab.TabItem", !(o->state & State_Enabled) ? 4 : sel ? 3 : o->state & State_MouseOver ? 2 : 1)) return; break;
        }
        case CE_ProgressBarGroove: if (t().draw(p, o->rect, "Progress.Bar")) return; break;
        case CE_ProgressBarContents: {
            auto b = static_cast<const QStyleOptionProgressBar *>(o); double f = b->maximum > b->minimum ? double(b->progress - b->minimum) / (b->maximum - b->minimum) : 0;
            QRect r = b->rect.adjusted(2, 2, -2, -2); r.setWidth(int(r.width() * f));
            if (r.width() > 0) t().draw(p, r, "Progress.Chunk"); return;
        }
        case CE_ToolBar: if (t().draw(p, o->rect, "Rebar")) return; break;
        case CE_ScrollBarSubLine: case CE_ScrollBarAddLine: {
            auto s = static_cast<const QStyleOptionSlider *>(o); bool add = e == CE_ScrollBarAddLine, h = s->orientation == Qt::Horizontal;
            if (t().draw(p, o->rect, "ScrollBar.ArrowBtn", (h ? 8 : 0) + (add ? 4 : 0) + st4(o))) return; break;
        }
        case CE_ScrollBarSubPage: case CE_ScrollBarAddPage: {
            auto s = static_cast<const QStyleOptionSlider *>(o);
            if (t().draw(p, o->rect, s->orientation == Qt::Horizontal ? "ScrollBar.LowerTrackHorz" : "ScrollBar.LowerTrackVert", 1)) return; break;
        }
        case CE_ScrollBarSlider: {
            auto s = static_cast<const QStyleOptionSlider *>(o); bool h = s->orientation == Qt::Horizontal;
            if (!(o->state & State_Enabled)) return;
            if (t().draw(p, o->rect, h ? "ScrollBar.ThumbBtnHorz" : "ScrollBar.ThumbBtnVert", st4(o))) { if ((h ? o->rect.width() : o->rect.height()) > 20) t().draw(p, o->rect, h ? "ScrollBar.GripperHorz" : "ScrollBar.GripperVert", st4(o)); return; }
            break;
        }
        default: break;
        }
        QProxyStyle::drawControl(e, o, p, w);
    }
    void drawMenuItem(const QStyleOptionMenuItem *m, QPainter *p, const QWidget *w) const {
        QRect r = m->rect; bool big = w && w->property("bigIcons").toBool(), en = m->state & State_Enabled, sel = (m->state & State_Selected) && en;
        p->fillRect(r, t().sys("menu", Qt::white));
        const bool cl = t().classic();
        if (cl && m->menuItemType == QStyleOptionMenuItem::Separator) { int y = r.center().y(); p->setPen(t().sys("btnshadow")); p->drawLine(r.left() + 1, y, r.right() - 1, y); p->setPen(t().sys("btnhighlight")); p->drawLine(r.left() + 1, y + 1, r.right() - 1, y + 1); return; }
        if (m->menuItemType == QStyleOptionMenuItem::Separator) { p->setPen({215, 215, 215}); p->drawLine(r.left() + (big ? 6 : 28), r.center().y(), r.right() - 4, r.center().y()); return; }
        QColor hi = t().sys(cl ? "highlight" : "menuhilight", {220, 220, 220});
        if (sel) p->fillRect(r, hi);
        QColor fg = !en ? t().sys("graytext", Qt::gray) : cl ? t().sys(sel ? "highlighttext" : "menutext") : sel && hi.lightness() < 128 ? QColor(Qt::white) : QColor(Qt::black);
        int is = big ? 24 : 16, x = r.left() + (big ? 6 : 5);
        if (!m->icon.isNull()) m->icon.paint(p, x, r.top() + (r.height() - is) / 2, is, is, Qt::AlignCenter, en ? QIcon::Normal : QIcon::Disabled);
        else if (m->checked) {
            p->setPen(fg); QFont f("Marlett"); f.setPixelSize(14); p->setFont(f);
            p->drawText(QRect(x, r.top(), is, r.height()), Qt::AlignCenter, m->checkType == QStyleOptionMenuItem::Exclusive ? "h" : "a");
        }
        QStringList tx = m->text.split('\t'); QFont f = m->font; if (m->menuItemType == QStyleOptionMenuItem::DefaultItem) f.setBold(true);
        p->setFont(f); p->setPen(fg);
        QRect tr = r.adjusted(big ? 38 : 28, 0, -20, 0);
        p->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextHideMnemonic | Qt::TextSingleLine, tx[0]);
        if (tx.size() > 1) p->drawText(tr, Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, tx[1]);
        if (m->menuItemType == QStyleOptionMenuItem::SubMenu) { QFont a("Marlett"); a.setPixelSize(14); p->setFont(a); p->drawText(QRect(r.right() - 18, r.top(), 16, r.height()), Qt::AlignCenter, "8"); }
    }
    void drawComplexControl(ComplexControl c, const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const override {
        if (c == CC_ComboBox) {
            auto b = static_cast<const QStyleOptionComboBox *>(o);
            if (t().classic()) {
                p->fillRect(o->rect, t().sys(o->state & State_Enabled ? "window" : "btnface")); if (b->frame) t().edge(p, o->rect, Theme::Sunken);
                if (!b->editable && (o->state & State_HasFocus) && (o->state & State_Enabled)) { p->fillRect(o->rect.adjusted(3, 3, -19, -3), t().sys("highlight")); p->setPen(t().sys("highlighttext")); }
                t().draw(p, {o->rect.right() - 17, o->rect.top() + 2, 16, o->rect.height() - 4}, "Combobox.DropDownButton", !(o->state & State_Enabled) ? 4 : (o->state & (State_Sunken | State_On)) ? 3 : 1); return;
            }
            p->fillRect(o->rect, o->state & State_Enabled ? QColor(Qt::white) : t().color("combobox(disabled)", "fillcolor", {235, 235, 228}));
            if (b->frame) border(p, o->rect, o->state & State_HasFocus ? QColor(0, 102, 214) : edge());
            if (!b->editable && (o->state & State_HasFocus) && (o->state & State_Enabled)) { p->fillRect(o->rect.adjusted(3, 3, -19, -3), o->palette.color(QPalette::Highlight)); p->setPen(o->palette.color(QPalette::HighlightedText)); }   // bez tła biały napis znikał
            QRect a(o->rect.right() - 17, o->rect.top() + 1, 17, o->rect.height() - 2);
            t().draw(p, a, "Combobox.DropDownButton", !(o->state & State_Enabled) ? 4 : (o->state & (State_Sunken | State_On)) ? 3 : o->state & State_MouseOver ? 2 : 1); return;
        }
        if (c == CC_SpinBox) {
            if (t().classic()) { p->fillRect(o->rect, t().sys("window")); t().edge(p, o->rect, Theme::Sunken); } else { p->fillRect(o->rect, Qt::white); border(p, o->rect, edge()); }
            for (auto [sc, cl] : {std::pair(SC_SpinBoxUp, "Spin.Up"), std::pair(SC_SpinBoxDown, "Spin.Down")}) {
                bool act = o->activeSubControls == sc; QRect r = proxy()->subControlRect(c, o, sc, w);
                t().draw(p, r, cl, act && (o->state & State_Sunken) ? 3 : act ? 2 : 1);
            }
            return;
        }
        if (c == CC_Slider) {
            auto s = static_cast<const QStyleOptionSlider *>(o); bool h = s->orientation == Qt::Horizontal; QRect r = o->rect, hr = proxy()->subControlRect(c, o, SC_SliderHandle, w);
            QRect tr = h ? QRect(r.left(), r.center().y() - 2, r.width(), 4) : QRect(r.center().x() - 2, r.top(), 4, r.height());
            // podziałka obok rowka, jak w kontrolce TrackBar
            if (int step = s->tickInterval; step > 0 && s->tickPosition != QSlider::NoTicks && s->maximum > s->minimum) {
                int len = h ? hr.width() : hr.height(), span = (h ? r.width() : r.height()) - len; p->save(); p->setPen(t().color(h ? "TrackBar.Tics" : "TrackBar.TicsVert", "Color", QColor(153, 153, 153)));
                for (int v = s->minimum; v <= s->maximum; v += step) {
                    int at = len / 2 + QStyle::sliderPositionFromValue(s->minimum, s->maximum, v, span, s->upsideDown);
                    if (h) { int x = r.left() + at; if (s->tickPosition & QSlider::TicksBelow) p->drawLine(x, r.bottom() - 2, x, r.bottom()); if (s->tickPosition & QSlider::TicksAbove) p->drawLine(x, r.top(), x, r.top() + 2); }
                    else { int y = r.top() + at; if (s->tickPosition & QSlider::TicksRight) p->drawLine(r.right() - 3, y, r.right(), y); if (s->tickPosition & QSlider::TicksLeft) p->drawLine(r.left(), y, r.left() + 3, y); }
                }
                p->restore();
            }
            if (int tw = h ? 0 : t().partSize("TrackBar.TrackVert").width(); tw > 4) tr = QRect(r.center().x() - tw / 2, r.top(), tw, r.height());   // rowek leży w środku szerszego obrazka
            t().draw(p, tr, h ? "TrackBar.Track" : "TrackBar.TrackVert");
            t().draw(p, hr, h ? "TrackBar.Thumb" : "TrackBar.ThumbVert", st4(o) == 4 ? 5 : st4(o)); return;
        }
        QProxyStyle::drawComplexControl(c, o, p, w);
    }
    QRect subControlRect(ComplexControl c, const QStyleOptionComplex *o, SubControl s, const QWidget *w) const override {
        if (c == CC_ComboBox && s == SC_ComboBoxEditField) return o->rect.adjusted(3, 2, -19, -2);
        if (c == CC_ComboBox && s == SC_ComboBoxArrow) return {o->rect.right() - 17, o->rect.top(), 18, o->rect.height()};
        return QProxyStyle::subControlRect(c, o, s, w);
    }
};
#include "materia.h"
#include "liber.h"
QStyle *createStyle() { return Theme::get().liber() ? static_cast<QStyle *>(new LiberStyle) : Theme::get().materia() ? static_cast<QStyle *>(new MateriaStyle) : new RosStyle; }

void applyTheme() {
    static QFileSystemWatcher *fw = nullptr;
    QString n = cfg().value("theme", Theme::defaultName()).toString();
    int sch = cfg().value("scheme", 0).toInt();
    if (n != Theme::get().name() || (Theme::get().classic() && sch != Theme::get().scheme())) {
        Theme::get().load(n, sch);
        qApp->setStyle(createStyle()); qApp->setPalette(Theme::get().palette());
        QFont f = Theme::get().font("sysmetrics", "msgboxfont"); QApplication::setFont(f);
        QFont mf = Theme::get().font("sysmetrics", "menufont"); QApplication::setFont(mf, "QMenu"); QApplication::setFont(mf, "QMenuBar");
        for (auto w : QApplication::allWidgets()) w->update();
    }
    if (!fw) {
        fw = new QFileSystemWatcher(qApp);
        QString f = cfg().fileName(); QDir().mkpath(QFileInfo(f).path()); fw->addPath(QFileInfo(f).path());
        auto t = new QTimer(qApp); t->setSingleShot(true); t->setInterval(150);
        QObject::connect(fw, &QFileSystemWatcher::directoryChanged, t, qOverload<>(&QTimer::start));
        QObject::connect(t, &QTimer::timeout, qApp, [] { cfg().sync(); applyTheme(); });
    }
}
}
