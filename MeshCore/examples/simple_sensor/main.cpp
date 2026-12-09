#include "SensorMesh.h"

#if defined(PIN_HCSR04_TRIG) && defined(PIN_HCSR04_ECHO)
  #define HAS_HCSR04 1
  #include "HCSR04Driver.h"
  static HCSR04Driver hcsr04(PIN_HCSR04_TRIG, PIN_HCSR04_ECHO);
#else
  #define HAS_HCSR04 0
#endif

#ifdef DISPLAY_CLASS
  #include "UITask.h"
  static UITask ui_task(display);
#endif

enum NodeOperatingMode {
  MODE_ECO = 0,     // Event-driven: broadcast on alarm + periodic heartbeat
  MODE_STREAM = 1   // Continuous: periodic telemetry broadcast at fixed interval
};

// Channel frame: "<name>: <type>#<seq> <key>=<value> ...", types D, ALARM, OK, HB, BOOT.
// Readers must ignore unknown keys; the schema version is reported in HB and BOOT.
#define FRAME_SCHEMA_VERSION      1

// One Repeater forwarding two sensors: 2 x 468 ms / 15 s = 6.2% of the 10% duty cycle limit.
#define MIN_TX_INTERVAL_SECS      15
#define MAX_STREAM_INTERVAL_SECS  3600
#define MAX_HEARTBEAT_SECS        86400

#define ALARM_REMINDER_MS         (5UL * 60UL * 1000UL)
#define TEMP_HYSTERESIS_C         1.0f
#define LEVEL_HYSTERESIS_PCT      3.0f
#define LPP_ANALOG_MAX            327.0f    // 2-byte signed value scaled by 100
#define NO_DATA_CLEAR_MS          60000UL   // a sensor silent this long ends its alarm as a fault

#define BATT_PRESENT_MIN_V        1.0f      // lower readings mean the board cannot measure its cell
#define BATT_CRITICAL_V           3.4f
#define BATT_CRITICAL_CLEAR_V     3.5f
#define BATT_LOW_V                3.6f
#define BATT_LOW_CLEAR_V          3.7f
#define BATT_CONFIRM_READS        3         // readings in a row past a threshold before the alert changes;
                                            // one disturbed ADC reading (e.g. USB unplugged) raised a false alert

// Nodes answering the same channel query reply in separate slots; a status reply lasts up to ~0.7 s.
#define REPLY_BASE_DELAY_MS       300
#define REPLY_SLOT_MS             800
#define REPLY_SLOTS               4

#define CONFIG_FILE               "/sensor_cfg"
#define CONFIG_MAGIC              0x53434647
#define CONFIG_VERSION            1

struct SensorConfig {
  uint32_t magic;
  uint8_t  version;
  uint8_t  mode;
  uint8_t  reserved[2];
  float    temp_threshold;
  float    level_threshold;
  float    tank_height_cm;
  uint32_t stream_interval_secs;
  uint32_t eco_heartbeat_secs;
};

// Matches a whole command word, so "set int" does not capture CommonCLI's "set int.thresh".
static bool matchCommand(const char* cmd, const char* prefix, const char** args) {
  size_t n = strlen(prefix);
  if (strncasecmp(cmd, prefix, n) != 0) return false;
  if (cmd[n] != ' ' && cmd[n] != 0) return false;
  *args = cmd + n;
  return true;
}

// Short reset cause for the BOOT frame. PWR means the supply was lost or first connected;
// on ESP32-S3 the RESET button drives CHIP_PU and is also reported as a power-on reset.
static const char* resetReasonCode(uint32_t reason) {
#if defined(ESP32)
  switch (reason) {
    case ESP_RST_POWERON:  return "PWR";
    case ESP_RST_BROWNOUT: return "BRN";
    case ESP_RST_PANIC:    return "PANIC";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "WDT";
    case ESP_RST_SW:       return "SW";
    case ESP_RST_EXT:      return "EXT";
    default:               return "UNK";
  }
#elif defined(NRF52_PLATFORM)
  if (reason == 0) return "PWR";    // RESETREAS is empty after power-on and brownout
  if (reason & POWER_RESETREAS_DOG_Msk) return "WDT";
  if (reason & POWER_RESETREAS_LOCKUP_Msk) return "LOCKUP";
  if (reason & POWER_RESETREAS_SREQ_Msk) return "SW";
  if (reason & POWER_RESETREAS_RESETPIN_Msk) return "EXT";
  return "UNK";
#else
  return "UNK";
#endif
}

