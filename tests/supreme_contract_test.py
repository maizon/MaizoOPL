"""Static integration guard; runtime hardware validation remains separate."""
from pathlib import Path


def read(name: str) -> str:
    return Path(name).read_text(encoding="utf-8")


def require(name: str, value: str) -> None:
    assert value, f"Missing functional integration: {name}"


menu = read("src/menusys.c")
gui = read("src/gui.c")
dia = read("src/dia.c")
art = read("src/themes.c")
ui = read("src/maizo_ui.c")
library = read("src/maizo_library.c")
driver = read("modules/ds34usb/iop/ds34usb.c")
license_text = read("assets/maizo/tabler/LICENSE")

assert "MIT License" in license_text
assert "maizo_tabler_strokes.h" in ui
assert "maizoDrawHeader(dashboard.tab)" in menu
assert "MAIZO_SETTING_CATEGORIES 10" in menu
assert "maizo_sort_mode" in menu and "maizoLibrarySortMode" in menu
assert "maizo_cover_mode" in menu and "maizo_cover_mode" in art
assert "maizo_animation_mode" in ui
assert "guiFrameId - focusStartFrame" in menu
assert "cachePrefetchTexture" in art
assert "thmRenderSupremeMain" in menu
assert "rmDrawPixmap(cover" in art
assert "hid_stream_thread" in read("modules/ds34usb/iop/ds34usb.c")
assert "hid_stream_thread" in read("modules/pademu/ds34usb.c")
assert "maizoPademuSetSlot" in read("src/guigame.c")
assert "saveConfig(CONFIG_GAME, 0)" in read("src/guigame.c")
assert "maizoSio2SecondCommand" in read("modules/pademu/pademu.c")
assert "MAIZO_BLACK" in gui and "SUPREME" in gui
assert "maizoDrawPanel" in dia and "maizoDrawBrand" in dia
assert "maizoDrawPanel" in menu
assert "maizoSettingsFooter" in menu
assert "guiGameShowUsbDiagnostics" in menu
assert "ds34usb_get_usb_diag" in read("src/guigame.c")
assert "maizohid_report_length" in driver
assert "maizo_usb_stage" in driver
assert "original" not in read("assets/maizo/tabler/README.md").lower().replace("original logo", "")
required_callbacks = (
    "guiShowUIConfig", "guiShowAudioConfig", "guiShowControllerConfig",
    "guiShowStorageConfig", "guiShowNetConfig", "guiShowNetCompatUpdate",
    "guiGameShowBluetoothManager", "guiGameShowPadEmuConfig",
    "guiShowParentalLockConfig", "guiShowSupremeDiagnostics",
    "guiGameShowCompatConfig", "guiGameShowGSConfig",
    "guiGameShowCheatConfig", "guiGameShowVMCMenu",
    "guiGameShowOSDLanguageConfig",
    "guiGameSaveConfig", "guiGameTestSettings", "menuDeleteGame",
    "menuRenameGame", "menuCheckParentalLock",
)
for callback in required_callbacks:
    assert callback in menu, f"Lost callback: {callback}"
assert "previous->owner == entry->owner && previous->item == entry->item" in library
print("MAIZO Supreme: menu wiring, licensed glyphs, HID, and settings contract passed")

# One shared MAIZO renderer for original dialog models and callbacks.
assert "maizoDialogLayout" in dia
assert "maizoSettingsFooter" in menu
assert "maizoSettingsActionIcon" in menu
assert '"SELECIONADO"' not in art
assert "rmDrawOverlayPixmap(caseBox" not in art
assert "rmDrawPixmap(caseBox" not in art
assert "ds34usb_get_menu_state" in read("src/pad.c")
assert "DS34USB_MENU_STATE" in driver
assert "maizoMenuPadMask" in read("src/pad.c")
assert "maizoMenuPadMask" in read("tests/maizo_menu_input_test.c")

