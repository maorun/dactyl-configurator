#include "test_logic_common.h"


// -----------------------------------------------------------------------------
// Test 12b: Media-Keys & Mac Globe (Consumer-Report-Bits aus DactylKeycodes.h)
// -----------------------------------------------------------------------------
TEST(test_media_and_globe_keys) {
  resetState();
  // Globe = Bit 10 (AC Next Keyboard Layout Select 0x029D im Report-Descriptor)
  assert(mediaBits(KEY_MEDIA_GLOBE) == 0x0400);
  assert(mediaBits(KEY_MEDIA_PLAY_PAUSE) == 0x0008);

  KEYMAP[0][1][1] = 0x127; // MAC_GLOBE
  keyState[1][1] = true;
  onMatrixKeyChange(1, 1, true);
  assert(bleKeyboard.pressedMediaKeys.size() == 1);
  assert(bleKeyboard.pressedMediaKeys[0] == 0x0400);
  keyState[1][1] = false;
  onMatrixKeyChange(1, 1, false);
  assert(bleKeyboard.pressedMediaKeys.empty()); // Globe wird beim Loslassen freigegeben

  KEYMAP[0][1][2] = 0x120; // MEDIA_PLAY_PAUSE
  keyState[1][2] = true;
  onMatrixKeyChange(1, 2, true);
  assert(bleKeyboard.writtenMediaKeys.size() == 1);
  assert(bleKeyboard.writtenMediaKeys[0] == 0x0008);
  keyState[1][2] = false;
  onMatrixKeyChange(1, 2, false);
}

TEST(test_keyboard_descriptor_covers_f13_to_f24) {
  int logicalMax = keyArrayDescriptorItem(LOGICAL_MAXIMUM(1));
  int usageMax = keyArrayDescriptorItem(USAGE_MAXIMUM(1));
  assert(logicalMax >= 0 && usageMax >= 0); // Key-Array gefunden
  // press() sendet Sondertasten als Usage (code - 136); F24 = 0xFB -> 0x73
  int highestUsage = KEY_F24 - 136;
  assert(highestUsage == 0x73);
  assert(logicalMax >= highestUsage);
  assert(usageMax >= highestUsage);
  // Auch alle anderen Sondertasten bis 0xFB liegen im Bereich
  assert(KEY_F13 - 136 == 0x68);
  // ISO-Taste (< > auf deutschem macOS): 0xEC -> Usage 0x64
  assert(KEY_NON_US_BACKSLASH - 136 == 0x64);
  assert(logicalMax >= KEY_NON_US_BACKSLASH - 136);
}

// -----------------------------------------------------------------------------
// Mausbewegung: gehaltene Taste bewegt den Zeiger mit wachsender Geschwindigkeit
// -----------------------------------------------------------------------------
TEST(test_mouse_move_accelerates_while_held_and_stops_at_release) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  KEYMAP[0][2][2] = ACT_MOUSE_UP;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  assert(bleKeyboard.mouseMoves.empty());
  processDeferredKeys(1010);
  processDeferredKeys(1100);
  processDeferredKeys(1500);
  processDeferredKeys(2500);
  assert(bleKeyboard.mouseMoves.size() == 4);
  assert(bleKeyboard.mouseMoves[0].first == 1 && bleKeyboard.mouseMoves[0].second == 0);
  // wächst mit der Haltezeit und endet bei mouseMaxStep
  assert(bleKeyboard.mouseMoves[1].first > bleKeyboard.mouseMoves[0].first);
  assert(bleKeyboard.mouseMoves[2].first > bleKeyboard.mouseMoves[1].first);
  assert(bleKeyboard.mouseMoves[3].first == mouseMaxStep);
  // Loslassen stoppt sofort
  applyMatrixKeyChange(2, 1, false, 2600);
  size_t n = bleKeyboard.mouseMoves.size();
  processDeferredKeys(2700);
  processDeferredKeys(3000);
  assert(bleKeyboard.mouseMoves.size() == n);
  // Neue Bewegung startet wieder bei Schritt 1; zwei Tasten summieren sich
  setMillis(3000);
  applyMatrixKeyChange(2, 1, true, 3000);
  applyMatrixKeyChange(2, 2, true, 3000);
  processDeferredKeys(3010);
  assert(bleKeyboard.mouseMoves.back().first == 1 && bleKeyboard.mouseMoves.back().second == -1);
}

