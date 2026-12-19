// Styl Qt motywu Materia: to, czego nie da się wyrazić częściami .msstyles (pola, menu, zakładki, paski przewijania).
// Dołączany na końcu theme.cpp, dziedziczy po RosStyle.
#pragma once
class MateriaStyle : public RosStyle {
    static QColor over(QColor base, QColor c) { double a = c.alphaF(); return QColor::fromRgbF(base.redF() * (1 - a) + c.redF() * a, base.greenF() * (1 - a) + c.greenF() * a, base.blueF() * (1 - a) + c.blueF() * a); }
    static QColor text(const QStyleOption *o) { return t().sys(o->state & State_Enabled ? "windowtext" : "graytext"); }
    // pole: wypełnienie 4%, zaokrąglona góra, linia na dole (2 px w kolorze głównym przy fokusie)
    static void field(QPainter *p, QRect r, QStyle::State s) {
        bool en = s & State_Enabled, fo = en && (s & State_HasFocus); p->save(); p->setRenderHint(QPainter::Antialiasing); p->setClipRect(r); p->setPen(Qt::NoPen);
        p->setBrush(over(t().sys("btnface"), t().ink(fo ? .1 : en && (s & State_MouseOver) ? .08 : .05))); p->drawRoundedRect(QRectF(r).adjusted(0, 0, 0, 6), 4, 4); p->setRenderHint(QPainter::Antialiasing, false);
        if (fo) p->fillRect(r.x(), r.bottom() - 1, r.width(), 2, t().sys("primary")); else p->fillRect(r.x(), r.bottom(), r.width(), 1, t().ink(en ? .3 : .12)); p->restore();
    }
public:
    int pixelMetric(PixelMetric m, const QStyleOption *o, const QWidget *w) const override {
        switch (m) {
        case PM_ScrollBarExtent: return 12;
        case PM_ScrollBarSliderMin: return 28;
        case PM_MenuVMargin: return 4;
        case PM_MenuHMargin: return 0;
        case PM_IndicatorWidth: case PM_IndicatorHeight: case PM_ExclusiveIndicatorWidth: case PM_ExclusiveIndicatorHeight: return 16;
        case PM_SliderLength: return 14;
        default: return RosStyle::pixelMetric(m, o, w);
        }
    }
    QSize sizeFromContents(ContentsType c, const QStyleOption *o, const QSize &sz, const QWidget *w) const override {
        QSize s = RosStyle::sizeFromContents(c, o, sz, w);
        if (c == CT_MenuItem) { auto m = static_cast<const QStyleOptionMenuItem *>(o); return m->menuItemType == QStyleOptionMenuItem::Separator ? QSize(10, 9) : QSize(s.width() + 8, w && w->property("bigIcons").toBool() ? 32 : 28); }
        if (c == CT_MenuBarItem) return s + QSize(6, 4);
        if (c == CT_TabBarTab) return s + QSize(14, 8);
        if (c == CT_PushButton) return s.expandedTo({80, 28});
        if (c == CT_ItemViewItem) return s.expandedTo({0, 22});
        if (c == CT_HeaderSection) return s.expandedTo({0, 26});
        return s;
    }
    void drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        const bool en = o->state & State_Enabled, hov = o->state & State_MouseOver, dn = o->state & (State_Sunken | State_On);
        switch (e) {
        case PE_PanelButtonCommand: case PE_PanelButtonBevel: {
            bool def = false; if (auto b = qstyleoption_cast<const QStyleOptionButton *>(o)) def = b->features & QStyleOptionButton::DefaultButton;
            t().draw(p, o->rect, "Button.Pushbutton", !en ? 4 : def ? (dn ? 7 : hov ? 6 : 5) : dn ? 3 : hov || (o->state & State_HasFocus && o->state & State_KeyboardFocusChange) ? 2 : 1); return;
        }
        case PE_FrameFocusRect: if (o->state & State_KeyboardFocusChange) { p->save(); p->setRenderHint(QPainter::Antialiasing); p->setPen(t().ink(.38)); p->setBrush(Qt::NoBrush); p->drawRoundedRect(QRectF(o->rect).adjusted(.5, .5, -.5, -.5), 3, 3); p->restore(); } return;
        case PE_PanelLineEdit: {
            auto f = qstyleoption_cast<const QStyleOptionFrame *>(o); QWidget *pw = w ? w->parentWidget() : nullptr;
            if (f && f->lineWidth > 0) field(p, o->rect, o->state); else if (!qobject_cast<QComboBox *>(pw) && !qobject_cast<QAbstractSpinBox *>(pw)) p->fillRect(o->rect, o->palette.brush(QPalette::Base));
            return;
        }
        case PE_FrameLineEdit: return;
        case PE_Frame: border(p, o->rect, over(t().sys("btnface"), t().ink(.14))); return;
        case PE_FrameMenu: border(p, o->rect, over(t().sys("menu"), t().ink(.14))); return;
        case PE_IndicatorToolBarSeparator: p->fillRect(o->rect.center().x(), o->rect.top() + 5, 1, o->rect.height() - 10, t().ink(.12)); return;
        case PE_IndicatorArrowDown: t().draw(p, o->rect, "Combobox.DropDownButton", en ? 1 : 4); return;
        case PE_IndicatorArrowUp: t().draw(p, o->rect, "Spin.Up", en ? 1 : 4); return;
        default: RosStyle::drawPrimitive(e, o, p, w);
        }
    }
    void drawControl(ControlElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        if (e == CE_ComboBoxLabel && (o->state & State_HasFocus)) if (auto cb = qstyleoption_cast<const QStyleOptionComboBox *>(o)) {   // zaznaczenie nie ma tu tła, więc napis zostaje w zwykłym kolorze
            QStyleOptionComboBox x = *cb; x.state &= ~State_HasFocus; drawControl(e, &x, p, w); return; }
        switch (e) {
        case CE_PushButtonLabel: if (auto b = qstyleoption_cast<const QStyleOptionButton *>(o)) { QStyleOptionButton c(*b); if ((b->features & QStyleOptionButton::DefaultButton) && (o->state & State_Enabled)) c.palette.setColor(QPalette::ButtonText, t().sys("onprimary")); RosStyle::drawControl(e, &c, p, w); return; } break;
        case CE_TabBarTabLabel: if (auto b = qstyleoption_cast<const QStyleOptionTab *>(o)) { QStyleOptionTab c(*b); if (o->state & State_Selected) c.palette.setColor(QPalette::WindowText, t().sys("primary")); RosStyle::drawControl(e, &c, p, w); return; } break;
        case CE_ItemViewItem: if (auto b = qstyleoption_cast<const QStyleOptionViewItem *>(o)) {   // zaznaczenie: $selected-overlay, tekst bez zmiany
            QStyleOptionViewItem c(*b); QColor k = t().sys("primary"); k.setAlphaF(.24); QColor bg = over(t().sys("window"), k);
            for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) { c.palette.setColor(g, QPalette::Highlight, bg); c.palette.setColor(g, QPalette::HighlightedText, t().sys("windowtext")); }
            RosStyle::drawControl(e, &c, p, w); return; } break;
        case CE_MenuBarItem: {
            auto m = static_cast<const QStyleOptionMenuItem *>(o); p->fillRect(o->rect, t().sys("menubar"));
            if ((o->state & State_Selected) && (o->state & State_Enabled)) t().draw(p, o->rect.adjusted(1, 1, -1, -1), "Toolbar.Button", o->state & State_Sunken ? 3 : 2);
            p->setPen(text(o)); p->drawText(o->rect, Qt::AlignCenter | Qt::TextHideMnemonic | Qt::TextSingleLine, m->text); return;
        }
        case CE_MenuItem: {
            auto m = static_cast<const QStyleOptionMenuItem *>(o); const QRect r = o->rect; const bool big = w && w->property("bigIcons").toBool(), en = o->state & State_Enabled; p->fillRect(r, t().sys("menu"));
            if (m->menuItemType == QStyleOptionMenuItem::Separator) { p->fillRect(r.x(), r.center().y(), r.width(), 1, t().ink(.12)); return; }
            if ((o->state & State_Selected) && en) p->fillRect(r, t().ink(.08));
            const int is = big ? 24 : 16, x = r.left() + (big ? 8 : 8); p->save();
            if (!m->icon.isNull()) m->icon.paint(p, x, r.top() + (r.height() - is) / 2, is, is, Qt::AlignCenter, en ? QIcon::Normal : QIcon::Disabled);
            else if (m->checkType != QStyleOptionMenuItem::NotCheckable) t().draw(p, QRect(x, r.top() + (r.height() - 16) / 2, 16, 16), m->checkType == QStyleOptionMenuItem::Exclusive ? "Button.Radiobutton" : "Button.Checkbox", (en ? 1 : 4) + (m->checked ? 4 : 0));
            QStringList tx = m->text.split('\t'); QFont f = m->font; if (m->menuItemType == QStyleOptionMenuItem::DefaultItem) f.setBold(true); p->setFont(f); p->setPen(text(o)); QRect tr = r.adjusted(big ? 42 : 34, 0, -20, 0);
            p->drawText(tr, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextHideMnemonic | Qt::TextSingleLine, tx[0]);
            if (tx.size() > 1) { p->setPen(t().ink(.6)); p->drawText(tr, Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, tx[1]); }
            if (m->menuItemType == QStyleOptionMenuItem::SubMenu) t().draw(p, QRect(r.right() - 20, r.top(), 16, r.height()), "TreeView.Glyph", 1);
            p->restore(); return;
        }
        default: break;
        }
        RosStyle::drawControl(e, o, p, w);
    }
    void drawComplexControl(ComplexControl c, const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const override {
        const bool en = o->state & State_Enabled;
        if (c == CC_ComboBox) { auto b = static_cast<const QStyleOptionComboBox *>(o); if (b->frame) field(p, o->rect, o->state); t().draw(p, subControlRect(c, o, SC_ComboBoxArrow, w), "Combobox.DropDownButton", en ? 1 : 4); p->setPen(text(o)); return; }
        if (c == CC_SpinBox) {
            field(p, o->rect, o->state);
            for (auto [sc, cl] : {std::pair(SC_SpinBoxUp, "Spin.Up"), std::pair(SC_SpinBoxDown, "Spin.Down")}) { bool act = o->activeSubControls == sc; t().draw(p, proxy()->subControlRect(c, o, sc, w), cl, !en ? 1 : act && (o->state & State_Sunken) ? 3 : act ? 2 : 1); }
            return;
        }
        if (c == CC_ScrollBar) {
            auto s = static_cast<const QStyleOptionSlider *>(o); bool h = s->orientation == Qt::Horizontal; p->fillRect(o->rect, t().sys("window")); QRect r = subControlRect(c, o, SC_ScrollBarSlider, w);
            if (en && s->maximum > s->minimum) t().draw(p, r, h ? "ScrollBar.ThumbBtnHorz" : "ScrollBar.ThumbBtnVert", o->state & State_Sunken && o->activeSubControls & SC_ScrollBarSlider ? 3 : o->state & State_MouseOver ? 2 : 1); return;
        }
        if (c == CC_Slider) {   // przebyta część rowka w kolorze głównym
            RosStyle::drawComplexControl(c, o, p, w); auto s = static_cast<const QStyleOptionSlider *>(o); if (!en) return; QRect r = o->rect, hr = proxy()->subControlRect(c, o, SC_SliderHandle, w); QPoint m = hr.center();
            QRect a = s->orientation == Qt::Horizontal ? (s->upsideDown ? QRect(m.x(), r.center().y(), r.right() - m.x(), 2) : QRect(r.x(), r.center().y(), m.x() - r.x(), 2)) : (s->upsideDown ? QRect(r.center().x(), m.y(), 2, r.bottom() - m.y()) : QRect(r.center().x(), r.y(), 2, m.y() - r.y()));
            p->fillRect(a, t().sys("primary")); t().draw(p, hr, "TrackBar.Thumb", st4(o)); return;
        }
        RosStyle::drawComplexControl(c, o, p, w);
    }
    QRect subControlRect(ComplexControl c, const QStyleOptionComplex *o, SubControl s, const QWidget *w) const override {
        if (c == CC_ComboBox && s == SC_ComboBoxEditField) return o->rect.adjusted(6, 1, -20, -2);
        if (c == CC_ScrollBar) {   // bez przycisków ze strzałkami
            auto b = static_cast<const QStyleOptionSlider *>(o); bool h = b->orientation == Qt::Horizontal; const QRect r = o->rect; int len = h ? r.width() : r.height(); double range = double(b->maximum) - b->minimum;
            int sl = range > 0 ? qBound(qMin(28, len), int(len * double(b->pageStep) / (range + b->pageStep)), len) : len, at = sliderPositionFromValue(b->minimum, b->maximum, b->sliderPosition, len - sl, b->upsideDown);
            auto cut = [&](int a, int n) { return h ? QRect(r.x() + a, r.y(), n, r.height()) : QRect(r.x(), r.y() + a, r.width(), n); };
            switch (s) { case SC_ScrollBarSlider: return cut(at, sl); case SC_ScrollBarSubPage: return cut(0, at); case SC_ScrollBarAddPage: return cut(at + sl, len - at - sl); case SC_ScrollBarGroove: return r; default: return {}; }
        }
        return RosStyle::subControlRect(c, o, s, w);
    }
};