class MyMesh : public SensorMesh {
public:
  MyMesh(mesh::MainBoard& board, mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng, mesh::RTCClock& rtc, mesh::MeshTables& tables)
     : SensorMesh(board, radio, ms, rng, rtc, tables),
       battery_data(12*24, 5*60)
  {
    // Private Sensors Channel PSK (Name: "Sensors", Secret: 1a2b3c4d5e6f708192a3b4c5d6e7f809)
    static const uint8_t private_sensors_psk[16] = {
      0x1a, 0x2b, 0x3c, 0x4d, 0x5e, 0x6f, 0x70, 0x81,
      0x92, 0xa3, 0xb4, 0xc5, 0xd6, 0xe7, 0xf8, 0x09
    };
    memset(_sensors_channel.secret, 0, sizeof(_sensors_channel.secret));
    memcpy(_sensors_channel.secret, private_sensors_psk, 16);
    mesh::Utils::sha256(_sensors_channel.hash, sizeof(_sensors_channel.hash), _sensors_channel.secret, 16);
  }

  bool isEcoMode() const { return current_mode == MODE_ECO; }

  void loadConfig(FILESYSTEM* fs) {
    _cfg_fs = fs;
    if (!fs->exists(CONFIG_FILE)) return;

  #if defined(RP2040_PLATFORM)
    File file = fs->open(CONFIG_FILE, "r");
  #else
    File file = fs->open(CONFIG_FILE);
  #endif
    if (!file) return;

    SensorConfig cfg;
    size_t n = file.read((uint8_t *)&cfg, sizeof(cfg));
    file.close();

    bool valid = n == sizeof(cfg) && cfg.magic == CONFIG_MAGIC && cfg.version == CONFIG_VERSION
              && cfg.mode <= MODE_STREAM
              && cfg.temp_threshold > -40.0f && cfg.temp_threshold < 85.0f
              && cfg.level_threshold >= 5.0f && cfg.level_threshold <= 100.0f
              && cfg.tank_height_cm >= 5.0f && cfg.tank_height_cm <= 400.0f
              && cfg.stream_interval_secs >= MIN_TX_INTERVAL_SECS && cfg.stream_interval_secs <= MAX_STREAM_INTERVAL_SECS
              && cfg.eco_heartbeat_secs >= MIN_TX_INTERVAL_SECS && cfg.eco_heartbeat_secs <= MAX_HEARTBEAT_SECS;
    if (!valid) {
      Serial.println("[CONFIG] Stored settings invalid, using defaults.");
      return;
    }

    current_mode = (NodeOperatingMode)cfg.mode;
    temp_threshold = cfg.temp_threshold;
    level_threshold = cfg.level_threshold;
    tank_height_cm = cfg.tank_height_cm;
    stream_interval_secs = cfg.stream_interval_secs;
    eco_heartbeat_secs = cfg.eco_heartbeat_secs;
    Serial.println("[CONFIG] Stored settings loaded.");
  }

  void broadcastToChannel(const char* text, uint32_t delay_ms = 0) {
    uint8_t temp[5 + 160 + 32];
    uint32_t timestamp = getRTCClock()->getCurrentTimeUnique();
    memcpy(temp, &timestamp, 4);
    temp[4] = 0;  // TXT_TYPE_PLAIN

    int prefix_len = snprintf((char *)&temp[5], 48, "%s: ", getNodeName());
    int text_len = strlen(text);
    if (prefix_len + text_len > 160) text_len = 160 - prefix_len;
    memcpy(&temp[5 + prefix_len], text, text_len);
    temp[5 + prefix_len + text_len] = 0;

    mesh::Packet* pkt = createGroupDatagram(PAYLOAD_TYPE_GRP_TXT, _sensors_channel, temp, 5 + prefix_len + text_len);
    if (pkt) {
      sendFlood(pkt, delay_ms, (uint8_t)(getNodePrefs()->path_hash_mode + 1));
      Serial.printf("[CHANNEL-TX] -> %s: %s\r\n", getNodeName(), text);
    }
  }

  void sendFrame(const char* type, const char* fields) {
    char frame[96];
    snprintf(frame, sizeof(frame), "%s#%lu %s", type, (unsigned long)frame_seq, fields);
    frame_seq++;
    broadcastToChannel(frame);
  }

  void sendBootFrame() {
    // The RTC restarts from the same value, so without R= every BOOT packet would be identical
    // and receivers would drop it as already seen.
    char fields[40];
    snprintf(fields, sizeof(fields), "V=%d RST=%s R=%04lx", FRAME_SCHEMA_VERSION,
             resetReasonCode(board.getResetReason()), (unsigned long)getRNG()->nextInt(0, 0x10000));
    sendFrame("BOOT", fields);
  }

  int searchChannelsByHash(const uint8_t* hash, mesh::GroupChannel channels[], int max_matches) override {
    if (max_matches > 0 && hash[0] == _sensors_channel.hash[0]) {
      channels[0] = _sensors_channel;
      return 1;
    }
    return 0;
  }