TEST(test_mouse_move_sends_nothing_without_host_and_keeps_no_state_in_standing_keys) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_DOWN;
  bleKeyboard.mouseMoves.clear();
  bleKeyboard.connected = false;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1100);
  assert(bleKeyboard.mouseMoves.empty());
  applyMatrixKeyChange(2, 1, false, 1200);
  bleKeyboard.connected = true;
  processDeferredKeys(1300);
  assert(bleKeyboard.mouseMoves.empty());
}

TEST(test_mouse_move_is_not_repeatable) {
  assert(!isRepeatableAction(ACT_MOUSE_UP));
}

// Ein Layer-Wechsel zwischen Drücken und Loslassen lässt die Bewegung nicht hängen (Release folgt pressedAction)
TEST(test_mouse_move_release_after_layer_change_stops_movement) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_LEFT_MOVE;
  KEYMAP[1][2][1] = 'b';
  setMillis(1000);
  keyState[2][1] = true;
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1010);
  assert(bleKeyboard.mouseMoves.size() == 1);
  toggleLayers[1] = true;
  keyState[2][1] = false;
  applyMatrixKeyChange(2, 1, false, 1100);
  size_t n = bleKeyboard.mouseMoves.size();
  processDeferredKeys(1200);
  assert(bleKeyboard.mouseMoves.size() == n);
  assert(!mouseMove.active[2][1]);
}

// Host-Verlust mitten im Halten: nichts wird gesendet, nach dem Wiederverbinden beginnt die Beschleunigung neu
TEST(test_mouse_move_host_loss_restarts_acceleration) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  setMillis(1000);
  keyState[2][1] = true;
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(2500);
  assert(bleKeyboard.mouseMoves.back().first == mouseMaxStep);
  bleKeyboard.mouseMoves.clear();
  bleKeyboard.connected = false;
  processDeferredKeys(3000);
  processDeferredKeys(4000);
  assert(bleKeyboard.mouseMoves.empty());
  bleKeyboard.connected = true;
  processDeferredKeys(4010);
  processDeferredKeys(4020);
  assert(!bleKeyboard.mouseMoves.empty());
  assert(bleKeyboard.mouseMoves.front().first == 1);
  keyState[2][1] = false;
  applyMatrixKeyChange(2, 1, false, 4100);
}

TEST(test_consumer_descriptor_is_24_bit_with_new_system_usages) {
  std::vector<uint8_t> sec = descriptorSection(MEDIA_KEYS_ID);
  assert(!sec.empty());
  // 20 Usages einzeln, dazu 4 Bit Padding: der Report ist 24 Bit breit
  assert(containsBytes(sec, {REPORT_COUNT(1), 0x14}));
  assert(containsBytes(sec, {REPORT_SIZE(1), 0x04}));
  assert(MEDIA_REPORT_SIZE == 3);
  assert(sizeof(MediaKeyReport) == 3);
  // Item für Item zählen, damit Datenbytes nicht als Präfix gelten
  size_t usages = 0;
  for (size_t i = 0; i < sec.size();) {
    uint8_t b = sec[i];
    if (b == USAGE(1) || b == USAGE(2)) usages++;
    i += 1 + ((b & 0x03) == 3 ? 4 : (b & 0x03));
  }
  assert(usages == 20);
  // Reihenfolge = Bitposition: bisherige 16 Usages zuerst, danach die vier neuen
  assert(containsBytes(sec, {USAGE(2), 0x8A, 0x01, USAGE(1), 0x6F, USAGE(1), 0x70,
                              USAGE(2), 0x9F, 0x02, USAGE(2), 0xA2, 0x02, HIDINPUT(1), 0x02}));
  // Das Padding folgt als Konstante
  assert(containsBytes(sec, {REPORT_COUNT(1), 0x01, REPORT_SIZE(1), 0x04, HIDINPUT(1), 0x01}));
}