# Regression: an all-zero SIF RPC buffer must never synthesize DOWN/START
# or suppress real PS2 Port 1 / Port 2 controls.
menu_input = read("include/maizo_menu_input.h")
menu_driver = read("modules/ds34usb/iop/ds34usb.c")
pad_input = read("src/pad.c")
assert "MAIZO_MENU_SLOTS         2" in menu_input
assert "MAIZO_MENU_MAGIC0" in menu_input
assert "maizoMenuPadValidMask" in menu_input
assert "maizoMenuPadNeutralMask" in menu_input
assert "hid_report_ready[port]" in menu_driver
assert "snapshot[11] |= 1u << port" in menu_driver
assert "maizoUsbArmed &= valid" in pad_input
assert "maizoPhysicalRescueMode" in pad_input
assert "PAD_L1 | PAD_R1 | PAD_START" in pad_input
assert "maizoIsPhysicalRescueMode" in gui
assert "GERENCIAR APLICATIVO" in menu
assert "OPCOES DO JOGO" in menu
assert "CONFIRMAR VIDEO" in gui
assert "REMOVER CONFIGURACOES" in gui
assert "Nenhum cheat encontrado." in gui

# Supreme Storage > file manager and wLaunchELF-inspired native browser.
assert "maizoFileManagerOpen" in menu
assert "MENU_FILE_MANAGER" in menu
fm = read("src/maizo_filemgr.c")
assert "fileXioDopen" in fm
assert "fileXioDread" in fm
assert "fileXioMkdir" in fm
assert "fileXioRename" in fm
assert "fm_copy_tree" in fm
assert "fm_remove_tree" in fm
assert "LoadELFFromFileWithPartition" in fm
assert "ethGetObject(1)" in fm
assert "gNetworkStartup == 0" in fm
assert "gPCPort" in fm and "gPCShareName" in fm
assert "fm_exists(dest)" in fm
assert "maizo_filemgr.o" in read("Makefile")

assert "maizoUsbCenters" in read("src/pad.c")
assert "rmDrawOverlayPixmap(caseBox" not in read("src/themes.c")
assert "snapshot[12] |= 1u << port" in read("modules/ds34usb/iop/ds34usb.c")
assert "READY:%02X SLOT:%02X" in read("src/guigame.c")

# Flat cover only, plus shared keyboard/USB mapping.
assert "caseBox" not in art
assert "rmDrawPixmap(cover" in art
assert 'badgeX - 47, 32, current->title' not in art
assert "DS34,XB360,USB,KEYBOARD" in read("src/guigame.c")
assert "maizoPademuAssignPorts" in read("src/guigame.c")
assert "maizoPademuPortChoice" in read("src/guigame.c")
assert "maizoShowMapping" in gui
assert "maizoDecodeKeyboard" in menu_driver
assert "maizoDecodeKeyboard" in read("modules/pademu/ds34usb.c")
assert "MaizoInputProfiles" in read("ee_core/src/iopmgr.c")
assert "maizoRemapHid" in menu_driver
assert "maizoRemapHid" in read("modules/pademu/ds34usb.c")

# Menu uses the known-working legacy per-port RPC with a single DMA buffer.
ee_usb = read("modules/ds34usb/ee/libds34usb.c")
assert "UNCACHED_SEG(rpcbuf)" in ee_usb
assert "ds34usb_get_status_checked(port, &status)" in pad_input
assert "ds34usb_get_data(port, report)" in pad_input
assert "ds34usb_get_data((char *)data, 18, port)" in menu_driver
assert "hid_stream_pump_port(reader)" in menu_driver
# Diagnostic reads must not consume the legacy input latch.
diagnostics = menu_driver.split("case DS34USB_MENU_PORT:", 1)[1].split("case DS34USB_RESET:", 1)[0]
assert "hid_copy_snapshot" not in diagnostics
assert "hid_stream_pump();" in menu_driver
assert "ds34usb_reinit_ports(0x03)" in read("src/system.c")
startup = read("src/opl.c").split("static void init(void)\n{", 1)[1].split("static void deferredInit", 1)[0]
assert "while (!padStatus)" not in startup
assert "maizoReadUsbSnapshot" in pad_input
assert "rpc_transaction" in read("modules/ds34usb/ee/libds34usb.c")
assert '"CREDITOS"' in menu
assert "Instagram.com/Maicon_Nasciment0" in gui

# Native card backend, direct source preferences, embedded Brazilian locale.
assert "mcOpen(" in fm and "mcGetDir(" in fm and "mcSync(" in fm
assert "mcFlush(" in fm and "fm_paste(pane)" in fm
assert "maizo_show_usb" in gui and "maizo_show_usb" in menu
assert "maizo_home_tab" in gui and "maizo_home_tab" in menu
assert "GAME_PADMACRO_SETTINGS, _STR_PADMACROCONFIG" not in menu
assert "config->PadMacroSettings = 0" in read("src/system.c")
assert "Portuguese_BR.yml" in read("Makefile")