  void onGroupDataRecv(mesh::Packet* packet, uint8_t type, const mesh::GroupChannel& channel, uint8_t* data, size_t len) override {
    if (type == PAYLOAD_TYPE_GRP_TXT && len > 5) {
      uint8_t txt_type = data[4];
      if ((txt_type >> 2) == 0) {  // TXT_TYPE_PLAIN
        data[len] = 0;
        char* text = (char*)&data[5];

        // 1. Ignore if sent by our own node: "<name>: ...", so TT-01 does not also drop TT-010
        const char* my_name = getNodeName();
        size_t name_len = strlen(my_name);
        if (strncmp(text, my_name, name_len) == 0 && text[name_len] == ':') {
          return;
        }

        Serial.printf("[CHANNEL-RX] Recv: %s\r\n", text);

        // 2. Parse and execute command
        char reply[160] = {0};
        if (parseAndExecuteCommand(text, reply, sizeof(reply), true)) {
          if (reply[0] != 0) {
            uint32_t delay_ms = REPLY_BASE_DELAY_MS + (self_id.pub_key[0] % REPLY_SLOTS) * REPLY_SLOT_MS
                              + getRNG()->nextInt(0, 200);
            broadcastToChannel(reply, delay_ms);
          }
        }
      }
    }
  }