TEST(test_consumer_bits_of_new_keys_and_existing_keys_keep_theirs) {
  // Bestehende Tasten behalten ihre Bits
  assert(mediaBits(KEY_MEDIA_NEXT_TRACK) == 0x000001);
  assert(mediaBits(KEY_MEDIA_PREVIOUS_TRACK) == 0x000002);
  assert(mediaBits(KEY_MEDIA_STOP) == 0x000004);
  assert(mediaBits(KEY_MEDIA_PLAY_PAUSE) == 0x000008);
  assert(mediaBits(KEY_MEDIA_MUTE) == 0x000010);
  assert(mediaBits(KEY_MEDIA_VOLUME_UP) == 0x000020);
  assert(mediaBits(KEY_MEDIA_VOLUME_DOWN) == 0x000040);
  assert(mediaBits(KEY_MEDIA_GLOBE) == 0x000400);
  // Neue Tasten belegen die Bits 16..19
  assert(mediaBits(KEY_MEDIA_BRIGHTNESS_UP) == 0x010000);
  assert(mediaBits(KEY_MEDIA_BRIGHTNESS_DOWN) == 0x020000);
  assert(mediaBits(KEY_MEDIA_MISSION_CONTROL) == 0x040000);
  assert(mediaBits(KEY_MEDIA_LAUNCHPAD) == 0x080000);
  // Report-Bytes: Byte 2 trägt die neuen Bits, die Padding-Bits bleiben 0
  uint8_t r[MEDIA_REPORT_SIZE];
  dactylBuildMediaReport(r, 0x0F0400 | 0xF00000);
  assert(r[0] == 0x00 && r[1] == 0x04 && r[2] == 0x0F);
  dactylBuildMediaReport(r, mediaBits(KEY_MEDIA_BRIGHTNESS_UP));
  assert(r[0] == 0 && r[1] == 0 && r[2] == 0x01);
  dactylBuildMediaReport(r, mediaBits(KEY_MEDIA_LAUNCHPAD));
  assert(r[0] == 0 && r[1] == 0 && r[2] == 0x08);
  // Die vier Tasten und Globe sind verschieden
  uint32_t all = 0;
  const MediaKeyReport *keys[] = {&KEY_MEDIA_NEXT_TRACK, &KEY_MEDIA_PREVIOUS_TRACK, &KEY_MEDIA_STOP, &KEY_MEDIA_PLAY_PAUSE,
    &KEY_MEDIA_MUTE, &KEY_MEDIA_VOLUME_UP, &KEY_MEDIA_VOLUME_DOWN, &KEY_MEDIA_GLOBE, &KEY_MEDIA_BRIGHTNESS_UP,
    &KEY_MEDIA_BRIGHTNESS_DOWN, &KEY_MEDIA_MISSION_CONTROL, &KEY_MEDIA_LAUNCHPAD};
  for (const MediaKeyReport *k : keys) { assert((all & mediaBits(*k)) == 0); all |= mediaBits(*k); }
}

TEST(test_system_keys_send_their_consumer_report) {
  resetState();
  const struct { uint16_t act; const uint8_t *key; } cases[] = {
    {ACT_MEDIA_BRIGHTNESS_UP, KEY_MEDIA_BRIGHTNESS_UP}, {ACT_MEDIA_BRIGHTNESS_DOWN, KEY_MEDIA_BRIGHTNESS_DOWN},
    {ACT_MEDIA_MISSION_CONTROL, KEY_MEDIA_MISSION_CONTROL}, {ACT_MEDIA_LAUNCHPAD, KEY_MEDIA_LAUNCHPAD},
  };
  for (auto &cs : cases) {
    bleKeyboard.releaseAll();
    KEYMAP[0][2][1] = cs.act;
    setMillis(1000);
    onMatrixKeyChange(2, 1, true);
    assert(bleKeyboard.writtenMediaKeys.size() == 1 && bleKeyboard.writtenMediaKeys[0] == mediaBits(cs.key));
    onMatrixKeyChange(2, 1, false);
  }
  assert(ACT_MEDIA_BRIGHTNESS_UP == 0x128 && ACT_MEDIA_BRIGHTNESS_DOWN == 0x129);
  assert(ACT_MEDIA_MISSION_CONTROL == 0x12A && ACT_MEDIA_LAUNCHPAD == 0x12B);
  // Ohne Host sendet die Taste nichts
  bleKeyboard.releaseAll();
  bleKeyboard.connected = false;
  KEYMAP[0][2][1] = ACT_MEDIA_LAUNCHPAD;
  onMatrixKeyChange(2, 1, true);
  onMatrixKeyChange(2, 1, false);
  bleKeyboard.connected = true;
  assert(bleKeyboard.writtenMediaKeys.empty());
}

