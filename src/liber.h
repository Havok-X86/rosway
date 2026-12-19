// Styl Qt motywów w stylu LiberNT; dołączany na końcu theme.cpp po materia.h. Różnice względem Materii: pola i menu z obwódką, zaokrąglone menu.
#pragma once
class LiberStyle : public MateriaStyle {
    static void round(QPainter *p, QRectF r, QColor fill, QColor line, double rad) { p->save(); p->setRenderHint(QPainter::Antialiasing); p->setBrush(fill); p->setPen(line.isValid() ? QPen(line, 1) : QPen(Qt::NoPen)); p->drawRoundedRect(line.isValid() ? r.adjusted(.5, .5, -.5, -.5) : r, rad, rad); p->restore(); }
    static QColor mix(QColor b, QColor c) { double a = c.alphaF(); return QColor::fromRgbF(b.redF() * (1 - a) + c.redF() * a, b.greenF() * (1 - a) + c.greenF() * a, b.blueF() * (1 - a) + c.blueF() * a); }
    static void field(QPainter *p, QRect r, QStyle::State s) {
        const bool en = s & State_Enabled, fo = en && (s & State_HasFocus), d = t().dark(); QColor w(Qt::white); w.setAlphaF(d ? (fo ? 0 : en && (s & State_MouseOver) ? .0824 : .0588) : en ? .7422 : .3);
        p->fillRect(r, t().sys("btnface")); round(p, r, d && fo ? QColor(0x1f, 0x1f, 0x1f) : w, t().ink(.0706), 4);
        p->save(); p->setRenderHint(QPainter::Antialiasing); p->setClipRect(r.x(), r.bottom() - (fo ? 1 : 0), r.width(), 2); p->setBrush(Qt::NoBrush); p->setPen(QPen(fo ? t().sys("primary") : t().ink(en ? .45 : .1), fo ? 2 : 1)); p->drawRoundedRect(QRectF(r).adjusted(.5, .5, -.5, fo ? -1 : -.5), 4, 4); p->restore();
    }
    static bool rounded(const QWidget *w) { return w && w->property("liberRound").toBool(); }
public:
    using MateriaStyle::polish; using MateriaStyle::unpolish;
    void polish(QWidget *w) override { if (qobject_cast<QMenu *>(w) && !w->testAttribute(Qt::WA_WState_Created)) { w->setAttribute(Qt::WA_TranslucentBackground); w->setProperty("liberRound", true); } MateriaStyle::polish(w); }   // przezroczyste rogi tylko, gdy okno jeszcze nie powstało
    void unpolish(QWidget *w) override { if (rounded(w)) { w->setAttribute(Qt::WA_TranslucentBackground, false); w->setAttribute(Qt::WA_NoSystemBackground, false); w->setProperty("liberRound", QVariant()); } MateriaStyle::unpolish(w); }
    int pixelMetric(PixelMetric m, const QStyleOption *o, const QWidget *w) const override {
        switch (m) { case PM_MenuHMargin: return 4; case PM_SliderLength: return 18; case PM_SliderThickness: return 22; default: return MateriaStyle::pixelMetric(m, o, w); }
    }
    QSize sizeFromContents(ContentsType c, const QStyleOption *o, const QSize &sz, const QWidget *w) const override { QSize s = MateriaStyle::sizeFromContents(c, o, sz, w); return c == CT_PushButton ? s.expandedTo({88, 28}) : c == CT_TabBarTab ? s - QSize(10, 0) : s; }
    void drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        switch (e) {
        case PE_PanelMenu: if (rounded(w)) round(p, o->rect, t().sys("menu"), mix(t().sys("menu"), t().ink(.14)), 8); else p->fillRect(o->rect, t().sys("menu")); return;
        case PE_FrameMenu: if (!rounded(w)) border(p, o->rect, mix(t().sys("menu"), t().ink(.14))); return;
        case PE_PanelButtonTool: if (w && w->property("flatImage").toBool()) { if (o->state & (State_MouseOver | State_Sunken)) liber::cell(p, o->rect.adjusted(-3, -4, 3, 4), liber::bar() != 0, false, true, o->state & State_Sunken, 0); return; } break;
        case PE_PanelLineEdit: {
            auto f = qstyleoption_cast<const QStyleOptionFrame *>(o); if (f && f->lineWidth > 0) { field(p, o->rect, o->state); return; } break;
        }
        case PE_Frame: border(p, o->rect, mix(t().sys("btnface"), t().ink(.1))); return;
        default: break;
        }
        MateriaStyle::drawPrimitive(e, o, p, w);
    }
    void drawControl(ControlElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        if (e == CE_MenuItem) {   // tło rysuje PE_PanelMenu, zaznaczenie jako zaokrąglony prostokąt
            auto m = static_cast<const QStyleOptionMenuItem *>(o); const QRect r = o->rect; const bool big = w && w->property("bigIcons").toBool(), en = o->state & State_Enabled;
            if (m->menuItemType == QStyleOptionMenuItem::Separator) { p->fillRect(r.x() + 4, r.center().y(), r.width() - 8, 1, t().ink(.0824)); return; }
            if ((o->state & State_Selected) && en) round(p, r.adjusted(0, 1, 0, -1), t().ink(t().dark() ? .0824 : .06), {}, 4);
            const int is = big ? 24 : 16, x = r.left() + 8; p->save();
            if (!m->icon.isNull()) m->icon.paint(p, x, r.top() + (r.height() - is) / 2, is, is, Qt::AlignCenter, en ? QIcon::Normal : QIcon::Disabled);
            else if (m->checked) { p->setRenderHint(QPainter::Antialiasing); p->setPen(QPen(t().ink(en ? .9 : .36), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p->setBrush(Qt::NoBrush); QPointF k(x + 8, QRectF(r).center().y()); if (m->checkType == QStyleOptionMenuItem::Exclusive) { p->setBrush(t().ink(.9)); p->drawEllipse(k, 2, 2); } else p->drawPolyline(QPolygonF({k + QPointF(-4, 0), k + QPointF(-1, 3), k + QPointF(5, -3)})); }
            QStringList tx = m->text.split('\t'); QFont f = m->font; if (m->menuItemType == QStyleOptionMenuItem::DefaultItem) f.setBold(true); p->setFont(f); p->setPen(t().sys(en ? "menutext" : "graytext")); QRect tr = r.adjusted(big ? 42 : 34, 0, -20, 0);
            p->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextHideMnemonic | Qt::TextSingleLine, tx[0]); if (tx.size() > 1) { p->setPen(t().ink(.6)); p->drawText(tr, Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, tx[1]); }
            p->restore(); if (m->menuItemType == QStyleOptionMenuItem::SubMenu) t().draw(p, QRect(r.right() - 20, r.top(), 16, r.height()), "TreeView.Glyph", 1); return;
        }
        if (e == CE_TabBarTabLabel) { RosStyle::drawControl(e, o, p, w); return; }   // napis zakładki bez koloru akcentu
        if (e == CE_ItemViewItem) if (auto b = qstyleoption_cast<const QStyleOptionViewItem *>(o)) {
            QStyleOptionViewItem c(*b); QColor bg = mix(t().sys("window"), t().ink(t().dark() ? .09 : .07));
            for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) { c.palette.setColor(g, QPalette::Highlight, bg); c.palette.setColor(g, QPalette::HighlightedText, t().sys("windowtext")); }
            RosStyle::drawControl(e, &c, p, w); return;
        }
        MateriaStyle::drawControl(e, o, p, w);
    }
    void drawComplexControl(ComplexControl c, const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const override {
        const bool en = o->state & State_Enabled;
        if (c == CC_ComboBox) { auto b = static_cast<const QStyleOptionComboBox *>(o); if (b->frame) field(p, o->rect, b->editable ? o->state : o->state & ~State_HasFocus); t().draw(p, subControlRect(c, o, SC_ComboBoxArrow, w), "Combobox.DropDownButton", en ? 1 : 4); p->setPen(t().sys(en ? "windowtext" : "graytext")); return; }
        if (c == CC_SpinBox) {
            field(p, o->rect, o->state);
            for (auto [sc, cl] : {std::pair(SC_SpinBoxUp, "Spin.Up"), std::pair(SC_SpinBoxDown, "Spin.Down")}) { bool act = o->activeSubControls == sc; t().draw(p, proxy()->subControlRect(c, o, sc, w), cl, !en ? 4 : act && (o->state & State_Sunken) ? 3 : act ? 2 : 1); }
            return;
        }
        if (c == CC_Slider) {   // przebyta część rowka w kolorze akcentu (4 px)
            RosStyle::drawComplexControl(c, o, p, w); auto s = static_cast<const QStyleOptionSlider *>(o); if (!en) return; const QRectF r = o->rect; const QRect hr = proxy()->subControlRect(c, o, SC_SliderHandle, w); const QPointF m = QRectF(hr).center(), k = r.center();
            QRectF a = s->orientation == Qt::Horizontal ? (s->upsideDown ? QRectF(m.x(), k.y() - 2, r.right() - m.x(), 4) : QRectF(r.x(), k.y() - 2, m.x() - r.x(), 4)) : (s->upsideDown ? QRectF(k.x() - 2, m.y(), 4, r.bottom() - m.y()) : QRectF(k.x() - 2, r.y(), 4, m.y() - r.y()));
            round(p, a, t().sys("primary"), {}, 2); t().draw(p, hr, "TrackBar.Thumb", st4(o)); return;
        }
        MateriaStyle::drawComplexControl(c, o, p, w);
    }
};