  bool executeCommandString(const char* cmd, char* reply, size_t max_reply_len, bool from_channel) {
    const char* my_name = getNodeName();
    const char* args;

    if (strcasecmp(cmd, "help") == 0) {
      if (from_channel) {
        snprintf(reply, max_reply_len, "Channel: [%s|all] read, status. Settings: Remote Management (admin password), type help there", my_name);
      } else {
        snprintf(reply, max_reply_len, "Cmds: read, status, set mode <eco|stream>, set thresh <temp|level|dist> <n>, set tank <cm>, set int <sec>, set hb <sec>, clear, alert, publish");
      }
      return true;
    } else if (!from_channel && strcasecmp(cmd, "help mode") == 0) {
      snprintf(reply, max_reply_len, "Modes: ECO (heartbeat + alert on threshold), STREAM (data every N sec). Usage: set mode eco / set mode stream");
      return true;
    } else if (!from_channel && strcasecmp(cmd, "help thresh") == 0) {
      snprintf(reply, max_reply_len, "Thresh: set thresh temp <C> | set thresh level <%%> | set thresh dist <cm>. Tank: set tank <cm> (sensor to empty bottom)");
      return true;
    } else if (strcasecmp(cmd, "read") == 0) {
      readSensorsNow();
#if HAS_HCSR04
      if (current_distance >= 0.0f) {
        snprintf(reply, max_reply_len, "Dist: %.1f cm | Level: %.1f%%", current_distance, levelFromDistance(current_distance));
      } else {
        snprintf(reply, max_reply_len, "HC-SR04: no valid echo");
      }
#else
      float press = getBarometricPressure(TELEM_CHANNEL_SELF + 1);
      if (press > 0.0f) {
        snprintf(reply, max_reply_len, "T: %.1fC | H: %.1f%% | P: %.1fhPa",
                 getTemperature(TELEM_CHANNEL_SELF + 1), getRelativeHumidity(TELEM_CHANNEL_SELF + 1), press);
      } else {
        snprintf(reply, max_reply_len, "BME280: no data");
      }
#endif
      return true;
    } else if (strcasecmp(cmd, "status") == 0) {
      const char* m_str = (current_mode == MODE_ECO) ? "ECO" : "STREAM";
#if HAS_HCSR04
      snprintf(reply, max_reply_len, "%s: %s | L_th: %.0f%% (hyst -%.0f%%) | Tank: %.0fcm | Int: %lus/%lus",
               my_name, m_str, level_threshold, LEVEL_HYSTERESIS_PCT, tank_height_cm,
               (unsigned long)stream_interval_secs, (unsigned long)eco_heartbeat_secs);
#else
      snprintf(reply, max_reply_len, "%s: %s | T_th: %.1fC (hyst -%.0fC) | Int: %lus/%lus",
               my_name, m_str, temp_threshold, TEMP_HYSTERESIS_C,
               (unsigned long)stream_interval_secs, (unsigned long)eco_heartbeat_secs);
#endif
      return true;
    }

    // Group messages are unsigned, so configuration requires an admin session (Remote Management).
    if (from_channel) return false;

    if (strcasecmp(cmd, "set mode eco") == 0) {
      current_mode = MODE_ECO;
      saveConfig();
      snprintf(reply, max_reply_len, "%s mode set to ECO (alert-only + %lus heartbeat)", my_name, (unsigned long)eco_heartbeat_secs);
      return true;
    } else if (strcasecmp(cmd, "set mode stream") == 0) {
      current_mode = MODE_STREAM;
      saveConfig();
      snprintf(reply, max_reply_len, "%s mode set to STREAM (broadcast every %lus)", my_name, (unsigned long)stream_interval_secs);
      return true;
#if HAS_HCSR04
    } else if (matchCommand(cmd, "set thresh level", &args)) {
      float val = atof(args);
      if (val >= 5.0f && val <= 100.0f) {
        level_threshold = val;
        saveConfig();
        snprintf(reply, max_reply_len, "%s Level thresh set to %.1f%% (clear below %.1f%%)", my_name, level_threshold, level_threshold - LEVEL_HYSTERESIS_PCT);
      } else {
        snprintf(reply, max_reply_len, "%s Invalid level range (5 to 100 %%)", my_name);
      }
      return true;
    } else if (matchCommand(cmd, "set thresh dist", &args)) {
      float val = atof(args);
      float level = levelFromDistance(val);
      if (val >= 2.0f && val < tank_height_cm && level >= 5.0f) {
        level_threshold = level;
        saveConfig();
        snprintf(reply, max_reply_len, "%s Level thresh set to %.1f%% (distance %.1f cm)", my_name, level_threshold, val);
      } else {
        snprintf(reply, max_reply_len, "%s Invalid dist for tank height %.0f cm", my_name, tank_height_cm);
      }
      return true;
    } else if (matchCommand(cmd, "set tank", &args)) {
      float val = atof(args);
      if (val >= 5.0f && val <= 400.0f) {
        tank_height_cm = val;
        saveConfig();
        snprintf(reply, max_reply_len, "%s Tank height set to %.1f cm", my_name, tank_height_cm);
      } else {
        snprintf(reply, max_reply_len, "%s Invalid tank height (5 to 400 cm)", my_name);
      }
      return true;
#else
    } else if (matchCommand(cmd, "set thresh temp", &args)) {
      float val = atof(args);
      if (val > -40.0f && val < 85.0f) {
        temp_threshold = val;
        saveConfig();
        snprintf(reply, max_reply_len, "%s Temp thresh set to %.1f C (clear below %.1f C)", my_name, temp_threshold, temp_threshold - TEMP_HYSTERESIS_C);
      } else {
        snprintf(reply, max_reply_len, "%s Invalid temp range (-40 to 85 C)", my_name);
      }
      return true;
#endif
    } else if (matchCommand(cmd, "set int", &args)) {
      stream_interval_secs = constrain(atoi(args), MIN_TX_INTERVAL_SECS, MAX_STREAM_INTERVAL_SECS);
      saveConfig();
      snprintf(reply, max_reply_len, "%s Stream interval set to %lu s (min %d)", my_name, (unsigned long)stream_interval_secs, MIN_TX_INTERVAL_SECS);
      return true;
    } else if (matchCommand(cmd, "set hb", &args)) {
      eco_heartbeat_secs = constrain(atoi(args), MIN_TX_INTERVAL_SECS, MAX_HEARTBEAT_SECS);
      saveConfig();
      snprintf(reply, max_reply_len, "%s Heartbeat interval set to %lu s (min %d)", my_name, (unsigned long)eco_heartbeat_secs, MIN_TX_INTERVAL_SECS);
      return true;
    } else if (strcasecmp(cmd, "clear") == 0) {
      is_alert_active = false;
      alertIf(false, value_alert, HIGH_PRI_ALERT, "");
      alertIf(false, test_alert, HIGH_PRI_ALERT, "");
#ifdef SENSOR_BATTERY_ALERTS
      low_batt_active = critical_batt_active = false;
      low_batt_count = critical_batt_count = 0;
      alertIf(false, low_batt, LOW_PRI_ALERT, "");
      alertIf(false, critical_batt, HIGH_PRI_ALERT, "");
#endif
      snprintf(reply, max_reply_len, "%s alert states reset", my_name);
      return true;
    } else if (strcasecmp(cmd, "alert") == 0) {
      char alert_text[64];
      snprintf(alert_text, sizeof(alert_text), "TEST: test alarm from %s", my_name);
      sendFrame("ALARM", "TEST=1");
      alertIf(false, test_alert, HIGH_PRI_ALERT, "");   // allow the test to be repeated
      alertIf(true, test_alert, HIGH_PRI_ALERT, alert_text);
      snprintf(reply, max_reply_len, "%s test alert sent", my_name);
      return true;
    } else if (strcasecmp(cmd, "publish") == 0) {
      readSensorsNow();
      sendFrame("D", data_fields);
      snprintf(reply, max_reply_len, "%s data broadcasted", my_name);
      return true;
    }

    return false;
  }