TEST(test_mouse_descriptor_has_ac_pan_and_report_bytes) {
  std::vector<uint8_t> sec = descriptorSection(MOUSE_ID);
  assert(!sec.empty());
  // AC Pan (0x0238) auf der Consumer-Seite, ein Byte relativ, nach X, Y und Wheel
  assert(containsBytes(sec, {USAGE(1), 0x38, LOGICAL_MINIMUM(1), 0x81, LOGICAL_MAXIMUM(1), 0x7F, REPORT_SIZE(1), 0x08,
                             REPORT_COUNT(1), 0x03, HIDINPUT(1), 0x06, USAGE_PAGE(1), 0x0C, USAGE(2), 0x38, 0x02,
                             LOGICAL_MINIMUM(1), 0x81, LOGICAL_MAXIMUM(1), 0x7F, REPORT_SIZE(1), 0x08,
                             REPORT_COUNT(1), 0x01, HIDINPUT(1), 0x06}));
  assert(MOUSE_REPORT_SIZE == 5);
  uint8_t m[MOUSE_REPORT_SIZE];
  dactylBuildMouseReport(m, 0x05, 3, -4, 1, 0);
  assert(m[0] == 0x05 && m[1] == 3 && m[2] == 0xFC && m[3] == 1 && m[4] == 0);
  dactylBuildMouseReport(m, 0, 0, 0, 0, 1);  // Pan rechts
  assert(m[0] == 0 && m[1] == 0 && m[2] == 0 && m[3] == 0 && m[4] == 1);
  dactylBuildMouseReport(m, 0, 0, 0, 0, -1); // Pan links
  assert(m[4] == 0xFF && m[3] == 0);
}

TEST(test_wheel_left_right_send_a_pan_step_at_press) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_WHEEL_LEFT;
  KEYMAP[0][2][2] = ACT_MOUSE_WHEEL_RIGHT;
  assert(ACT_MOUSE_WHEEL_LEFT == 0x139 && ACT_MOUSE_WHEEL_RIGHT == 0x13A);
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  assert(bleKeyboard.mousePans.size() == 1 && bleKeyboard.mousePans[0] == -1);
  assert(bleKeyboard.mouseScrolls.empty());
  onMatrixKeyChange(2, 1, false);
  onMatrixKeyChange(2, 2, true);
  assert(bleKeyboard.mousePans.size() == 2 && bleKeyboard.mousePans[1] == 1);
  onMatrixKeyChange(2, 2, false);
  assert(bleKeyboard.mousePans.size() == 2 && bleKeyboard.mouseScrolls.empty());
}

TEST(test_held_wheel_key_repeats_with_acceleration_and_stops_at_release) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_WHEEL_UP;
  KEYMAP[0][2][2] = ACT_MOUSE_WHEEL_RIGHT;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  assert(bleKeyboard.mouseScrolls.size() == 1 && bleKeyboard.mouseScrolls[0] == 1);
  // Vor Ablauf der Verzögerung wiederholt nichts
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS - 10);
  assert(bleKeyboard.mouseScrolls.size() == 1);
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS);
  assert(bleKeyboard.mouseScrolls.size() == 2 && bleKeyboard.mouseScrolls[1] == 1);
  // Der Abstand zwischen zwei Schritten ist WHEEL_REPEAT_INTERVAL_MS
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS + WHEEL_REPEAT_INTERVAL_MS - 1);
  assert(bleKeyboard.mouseScrolls.size() == 2);
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS + WHEEL_REPEAT_INTERVAL_MS);
  assert(bleKeyboard.mouseScrolls.size() == 3);
  // Der Schritt wächst mit der Haltezeit und endet bei WHEEL_MAX_STEP
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS + WHEEL_ACCEL_MS);
  assert(bleKeyboard.mouseScrolls.back() == 2);
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS + 3 * WHEEL_ACCEL_MS);
  assert(bleKeyboard.mouseScrolls.back() == 4);
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS + 100 * WHEEL_ACCEL_MS);
  assert(bleKeyboard.mouseScrolls.back() == WHEEL_MAX_STEP);
  assert(bleKeyboard.mousePans.empty());
  // Loslassen stoppt sofort
  applyMatrixKeyChange(2, 1, false, 60000);
  size_t n = bleKeyboard.mouseScrolls.size();
  processDeferredKeys(61000);
  processDeferredKeys(62000);
  assert(bleKeyboard.mouseScrolls.size() == n);
  // Pan wiederholt wie das Mausrad, in seine Richtung
  bleKeyboard.mousePans.clear();
  setMillis(70000);
  applyMatrixKeyChange(2, 2, true, 70000);
  assert(bleKeyboard.mousePans.size() == 1 && bleKeyboard.mousePans[0] == 1);
  processDeferredKeys(70000 + WHEEL_REPEAT_DELAY_MS);
  processDeferredKeys(70000 + WHEEL_REPEAT_DELAY_MS + WHEEL_ACCEL_MS);
  assert(bleKeyboard.mousePans.size() == 3 && bleKeyboard.mousePans[1] == 1 && bleKeyboard.mousePans[2] == 2);
  applyMatrixKeyChange(2, 2, false, 71000);
  n = bleKeyboard.mousePans.size();
  processDeferredKeys(72000);
  assert(bleKeyboard.mousePans.size() == n);
}

