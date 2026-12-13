"""Regression checks for safe-by-default In-Game PRO onboarding.
These source-linked checks do not claim PS2 hardware compatibility.
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]

def read(path):
    return (ROOT / path).read_text(encoding="utf-8")

def has_code(source, snippet):
    return re.sub(r"\s+", "", snippet) in re.sub(r"\s+", "", source)

gui = read("src/gui.c")
menus = read("src/menusys.c")
system = read("src/system.c")

assert '"maizo_igr_menu", "maizo_igr_consent", "maizo_igr_notice_seen"' in gui
assert has_code(gui, "s->v[SD_IGR_ENABLE] = 0;")
assert has_code(gui, "s->v[SD_IGR_CONSENT] = 0;")
assert has_code(gui, "const int last = 11;")
assert "In-Game PRO: recurso experimental" in gui
assert "EXPERIMENTAL - DESATIVADO POR PADRAO" in gui
assert "Pode causar travamentos, tela preta ou" in gui
assert "impedir alguns jogos de iniciar." in gui
assert "Configuracoes > Jogos > MAIZO In-Game PRO." in gui
assert has_code(gui, 'sdChoice(base + 184, "Ativar MAIZO In-Game PRO?", sdToggle[s.v[SD_IGR_ENABLE]])')
assert has_code(gui, 'if (!welcomeSeen || !igrNoticeSeen)')
assert has_code(gui, "guiShowSetupDash(!welcomeSeen);")
assert has_code(gui, 'configGetInt(configGetByType(CONFIG_OPL), "maizo_igr_notice_seen", &igrNoticeSeen);')
assert has_code(gui, "if (s.v[SD_IGR_ENABLE]) s.v[SD_IGR_CONSENT] = 1;")

assert has_code(menus, "int igrEnabled = 0, igrConsent = 0;")
assert has_code(menus, "igrEnabled = igrEnabled && igrConsent;")
assert has_code(menus, "guiShowSetupDash(0);")
assert has_code(menus, 'configSetInt(cfg, "maizo_igr_menu", 0);')
assert "MAIZO In-Game PRO vem desativado por seguranca." in menus

assert has_code(system, "static int mzLaunchProEnabled = 0;")
assert has_code(system, 'configGetInt(cfg, "maizo_igr_consent", &igrConsent);')
assert has_code(system, "mzLaunchProEnabled = (mzLaunchProEnabled != 0 && igrConsent != 0);")
assert "A missing key selects the original, stable resident core." in system
print("MAIZO Setup Dash: experimental notice, explicit opt-in, safe default and settings OFF path PASS")