  bool parseAndExecuteCommand(const char* raw_cmd, char* reply, size_t max_reply_len, bool from_channel) {
    while (*raw_cmd == ' ') raw_cmd++;
    if (!*raw_cmd) return false;

    const char* p = raw_cmd;
    if (from_channel) {
      // Channel text is prefixed with the sender: "User: command"
      const char* colon = strchr(raw_cmd, ':');
      if (colon && (colon - raw_cmd) < 32 && *(colon + 1) == ' ') {
        p = colon + 2;
        while (*p == ' ') p++;
      }
    }

    char cmd_buf[128];
    strncpy(cmd_buf, p, sizeof(cmd_buf) - 1);
    cmd_buf[sizeof(cmd_buf) - 1] = 0;

    int len = strlen(cmd_buf);
    while (len > 0 && (cmd_buf[len - 1] == ' ' || cmd_buf[len - 1] == '\r' || cmd_buf[len - 1] == '\n')) {
      cmd_buf[--len] = 0;
    }
    if (len == 0) return false;

    char* token = cmd_buf;
    const char* my_name = getNodeName();

    // Optional addressee: "<own name> ...", or "all ...". A command addressed to another node
    // does not parse as a command here and is ignored.
    size_t name_len = strlen(my_name);
    size_t prefix_len = 0;
    if (name_len > 0 && strncasecmp(token, my_name, name_len) == 0) {
      prefix_len = name_len;
    } else if (strncasecmp(token, "all", 3) == 0) {
      prefix_len = 3;
    }
    if (prefix_len > 0 && (token[prefix_len] == ' ' || token[prefix_len] == ':' || token[prefix_len] == 0)) {
      token += prefix_len;
      if (*token == ':') token++;
      while (*token == ' ') token++;
    }

    if (!*token) {
      snprintf(reply, max_reply_len, "%s alive | Mode: %s", my_name, current_mode == MODE_ECO ? "ECO" : "STREAM");
      return true;
    }

    return executeCommandString(token, reply, max_reply_len, from_channel);
  }

  void onQueryCustomTelemetry(CayenneLPP& telem) override {
#if HAS_HCSR04
    current_distance = hcsr04.readMedianCm();
    if (current_distance >= 0.0f) {
      telem.addAnalogInput(TELEM_CHANNEL_SELF + 2, min(current_distance, LPP_ANALOG_MAX));
    }
#endif
  }

protected:
  mesh::GroupChannel _sensors_channel;

  // settings, persisted in CONFIG_FILE
  NodeOperatingMode current_mode = MODE_ECO;
  float    temp_threshold = 29.0f;
  float    level_threshold = 90.0f;
  float    tank_height_cm = 100.0f;
  uint32_t stream_interval_secs = 60;
  uint32_t eco_heartbeat_secs = 300;

  // periodic frame schedule and alarm state (millis)
  uint32_t last_broadcast_time = 0;
  uint32_t last_heartbeat_time = 0;
  int32_t  stream_offset_ms = 0;
  int32_t  hb_offset_ms = 0;
  uint32_t last_alert_time = 0;
  bool     is_alert_active = false;

#ifdef SENSOR_BATTERY_ALERTS
  Trigger low_batt, critical_batt;
  bool low_batt_active = false;
  bool critical_batt_active = false;
  uint8_t low_batt_count = 0, critical_batt_count = 0;   // readings in a row past the threshold
#endif
  Trigger value_alert;
  Trigger test_alert;
  TimeSeriesData  battery_data;
  float current_distance = -1.0f;
  uint32_t frame_seq = 0;
  uint32_t last_valid_reading_ms = 0;
  char data_fields[48] = "E=1";
  FILESYSTEM* _cfg_fs = NULL;

  void saveConfig() {
    if (_cfg_fs == NULL) return;

    SensorConfig cfg = {};
    cfg.magic = CONFIG_MAGIC;
    cfg.version = CONFIG_VERSION;
    cfg.mode = (uint8_t)current_mode;
    cfg.temp_threshold = temp_threshold;
    cfg.level_threshold = level_threshold;
    cfg.tank_height_cm = tank_height_cm;
    cfg.stream_interval_secs = stream_interval_secs;
    cfg.eco_heartbeat_secs = eco_heartbeat_secs;

  #if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
    _cfg_fs->remove(CONFIG_FILE);
    File file = _cfg_fs->open(CONFIG_FILE, FILE_O_WRITE);
  #elif defined(RP2040_PLATFORM)
    File file = _cfg_fs->open(CONFIG_FILE, "w");
  #else
    File file = _cfg_fs->open(CONFIG_FILE, "w", true);
  #endif
    if (!file) {
      Serial.println("[CONFIG] ERROR: cannot open settings file.");
      return;
    }
    if (file.write((const uint8_t *)&cfg, sizeof(cfg)) != sizeof(cfg)) {
      Serial.println("[CONFIG] ERROR: settings not saved.");
    }
    file.close();
  }