TEST(test_wheel_stepFor_is_monotonic_and_capped) {
  assert(wheelStepFor(0) == 1);
  assert(wheelStepFor(WHEEL_REPEAT_DELAY_MS) == 1);
  int8_t last = 1;
  for (unsigned long ms = 0; ms < 20000; ms += 50) {
    int8_t st = wheelStepFor(ms);
    assert(st >= last && st >= 1 && st <= WHEEL_MAX_STEP);
    last = st;
  }
  assert(wheelStepFor(100000) == WHEEL_MAX_STEP);
}

TEST(test_held_wheel_key_pauses_without_host_and_restarts_acceleration) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_WHEEL_DOWN;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS + 5 * WHEEL_ACCEL_MS);
  assert(bleKeyboard.mouseScrolls.back() == 6 * -1 || bleKeyboard.mouseScrolls.back() <= -1);
  bleKeyboard.mouseScrolls.clear();
  bleKeyboard.connected = false;
  processDeferredKeys(10000);
  processDeferredKeys(11000);
  assert(bleKeyboard.mouseScrolls.empty());
  bleKeyboard.connected = true;
  processDeferredKeys(11010);
  assert(bleKeyboard.mouseScrolls.empty()); // Verzögerung beginnt neu
  processDeferredKeys(11010 + WHEEL_REPEAT_DELAY_MS + 50);
  assert(bleKeyboard.mouseScrolls.size() == 1 && bleKeyboard.mouseScrolls[0] == -1);
  applyMatrixKeyChange(2, 1, false, 12000);
}

TEST(test_wheel_and_system_keys_are_repeatable_and_have_alt_repeat) {
  assert(isRepeatableAction(ACT_MOUSE_WHEEL_LEFT) && isRepeatableAction(ACT_MOUSE_WHEEL_RIGHT));
  assert(isRepeatableAction(ACT_MEDIA_BRIGHTNESS_UP) && isRepeatableAction(ACT_MEDIA_LAUNCHPAD));
  assert(altRepeatAction(ACT_MOUSE_WHEEL_LEFT) == ACT_MOUSE_WHEEL_RIGHT);
  assert(altRepeatAction(ACT_MOUSE_WHEEL_RIGHT) == ACT_MOUSE_WHEEL_LEFT);
  assert(altRepeatAction(ACT_MEDIA_BRIGHTNESS_UP) == ACT_MEDIA_BRIGHTNESS_DOWN);
  assert(altRepeatAction(ACT_MEDIA_BRIGHTNESS_DOWN) == ACT_MEDIA_BRIGHTNESS_UP);
  assert(altRepeatAction(ACT_MEDIA_MISSION_CONTROL) == 0);
  resetState();
  KEYMAP[0][2][1] = ACT_MEDIA_MISSION_CONTROL;
  setMillis(1000);
  onMatrixKeyChange(2, 1, true);
  onMatrixKeyChange(2, 1, false);
  bleKeyboard.writtenMediaKeys.clear();
  repeatPress(lastRepeatAction);
  assert(bleKeyboard.writtenMediaKeys.size() == 1 && bleKeyboard.writtenMediaKeys[0] == mediaBits(KEY_MEDIA_MISSION_CONTROL));
  bleKeyboard.mousePans.clear();
  repeatPress(ACT_MOUSE_WHEEL_LEFT);
  assert(bleKeyboard.mousePans.size() == 1 && bleKeyboard.mousePans[0] == -1);
}

