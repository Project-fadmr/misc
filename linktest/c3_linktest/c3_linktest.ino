// Link test sender for the ESP32-C3 SuperMini. Driven by linktest.py over USB serial.
// Radio settings match Firmware/esp32-c3-super-mini/src/espnow_ll.c: LR, ch 6, 8.5 dBm, unicast to the NINA.
// Unlike production the radio stays on (no 100 ms wake window), so echoes can come back.
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

static const uint8_t NINA_MAC[6] = {0x84, 0xCC, 0xA8, 0x2B, 0xE8, 0xA0};
#define MAX_PKT 250

typedef struct __attribute__((packed)) {
  uint8_t type;   // 'P' ping, 'E' echo, 'B' blast
  uint32_t seq;
  uint8_t idx, cnt;
  uint32_t t_us;
  int8_t fwd_rssi;  // echo only: RSSI the NINA saw
} hdr_t;
#define HDR sizeof(hdr_t)

typedef struct { uint32_t seq; uint8_t idx, cnt; uint32_t rtt; int8_t fwd, back; } echo_t;

static QueueHandle_t echo_q;
static SemaphoreHandle_t sent_sem;
static volatile bool sent_ok;
static uint8_t pkt[MAX_PKT];

static void onSent(const wifi_tx_info_t *, esp_now_send_status_t s) {
  sent_ok = (s == ESP_NOW_SEND_SUCCESS);
  xSemaphoreGive(sent_sem);
}

static void onRecv(const esp_now_recv_info_t *info, const uint8_t *d, int len) {
  uint32_t now = micros();
  if (len < (int)HDR || d[0] != 'E') return;
  hdr_t h; memcpy(&h, d, HDR);
  echo_t e = {h.seq, h.idx, h.cnt, now - h.t_us, h.fwd_rssi, (int8_t)info->rx_ctrl->rssi};
  xQueueSend(echo_q, &e, 0);
}

static void drain() {
  echo_t e;
  while (xQueueReceive(echo_q, &e, 0) == pdTRUE)
    Serial.printf("E %lu %u %u %lu %d %d\n", e.seq, e.idx, e.cnt, e.rtt, e.fwd, e.back);
}

// Send one packet and wait for the MAC-layer ACK result, like espnow_ll does.
static bool sendWait(size_t len) {
  xSemaphoreTake(sent_sem, 0);  // drop a late callback
  if (esp_now_send(NINA_MAC, pkt, len) != ESP_OK) return false;
  if (xSemaphoreTake(sent_sem, pdMS_TO_TICKS(100)) != pdTRUE) return false;
  return sent_ok;
}

static void waitDraining(uint32_t ms) {
  uint32_t t0 = millis();
  while (millis() - t0 < ms) { drain(); delay(1); }
}

// PING n size interval: n frames of size bytes, split into packets like espnow_ll; NINA echoes each packet.
static void doPing(uint32_t n, uint32_t size, uint32_t interval) {
  const uint32_t per = MAX_PKT - HDR;
  uint8_t cnt = (size + per - 1) / per;
  if (cnt == 0) cnt = 1;
  for (uint32_t seq = 0; seq < n; seq++) {
    uint32_t t0 = millis(), t0us = micros();  // frame latency counts from the first packet
    for (uint8_t i = 0; i < cnt; i++) {
      uint32_t body = (i == cnt - 1) ? size - per * (cnt - 1) : per;
      hdr_t h = {'P', seq, i, cnt, t0us, 0};
      memcpy(pkt, &h, HDR);
      bool ok = sendWait(HDR + body);
      Serial.printf("S %lu %u %d\n", seq, i, ok);
      drain();
    }
    while (millis() - t0 < interval) { drain(); delay(1); }
  }
  waitDraining(500);
}

// BLAST secs size: back-to-back packets, each waiting for its ACK. Reports once a second.
static void doBlast(uint32_t secs, uint32_t size) {
  if (size < HDR) size = HDR;
  if (size > MAX_PKT) size = MAX_PKT;
  uint32_t seq = 0, sent = 0, ok = 0, t_end = millis() + secs * 1000, t_rep = millis() + 1000;
  while ((int32_t)(millis() - t_end) < 0) {
    hdr_t h = {'B', seq++, 0, 1, micros(), 0};
    memcpy(pkt, &h, HDR);
    sent++;
    ok += sendWait(size);
    if ((int32_t)(millis() - t_rep) >= 0) {
      Serial.printf("B %lu %lu %lu\n", sent, ok, ok * size);
      sent = ok = 0;
      t_rep += 1000;
    }
  }
  if (sent) Serial.printf("B %lu %lu %lu\n", sent, ok, ok * size);
  delay(1500);  // let the NINA report its last second
}

void setup() {
  Serial.begin(115200);
  Serial.println("BOOT");
  echo_q = xQueueCreate(64, sizeof(echo_t));
  sent_sem = xSemaphoreCreateBinary();
  memset(pkt, 0xA5, sizeof pkt);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // SuperMini antenna: full power barely radiates
  esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);
  esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE);
  esp_now_init();
  esp_now_register_send_cb(onSent);
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, NINA_MAC, 6);
  peer.channel = 6;
  esp_now_add_peer(&peer);
  Serial.printf("READY %s\n", WiFi.macAddress().c_str());
}

void loop() {
  if (!Serial.available()) { drain(); delay(1); return; }
  String line = Serial.readStringUntil('\n');
  uint32_t a = 0, b = 0, c = 0;
  if (sscanf(line.c_str(), "PING %lu %lu %lu", &a, &b, &c) == 3) doPing(a, b, c);
  else if (sscanf(line.c_str(), "BLAST %lu %lu", &a, &b) == 2) doBlast(a, b);
  else if (line.startsWith("HELLO")) Serial.printf("READY %s\n", WiFi.macAddress().c_str());
  else { Serial.println("ERR"); return; }
  Serial.println("DONE");
}