  float levelFromDistance(float dist) const {
    float level = (tank_height_cm - dist) * 100.0f / tank_height_cm;
    return constrain(level, 0.0f, 100.0f);
  }

  void updateAlarm(bool breach, bool cleared, const char* alarm_fields, const char* ok_fields, const char* alert_text) {
    uint32_t now = millis();
    if (!is_alert_active) {
      if (breach) {
        is_alert_active = true;
        last_alert_time = now;
        sendFrame("ALARM", alarm_fields);
        alertIf(true, value_alert, HIGH_PRI_ALERT, alert_text);
      }
    } else if (cleared) {
      is_alert_active = false;
      sendFrame("OK", ok_fields);
      alertIf(false, value_alert, HIGH_PRI_ALERT, "");   // re-arm the direct alert
    } else if (now - last_alert_time >= ALARM_REMINDER_MS) {
      last_alert_time = now;
      sendFrame("ALARM", alarm_fields);
    }
  }

#ifdef SENSOR_BATTERY_ALERTS
  // Separate on and off thresholds, so a voltage hovering at the limit does not repeat the alert.
  void updateBatteryAlert(float volts, float on_v, float off_v, bool& active, uint8_t& count, Trigger& t, AlertPriority pri, const char* text) {
    bool past = active ? (volts > off_v) : (volts < on_v);
    count = past ? count + 1 : 0;
    if (count < BATT_CONFIRM_READS) return;
    count = 0;
    active = !active;
    alertIf(active, t, pri, active ? text : "");
  }
#endif

  // Random offset of up to +/-10% of the period. Two sensors with the same interval would
  // otherwise keep almost the same phase (clocks differ by tens of ppm) and collide for hours.
  int32_t randomOffsetMs(uint32_t period) {
    uint32_t span = period / 10;
    return (int32_t)getRNG()->nextInt(0, 2 * span + 1) - (int32_t)span;
  }

  // This runs only after a sensor read (every SENSOR_READ_INTERVAL_SECS), so "last = now"
  // would round every interval up to the read grid (15 s became 16 s). The schedule advances
  // by whole periods instead, so the mean interval equals the setting, and each frame is sent
  // at its nominal time plus a fresh random offset. After a long pause (boot, alarm, interval
  // change) the schedule restarts from now instead of sending a burst.
  bool periodicDue(uint32_t now, uint32_t& nominal, int32_t& offset, uint32_t period) {
    if ((int32_t)(now - nominal) < (int32_t)period + offset) return false;
    nominal += period;
    if ((int32_t)(now - nominal) >= (int32_t)period) nominal = now;
    offset = randomOffsetMs(period);
    return true;
  }

  void sendPeriodicFrame(const char* hb_fields) {
    uint32_t now = millis();
    if (current_mode == MODE_STREAM) {
      if (periodicDue(now, last_broadcast_time, stream_offset_ms, stream_interval_secs * 1000UL)) {
        sendFrame("D", data_fields);
      }
    } else if (!is_alert_active && periodicDue(now, last_heartbeat_time, hb_offset_ms, eco_heartbeat_secs * 1000UL)) {
      char fields[56];
      snprintf(fields, sizeof(fields), "V=%d %s", FRAME_SCHEMA_VERSION, hb_fields);
      sendFrame("HB", fields);
    }
  }