// -----------------------------------------------------------------------------
// Mauspräzision: MOUSE_SLOW (Schritt 1) und MOUSE_FAST (Höchstschritt ab dem ersten Takt)
// -----------------------------------------------------------------------------
TEST(test_mouse_slow_caps_step_at_one_for_one_second) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  KEYMAP[0][2][2] = ACT_MOUSE_SLOW;
  assert(ACT_MOUSE_SLOW == 0x13B && ACT_MOUSE_FAST == 0x13C);
  setMillis(1000);
  applyMatrixKeyChange(2, 2, true, 1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  for (unsigned long t = 1010; t <= 2000; t += 10) processDeferredKeys(t);
  assert(bleKeyboard.mouseMoves.size() > 50);
  for (auto &m : bleKeyboard.mouseMoves) assert(m.first == 1 && m.second == 0);
  // Die Taste selbst bewegt nichts und sendet nichts an den Host
  assert(bleKeyboard.mouseScrolls.empty());
}

TEST(test_mouse_fast_uses_max_step_from_first_tick) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  KEYMAP[0][2][2] = ACT_MOUSE_FAST;
  setMillis(1000);
  applyMatrixKeyChange(2, 2, true, 1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1010);
  assert(bleKeyboard.mouseMoves.size() == 1 && bleKeyboard.mouseMoves[0].first == mouseMaxStep);
}

TEST(test_mouse_slow_and_fast_together_or_released_use_normal_acceleration) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  KEYMAP[0][2][2] = ACT_MOUSE_SLOW;
  KEYMAP[0][2][3] = ACT_MOUSE_FAST;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  applyMatrixKeyChange(2, 2, true, 1000);
  applyMatrixKeyChange(2, 3, true, 1000);
  processDeferredKeys(1010);
  assert(bleKeyboard.mouseMoves.back().first == 1);          // beide: normal, die Haltezeit ist noch kurz
  processDeferredKeys(1500);
  assert(bleKeyboard.mouseMoves.back().first > 1);           // beide: die Beschleunigung wirkt
  applyMatrixKeyChange(2, 3, false, 1510);                   // nur MOUSE_SLOW bleibt
  processDeferredKeys(1520);
  assert(bleKeyboard.mouseMoves.back().first == 1);
  applyMatrixKeyChange(2, 2, false, 1530);                   // keine mehr: die Haltezeit der Bewegung zählt weiter
  processDeferredKeys(1540);
  assert(bleKeyboard.mouseMoves.back().first > 1);
}

TEST(test_mouse_slow_caps_held_wheel_step) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_WHEEL_UP;
  KEYMAP[0][2][2] = ACT_MOUSE_SLOW;
  setMillis(1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1000 + WHEEL_REPEAT_DELAY_MS + 3 * WHEEL_ACCEL_MS);
  assert(bleKeyboard.mouseScrolls.back() > 1);               // ohne MOUSE_SLOW wächst der Schritt
  applyMatrixKeyChange(2, 2, true, 3000);
  size_t n = bleKeyboard.mouseScrolls.size();
  processDeferredKeys(3000 + WHEEL_REPEAT_INTERVAL_MS);
  assert(bleKeyboard.mouseScrolls.size() > n && bleKeyboard.mouseScrolls.back() == 1);
}

TEST(test_mouse_speed_of_other_half_applies_and_expires) {
  resetState();
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  setMillis(1000);
  applyRemoteMouseSpeed(2, 1000);                            // die andere Hälfte hält MOUSE_FAST
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1010);
  assert(bleKeyboard.mouseMoves.back().first == mouseMaxStep);
  applyRemoteMouseSpeed(1, 1020);                            // jetzt MOUSE_SLOW
  processDeferredKeys(1030);
  assert(bleKeyboard.mouseMoves.back().first == 1);
  // Ohne Paket verfällt das Tempo der anderen Hälfte
  processDeferredKeys(1020 + MOUSE_SPEED_REMOTE_TIMEOUT_MS - 10);
  assert(bleKeyboard.mouseMoves.back().first == 1);
  processDeferredKeys(1020 + MOUSE_SPEED_REMOTE_TIMEOUT_MS + 10);
  assert(remoteMouseSpeed.mask == 0 && bleKeyboard.mouseMoves.back().first > 1);
}

TEST(test_reset_mouse_move_clears_remote_mouse_speed) {
  resetState();
  applyRemoteMouseSpeed(1, 1000);
  assert(remoteMouseSpeed.mask == 1);
  resetMouseMove();
  assert(remoteMouseSpeed.mask == 0);
}

