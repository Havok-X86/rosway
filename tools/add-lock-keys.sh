#!/bin/sh
# dopisuje skróty blokady i przycisków zasilania do istniejącego rc.xml labwc
f="$1"; [ -f "$f" ] && ! grep -q 'rosway lock' "$f" && sed -i 's|\(    <keybind key="S-Print">\)|    <keybind key="W-l"><action name="Execute" command="rosway lock"/></keybind>\n    <keybind key="XF86PowerOff"><action name="Execute" command="rosway powerbutton power"/></keybind>\n    <keybind key="XF86Sleep"><action name="Execute" command="rosway powerbutton sleep"/></keybind>\n\1|' "$f"
# Alt+Tab: przełącznik RosWay (jak w ReactOS) zamiast wbudowanego w labwc
[ -f "$f" ] && sed -i 's|<keybind key="A-Tab"><action name="NextWindow"/></keybind>|<keybind key="A-Tab"><action name="Execute" command="rosway alttab"/></keybind>|; s|<keybind key="A-S-Tab"><action name="PreviousWindow"/></keybind>|<keybind key="A-S-Tab"><action name="Execute" command="rosway alttab-back"/></keybind>|' "$f"
# Win+Shift+S: okno narzędzia do zrzutów ekranu (wcześniejsze Ctrl+Shift+S zamieniane)
[ -f "$f" ] && sed -i 's|<keybind key="C-S-s"><action name="Execute" command="rosway screenshot"/>|<keybind key="W-S-s"><action name="Execute" command="rosway screenshot"/>|' "$f"
[ -f "$f" ] && ! grep -q 'key="W-S-s"' "$f" && sed -i 's|^\(    <keybind key="S-Print">.*\)$|\1\n    <keybind key="W-S-s"><action name="Execute" command="rosway screenshot"/></keybind>|' "$f"
