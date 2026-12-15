#!/usr/bin/env python3
"""
Dactyl Configurator Local Server
Bietet Web-App auf Port 8088 und REST-API zum Speichern & Flashen der Firmware auf den ESP32.

Dünner Einstiegspunkt: Die Logik liegt in den Modulen server_*.py (Pfade, C++-Codegen, .ino-Rendering, Config,
Backups, Gerät/Flash, HTTP). Dieses Modul bindet sie und bleibt die öffentliche Schnittstelle (`import server`).
"""

# ruff: noqa: E402, F401
# Die Namen sind die öffentliche Schnittstelle (Tests und scripts/flash.py); fcntl, termios und time patchen die Tests.
import fcntl
import os
import sys
import termios
import time
import types
from typing import Any

# Die Module server_*.py und dactyl_actions.py liegen neben server.py
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from server_paths import (
    BACKUP_DIR,
    BACKUP_MIN_INTERVAL_S,
    BACKUP_PINS_FILE,
    BACKUP_REASONS,
    CONFIG_FILE,
    DATA_DIR,
    DEFAULT_CONFIG_FILE,
    DIRECTORY,
    EXTRA_PATHS,
    FIRMWARE_DIR,
    FIRMWARE_SKETCHES,
    INO_FILE,
    INO_TEMPLATE_FILE,
    LEFT_BACKUP_DIR,
    LEFT_CONFIG_FILE,
    LEFT_DEFAULT_CONFIG_FILE,
    LEFT_INO_FILE,
    LEFT_INO_TEMPLATE_FILE,
    LEFT_PROFILES_FILE,
    LEFT_SKETCH_DIR,
    MAX_BACKUPS,
    MAX_NVS_BACKUPS,
    MAX_PINNED_BACKUPS,
    MAX_PROFILES,
    NVS_OFFSET,
    NVS_SIZE,
    NVS_TIMEOUT_S,
    PORT,
    PROFILES_FILE,
    SEPARATE_FIRMWARE,
    SIDES,
    SKETCH_DIR,
    SOURCE_FIRMWARE_DIR,
    _current_paths,
    parse_port,
    parse_side,
    remove_quietly,
    remove_tree,
    side_paths,
    sync_firmware_sources,
    write_file_atomic,
    write_files_atomic,
    write_temp_file,
)
from server_cpp import (
    ABSENT_KEYS,
    DEFAULT_DEVICE_NAMES,
    HOLD_FLAVOR_MAX,
    KEY_TO_CPP,
    LEADER_MAX_KEYS,
    LEFT_MISSING_KEYS,
    MACRO_MAX_PAUSE_MS,
    MACRO_REPEAT_MAX_COUNT,
    MACRO_STEP_TYPES,
    MATRIX_CONSTANTS,
    MAX_ALT_REPEATS,
    MAX_COMBOS,
    MAX_KEY_OVERRIDES,
    MAX_KEY_PAIRS,
    MAX_LEADER_SEQS,
    MAX_MACROS,
    MAX_MACRO_STEPS,
    NUM_COLS,
    NUM_LAYERS,
    NUM_ROWS,
    QUICK_TAP_KEY_MAX_MS,
    QUICK_TAP_KEY_MIN_MS,
    QUICK_TAP_KEY_OFF,
    SETTINGS_RANGES,
    _load_matrix_constants,
    _parse_coord,
    cell_actions,
    cell_all_actions,
    cell_hold_flavor,
    cell_quick_tap,
    cell_tap_term,
    cell_ttap,
    check_cell_ttap,
    code_to_cpp,
    generate_dtapmap_cpp,
    generate_holdflavor_cpp,
    generate_holdmap_cpp,
    generate_keymap_cpp,
    generate_layer_names_cpp,
    generate_matrix_cpp,
    generate_quicktap_cpp,
    generate_tapterm_cpp,
    generate_ttapmap_cpp,
    sanitize_name,
    validate_combo_key,
    validate_int,
)
from server_ino import (
    COMBO_ALL_LAYERS,
    COMBO_NO_KEY,
    COMBO_WINDOW_MAX,
    COMBO_WINDOW_MIN,
    KEY_OVERRIDE_MODS,
    KEY_OVERRIDE_STRICT,
    KEY_PAIR_ALLOWED_ACTIONS,
    MACRO_CONSUMER_CPP,
    MODIFIER_CPP_NAMES,
    TRI_LAYER_MAX_RULES,
    combo_sides,
    generate_alt_repeats_cpp,
    generate_combos_cpp,
    generate_defaults_id_cpp,
    generate_key_overrides_cpp,
    generate_key_pairs_cpp,
    generate_leader_cpp,
    generate_macros_cpp,
    generate_settings_cpp,
    key_override_member_cpp,
    key_override_mods_value,
    key_pair_member_cpp,
    keycode_values,
    leader_action_cpp,
    leader_key_identity,
    macro_step_cpp,
    new_defaults_id,
    render_ino_content,
    replace_marked_block,
    standard_key_member_cpp,
    validate_chordal_ex,
    validate_combo_layer_mask,
    validate_combo_window,
    validate_tri_layers,
)
from server_config import (
    CONFIG_MIGRATIONS,
    CONFIG_SCHEMA_VERSION,
    ProfileConflict,
    config_schema_version,
    config_write_lock,
    load_config_for_app,
    load_profiles,
    migrate_config,
    profile_revision,
    refuse_to_overwrite_newer_config,
    save_config_and_firmware,
    save_config_atomic,
    save_profiles_atomic,
    stamp_config,
    strip_response_metadata,
    validate_config,
    validate_profile_entry,
    validate_profiles,
)
from server_backups import (
    BACKUP_FILE_RE,
    BackupNotFound,
    NVS_FILE_RE,
    NvsEmptyError,
    backup_file_names,
    backup_id_of,
    backup_sequence,
    config_fingerprint,
    create_backup,
    load_backups,
    load_nvs_backups,
    nvs_backup_names,
    nvs_backup_path,
    read_backup_file,
    read_backup_pins,
    save_nvs_image,
    set_backup_pin,
    write_backup_pins,
)
from server_device import (
    BOOT_LOG_TIMEOUT_S,
    CLI_CONTROL_RE,
    COMPILE_TIMEOUT_S,
    DEVICE_INFO_RETRY_S,
    DEVICE_INFO_TIMEOUT_S,
    FIRMWARE_FQBN,
    FLASH_ERROR_TAIL_CHARS,
    UPLOAD_TIMEOUT_S,
    USB_LOCK_FILE,
    compile_ota_firmware,
    dump_nvs,
    esptool_cmd,
    find_arduino_cli,
    find_esptool,
    find_serial_port,
    flash_firmware,
    generate_git_hash,
    list_serial_ports,
    open_raw_port,
    parse_device_side,
    query_device_side,
    read_boot_log,
    read_firmware_version,
    restore_nvs,
    restore_nvs_locked,
    run_cli,
    sign_firmware,
    strip_terminal_controls,
    with_usb_lock,
)
from server_http import (
    ALLOWED_HOSTS,
    ALLOWED_ORIGINS,
    APP_MODULES,
    ConfiguratorHandler,
    CONTENT_SECURITY_POLICY,
    MAX_BODY_BYTES,
    REQUEST_SOCKET_TIMEOUT_S,
    SECURITY_HEADERS,
    STATIC_ALLOWLIST,
)