TEST(test_mouse_state_structs_reset_clears_every_field) {
  resetState();
  mouseMove.active[1][2] = true; mouseMove.action[1][2] = ACT_MOUSE_UP; mouseMove.startMs[1][2] = 7; mouseMove.lastMs = 9;
  wheelHold.active[2][1] = true; wheelHold.action[2][1] = ACT_MOUSE_WHEEL_UP; wheelHold.startMs[2][1] = 5; wheelHold.lastMs[2][1] = 6;
  remoteMouseSpeed.mask = 3; remoteMouseSpeed.rxMs = 11;
  mouseMove.stopAll(); wheelHold.stopAll();
  assert(!mouseMove.active[1][2] && !wheelHold.active[2][1]);
  assert(mouseMove.action[1][2] == ACT_MOUSE_UP && wheelHold.startMs[2][1] == 5);   // stopAll() ändert nur die Flags
  mouseMove.reset(); wheelHold.reset(); remoteMouseSpeed.reset();
  assert(mouseMove.action[1][2] == 0 && mouseMove.startMs[1][2] == 0 && mouseMove.lastMs == 0);
  assert(wheelHold.action[2][1] == 0 && wheelHold.startMs[2][1] == 0 && wheelHold.lastMs[2][1] == 0);
  assert(remoteMouseSpeed.mask == 0 && remoteMouseSpeed.rxMs == 0);
}

TEST(test_keep_awake_sends_opposite_mouse_steps_every_60s) {
  assert(ACT_KEEP_AWAKE == 0x190 && ACT_KEEP_AWAKE > ACT_TT_DOWN && KEEP_AWAKE_INTERVAL_MS == 60000);
  keepAwakeSetup();
  keepAwakeToggleOn(1000);
  assert(keepAwake.active && bleKeyboard.pressedKeys.empty());
  keepAwakeTick(30000);
  assert(bleKeyboard.mouseMoves.empty());
  keepAwakeTick(61000);
  assert(bleKeyboard.mouseMoves.size() == 2);
  assert(bleKeyboard.mouseMoves[0].first == 1 && bleKeyboard.mouseMoves[1].first == -1);
  keepAwakeTick(100000);
  assert(bleKeyboard.mouseMoves.size() == 2);
  keepAwakeTick(121000);
  assert(bleKeyboard.mouseMoves.size() == 4);
  keepAwakeToggleOn(122000);                         // zweites Tippen schaltet aus
  assert(!keepAwake.active);
  keepAwakeTick(300000);
  assert(bleKeyboard.mouseMoves.size() == 4);
}

TEST(test_disabling_auto_mouse_layer_drops_active_layer) {
  resetState();
  autoMouseLayer = 2;
  autoMouseNote(1000);
  assert(getActiveLayer() == 2);
  handleConfigCommand("SET_AUTO_MOUSE_LAYER 255", false);
  assert(!autoMouseOn && getActiveLayer() == 0);
}

TEST(test_mouse_speed_settings_change_step_after_200ms) {
  resetState();
  assert(mouseMaxStep == 16 && mouseAccelMs == 80);
  assert(mouseStepAfter200ms() == 3);              // 1 + 200 / 80
  mouseAccelMs = 20;
  assert(mouseStepAfter200ms() == 11);             // 1 + 200 / 20, unter dem Höchstschritt 16
  mouseMaxStep = 4;
  assert(mouseStepAfter200ms() == 4);              // der Höchstschritt begrenzt
  mouseMaxStep = 64;
  mouseAccelMs = 300;
  assert(mouseStepAfter200ms() == 1);              // 1 + 200 / 300
  mouseAccelMs = 20;
  assert(mouseStepAfter200ms() == 11);
}

TEST(test_mouse_fast_uses_configured_max_step_and_slow_stays_one) {
  resetState();
  mouseMaxStep = 40;
  KEYMAP[0][2][1] = ACT_MOUSE_RIGHT_MOVE;
  KEYMAP[0][2][2] = ACT_MOUSE_FAST;
  setMillis(1000);
  applyMatrixKeyChange(2, 2, true, 1000);
  applyMatrixKeyChange(2, 1, true, 1000);
  processDeferredKeys(1010);
  assert(bleKeyboard.mouseMoves.back().first == 40);
  applyMatrixKeyChange(2, 2, false, 1020);
  KEYMAP[0][2][2] = ACT_MOUSE_SLOW;
  applyMatrixKeyChange(2, 2, true, 1030);
  processDeferredKeys(1500);
  assert(bleKeyboard.mouseMoves.back().first == 1);
}

#include "test_logic_main.h"