  void onSensorDataRead() override {
    float batt_voltage = getVoltage(TELEM_CHANNEL_SELF);
    battery_data.recordData(getRTCClock(), batt_voltage);

#ifdef SENSOR_NO_BATTERY
    bool has_battery = false;   // powered over USB without a cell: the BAT reading is the charger output, not a cell voltage
#else
    bool has_battery = batt_voltage >= BATT_PRESENT_MIN_V;
#endif
#ifdef SENSOR_BATTERY_ALERTS
    if (has_battery) {
      updateBatteryAlert(batt_voltage, BATT_CRITICAL_V, BATT_CRITICAL_CLEAR_V, critical_batt_active, critical_batt_count, critical_batt, HIGH_PRI_ALERT, "Battery is critical!");
      updateBatteryAlert(batt_voltage, BATT_LOW_V, BATT_LOW_CLEAR_V, low_batt_active, low_batt_count, low_batt, LOW_PRI_ALERT, "Battery is low");
    }
#endif

    char hb_fields[sizeof(data_fields)] = "E=1";
    char alarm_fields[48];
    char ok_fields[24];
    char alert_text[80];
    strcpy(data_fields, "E=1");

#if HAS_HCSR04
    float dist = current_distance;
    bool have_reading = dist >= 0.0f;   // a missing echo is a sensor fault: it does not raise or end an alarm at once
    if (have_reading) {
      float level = levelFromDistance(dist);
      Serial.printf("[SENSOR-DIST] Distance: %.1f cm, Level: %.1f %%\r\n", dist, level);

      snprintf(data_fields, sizeof(data_fields), "D=%.1f L=%.1f", dist, level);
      strcpy(hb_fields, data_fields);
      snprintf(alarm_fields, sizeof(alarm_fields), "L=%.1f D=%.1f TH=%.0f", level, dist, level_threshold);
      snprintf(ok_fields, sizeof(ok_fields), "L=%.1f", level);
      snprintf(alert_text, sizeof(alert_text), "ALARM: high liquid level %.0f%% (threshold %.0f%%)", level, level_threshold);
      updateAlarm(level >= level_threshold, level < level_threshold - LEVEL_HYSTERESIS_PCT, alarm_fields, ok_fields, alert_text);
    }
#else
    float temp = getTemperature(TELEM_CHANNEL_SELF + 1);
    float humidity = getRelativeHumidity(TELEM_CHANNEL_SELF + 1);
    float pressure = getBarometricPressure(TELEM_CHANNEL_SELF + 1);
    bool have_reading = pressure > 0.0f;
    if (have_reading) {
      Serial.printf("[SENSOR-ENV] Temp: %.2f C, Hum: %.2f %%, Press: %.2f hPa\r\n", temp, humidity, pressure);

      snprintf(data_fields, sizeof(data_fields), "T=%.1f H=%.1f P=%.1f", temp, humidity, pressure);
      snprintf(hb_fields, sizeof(hb_fields), "T=%.1f H=%.1f", temp, humidity);
      snprintf(alarm_fields, sizeof(alarm_fields), "T=%.1f H=%.1f TH=%.1f", temp, humidity, temp_threshold);
      snprintf(ok_fields, sizeof(ok_fields), "T=%.1f", temp);
      snprintf(alert_text, sizeof(alert_text), "ALARM: high temperature %.1f C (threshold %.1f C)", temp, temp_threshold);
      updateAlarm(temp > temp_threshold, temp < temp_threshold - TEMP_HYSTERESIS_C, alarm_fields, ok_fields, alert_text);
    }
#endif

    if (have_reading) {
      last_valid_reading_ms = millis();
    } else if (is_alert_active && millis() - last_valid_reading_ms >= NO_DATA_CLEAR_MS) {
      updateAlarm(false, true, "", "E=1", "");   // end the alarm as a sensor fault
    }

    if (has_battery) {
      char batt_field[12];
      snprintf(batt_field, sizeof(batt_field), " B=%.2f", batt_voltage);
      strncat(data_fields, batt_field, sizeof(data_fields) - strlen(data_fields) - 1);
      strncat(hb_fields, batt_field, sizeof(hb_fields) - strlen(hb_fields) - 1);
    }

    sendPeriodicFrame(hb_fields);
  }

  int querySeriesData(uint32_t start_secs_ago, uint32_t end_secs_ago, MinMaxAvg dest[], int max_num) override {
    battery_data.calcMinMaxAvg(getRTCClock(), start_secs_ago, end_secs_ago, &dest[0], TELEM_CHANNEL_SELF, LPP_VOLTAGE);
    return 1;
  }

  bool handleCustomCommand(uint32_t sender_timestamp, char* command, char* reply) override {
    return parseAndExecuteCommand(command, reply, 150, false);
  }
};

StdRNG fast_rng;
SimpleMeshTables tables;

MyMesh the_mesh(board, radio_driver, *new ArduinoMillis(), fast_rng, rtc_clock, tables);

void halt() {
  Serial.println("[HALT] System halted.");
  while (1) { delay(100); }
}

static char command[160];

#ifdef ESP32
#define ECO_FIRST_SLEEP_MS  120000UL   // stay awake after boot, for setup over USB
#define ECO_MIN_SLEEP_MS    5          // shorter waits are not worth entering light sleep

static bool usbHostPresent() {
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
  return HWCDC::isPlugged();   // USB start-of-frame seen in the last few ms
#else
  return false;
#endif
}
#endif