import server_paths
import server_cpp
import server_ino
import server_config
import server_backups
import server_device
import server_http
from server_main import main

DOMAIN_MODULES = (server_paths, server_cpp, server_ino, server_config, server_backups, server_device, server_http)


class _ServerModule(types.ModuleType):
    """Gibt das Setzen eines Namens an die Domänenmodule weiter, die ihn per `from ... import` führen.

    Ohne das änderte `server.run_cli = ...` oder `server.PROFILES_FILE = ...` (Tests, scripts/flash.py) nur diese Fassade,
    nicht den Wert, den `flash_firmware` oder der Handler lesen. `del server.NAME` löscht den Namen ebenso in jedem
    Domänenmodul, das ihn führt. Der Cache `_KEYCODE_VALUES` lebt nur in `server_ino` (er wird dort neu gebunden)."""

    def __setattr__(self, name: str, value: Any) -> None:
        super().__setattr__(name, value)
        for module in DOMAIN_MODULES:
            if name in module.__dict__:
                setattr(module, name, value)

    def __delattr__(self, name: str) -> None:
        super().__delattr__(name)
        for module in DOMAIN_MODULES:
            if name in module.__dict__:
                delattr(module, name)


sys.modules[__name__].__class__ = _ServerModule

if __name__ == "__main__":
    main()