assert "maizo_source_filter" in menu and "sourceFilter" in library
assert "menuMaizoSourceAvailable" in menu and "guiConfigureSource" in gui
assert "settingsRemember" in menu and "guiAdvancedRows" in gui
assert "guiShowInputMapping" in menu

# Independent, non-consuming mapping and live input report.
assert "DS34USB_CAPTURE" in menu_driver
assert "ds34usb_get_capture" in gui and "maizoCaptureInput" in gui
assert "captureButtons" in menu_driver
assert "fm_verify_file" in fm and "fm_copy_replace" in fm
assert "fm_psu_import" in fm and "fm_psu_export" in fm
assert "queued >= 2" in read("src/texcache.c")
assert "retryFrame" in read("src/texcache.c")

assert "maizoNoticeSlot" in pad_input and "guiNotifyControllerDisconnected" in pad_input
assert "maizoMenuConnectedPads" in ui
assert "drawMaizoLibraryList" in art and "maizo_layout" in menu
assert "maizoTextMatches" in library and "settingsQuery" in menu
assert "menuSettingsBreadcrumb" in dia and "MENU_QUICK_SETUP" in menu

# Setup Dash supersedes the old one-page first-run prompt. Check the
# actual first-run entry, prompt selection and transactional save path.
assert "maizo_welcome_seen" in gui
assert "if (!welcomeSeen || !igrNoticeSeen)" in gui
assert "guiShowSetupDash(!welcomeSeen)" in gui
setup_match = re.search(r"void\\s+guiShowSetupDash\\s*\\(\\s*int\\s+firstRun\\s*\\)", gui)
assert setup_match
setup_tail = gui[setup_match.end():]
setup_end = re.search(r"void\\s+guiMainLoop\\s*\\(", setup_tail)
assert setup_end
setup = re.sub(r"\\s+", "", setup_tail[:setup_end.start()])
assert "page==5" in setup and "s.v[SD_PROMPT]" in setup
assert "s.v[SD_SEEN]=1" in setup and "sdSave(&s)" in setup
assert "sdSave(&recommended)" in setup
save_match = re.search(r"static\\s+int\\s+sdSave\\s*\\(", gui)
assert save_match
save_tail = gui[save_match.end():]
save_end = re.search(r"void\\s+guiScheduleSetupDash\\s*\\(", save_tail)
assert save_end
save = re.sub(r"\\s+", "", save_tail[:save_end.start()])
assert "configSetInt(cfg,sdKeys[i],s->v[i])" in save
assert "saveConfig(CONFIG_OPL,0)" in save and "sdRestore(cfg," in save
assert "guiSelectPromptStyle(0)" in gui
assert "maizo_prompt_style" in ui and "MENU_PROMPT_STYLE" in menu
assert "MAIZO_PROMPT_PS_SOUTH + style * 4 + index" in ui
assert "maizoDrawPromptHint" in dia and "maizoDrawPromptHint" in menu
assert "CC0" in read("assets/maizo/xelu/README.md")
assert read("include/maizo_prompt_png.h").count("static const unsigned char maizo_") == 12

# Validate the actual vendored CC0 PNG bytes, not just the presence of names.
import re, struct, zlib
prompt_assets = re.findall(r"static const unsigned char maizo_\w+\[\].*?= \{(.*?)\};", read("include/maizo_prompt_png.h"), re.S)
assert len(prompt_assets) == 12
for payload in prompt_assets:
    png = bytes(int(x, 16) for x in re.findall(r"0x[0-9a-f]{2}", payload))
    assert png[:8] == b"\x89PNG\r\n\x1a\n"
    assert struct.unpack(">II", png[16:24]) == (100, 100)
    pos = 8
    while pos < len(png):
        size = struct.unpack(">I", png[pos:pos+4])[0]
        end = pos + 8 + size
        assert end + 4 <= len(png)
        assert zlib.crc32(png[pos+4:end]) == struct.unpack(">I", png[end:end+4])[0]
        pos = end + 4
    assert pos == len(png) and png[-8:-4] == b"IEND"

assert "guiGameShowDatabaseCheats" in menu and "CheatDatabase.zip" in read("src/cheatdb_storage.c")
assert "thmSupremeDetailArt" in menu and "detailReturn" in menu
assert "cheatDatabaseFingerprint" in read("src/supportbase.c")