void setup() {
  Serial.begin(115200);
  delay(1200);

  Serial.println();
  Serial.println("==================================================");
  Serial.printf("[BOOT] MeshCore %s Node Starting...\r\n", FIRMWARE_ROLE);
  Serial.printf("[BOOT] Firmware: %s | Date: %s\r\n", FIRMWARE_VERSION, FIRMWARE_BUILD_DATE);
  Serial.println("==================================================");

  board.begin();
  Serial.println("[BOOT] Board initialized.");

#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.begin();
#endif

#ifdef DISPLAY_CLASS
  if (display.begin()) {
    display.startFrame();
    display.print("Please wait...");
    display.endFrame();
  }
#endif

#if HAS_HCSR04
  hcsr04.begin();
  Serial.printf("[INIT] HC-SR04 ultrasonic sensor initialized on Trig=GPIO%d, Echo=GPIO%d\r\n",
                PIN_HCSR04_TRIG, PIN_HCSR04_ECHO);
#endif

  if (!radio_init()) {
    Serial.println("[ERROR] Radio init failed!");
    halt();
  }
  Serial.println("[BOOT] Radio initialized successfully.");

  fast_rng.begin(radio_driver.getRngSeed());

  FILESYSTEM* fs;
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  InternalFS.begin();
  fs = &InternalFS;
  IdentityStore store(InternalFS, "");
#elif defined(ESP32)
  SPIFFS.begin(true);
  fs = &SPIFFS;
  IdentityStore store(SPIFFS, "/identity");
#elif defined(RP2040_PLATFORM)
  LittleFS.begin();
  fs = &LittleFS;
  IdentityStore store(LittleFS, "/identity");
  store.begin();
#else
  #error "need to define filesystem"
#endif
  if (!store.load("_main", the_mesh.self_id)) {
    MESH_DEBUG_PRINTLN("Generating new keypair");
    the_mesh.self_id = radio_new_identity();
    int count = 0;
    while (count < 10 && (the_mesh.self_id.pub_key[0] == 0x00 || the_mesh.self_id.pub_key[0] == 0xFF)) {
      the_mesh.self_id = radio_new_identity(); count++;
    }
    store.save("_main", the_mesh.self_id);
  }

  Serial.print("[BOOT] Sensor Node ID: ");
  mesh::Utils::printHex(Serial, the_mesh.self_id.pub_key, PUB_KEY_SIZE); Serial.println();

  command[0] = 0;

  Serial.println("[BOOT] Initializing sensors manager...");
  sensors.begin();
  Serial.println("[BOOT] Sensors manager initialized.");

  the_mesh.begin(fs);
  the_mesh.loadConfig(fs);
  Serial.printf("[BOOT] MeshCore node active: %s\r\n", the_mesh.getNodeName());

#ifdef DISPLAY_CLASS
  ui_task.begin(the_mesh.getNodePrefs(), FIRMWARE_BUILD_DATE, FIRMWARE_VERSION);
#endif

#if ENABLE_ADVERT_ON_BOOT == 1
  the_mesh.sendSelfAdvertisement(16000, false);
#endif

  the_mesh.sendBootFrame();
}

void loop() {
  int len = strlen(command);
  while (Serial.available() && len < sizeof(command)-1) {
    char c = Serial.read();
    if (c != '\n') {
      command[len++] = c;
      command[len] = 0;
    }
    Serial.print(c);
  }
  if (len == sizeof(command)-1) {
    command[sizeof(command)-1] = '\r';
  }

  if (len > 0 && command[len - 1] == '\r') {
    command[len - 1] = 0;
    char reply[160];
    reply[0] = 0;
    the_mesh.handleCommand(0, command, reply);
    if (reply[0]) {
      Serial.print("  -> "); Serial.println(reply);
    }
    command[0] = 0;
  }

  the_mesh.loop();
  sensors.loop();
#ifdef DISPLAY_CLASS
  ui_task.loop();
#endif
  rtc_clock.tick();
#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.loop();
#endif
#ifdef ESP32
  // ECO: light sleep between events. The radio stays in RX and wakes the CPU on a packet (DIO1),
  // the timer wakes it for the next sensor read, so commands and alarms work as before.
  // Not in the first minutes after boot (setup over USB) nor while a USB host is attached
  // (light sleep would drop the console).
  if (the_mesh.isEcoMode() && millis() > ECO_FIRST_SLEEP_MS && !usbHostPresent() && !the_mesh.hasPendingWork()) {
    uint32_t ms = the_mesh.msUntilNextRead();
    if (ms > ECO_MIN_SLEEP_MS) {
      board.lightSleepMs(ms);
      return;
    }
  }
  // Without a yield the loop spins at full clock: measured 57 mA between frames on LT-01,
  // against ~37 mA while the CPU idles in delay(). The radio flags packets by interrupt,
  // so a 1 ms pause per pass loses nothing.
  delay(1);
#elif defined(NRF52_PLATFORM)
  // nRF52: loop() is otherwise called back to back and the CPU never idles (measured 13.8 mA
  // at 5 V on TT-01 in both modes). In ECO wait for any interrupt (radio DIO1, RTOS tick, USB),
  // as simple_repeater does with powersaving on; the USB console keeps working because TinyUSB
  // runs in its own task. In STREAM yield to the idle task, which also sleeps the CPU.
  if (the_mesh.isEcoMode() && !the_mesh.hasPendingWork()) {
    board.sleep(0);
    return;
  }
  delay(1);
#endif
}
