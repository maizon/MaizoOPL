"""Regression checks for safe-by-default In-Game PRO onboarding.
These source-linked checks do not claim PS2 hardware compatibility.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def read(path):
    return (ROOT / path).read_text(encoding="utf-8")

gui = read("src/gui.c")
menus = read("src/menusys.c")
system = read("src/system.c")

assert '"maizo_igr_menu", "maizo_igr_consent", "maizo_igr_notice_seen"' in gui
assert "s->v[SD_IGR_ENABLE] = 0;" in gui
assert "s->v[SD_IGR_CONSENT] = 0;" in gui
assert "const int last=11;" in gui
assert "In-Game PRO: recurso experimental" in gui
assert "EXPERIMENTAL - DESATIVADO POR PADRAO" in gui
assert "Pode causar travamentos, tela preta ou" in gui
assert "impedir alguns jogos de iniciar." in gui
assert "Configuracoes > Jogos > MAIZO In-Game PRO." in gui
assert 'sdChoice(base+184,"Ativar MAIZO In-Game PRO?",sdToggle[s.v[SD_IGR_ENABLE]])' in gui
assert 'if (!welcomeSeen || !igrNoticeSeen)' in gui
assert "guiShowSetupDash(!welcomeSeen);" in gui
assert 'configGetInt(configGetByType(CONFIG_OPL), "maizo_igr_notice_seen", &igrNoticeSeen);' in gui
assert "if(s.v[SD_IGR_ENABLE])s.v[SD_IGR_CONSENT]=1;" in gui

assert "int igrEnabled = 0, igrConsent = 0;" in menus
assert "igrEnabled = igrEnabled && igrConsent;" in menus
assert "guiShowSetupDash(0);" in menus
assert 'configSetInt(cfg, "maizo_igr_menu", 0);' in menus
assert "MAIZO In-Game PRO vem desativado por seguranca." in menus

assert "static int mzLaunchProEnabled=0;" in system
assert 'configGetInt(cfg,"maizo_igr_consent",&igrConsent);' in system
assert "mzLaunchProEnabled=(mzLaunchProEnabled!=0 && igrConsent!=0);" in system
assert "A missing key selects the original, stable resident core." in system
print("MAIZO Setup Dash: experimental notice, explicit opt-in, safe default and settings OFF path PASS")
