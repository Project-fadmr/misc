// Broadcasts ../OUT.bin over ESP-NOW (channel 6, LR mode, packets of [seq, 0, 1] + 247 B slice), forever, at the radar's byte rate.
// Regenerate the data after changing OUT.bin:  ./gen_out_bin.sh
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "out_bin.h"

const uint8_t CHANNEL = 6;
// Header [seq, idx=0, count=1] = one single-packet frame, same format as Firmware/esp32-c3-super-mini/src/espnow_ll.c
const uint8_t HDR[3] = {0x00, 0x00, 0x01};
const size_t CHUNK = 250 - sizeof(HDR);  // ESP-NOW v1 max payload minus header
// OUT.bin holds 356 frames at 100 ms (frameCfg in profile_test.cfg), so one pass should take 35.6 s.
const uint32_t LOOP_MS = 356 * 100;
const uint32_t CHUNK_US = (uint64_t)LOOP_MS * 1000 * CHUNK / OUT_bin_len;  // ~88 ms per packet

uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
size_t pos = 0;
uint32_t next_us;
uint8_t pkt[250];

void setup() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // SuperMini antenna mismatch: full power barely radiates (same as c3_sender.ino)
  esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);  // receiver listens in LR mode
  esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) ESP.restart();
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BCAST, 6);
  peer.channel = CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  if (esp_now_add_peer(&peer) != ESP_OK) ESP.restart();
  memcpy(pkt, HDR, sizeof(HDR));
  next_us = micros();
}

void loop() {
  size_t n = min(CHUNK, (size_t)(OUT_bin_len - pos));
  memcpy(pkt + sizeof(HDR), OUT_bin + pos, n);
  if (esp_now_send(BCAST, pkt, sizeof(HDR) + n) != ESP_OK) return;  // TX queue full: retry same slice
  pkt[0]++;  // new seq per frame, so the receiver doesn't drop repeats
  pos += n;
  if (pos >= OUT_bin_len) pos = 0;
  next_us += CHUNK_US;  // absolute schedule, so send time doesn't drift the rate
  int32_t wait = (int32_t)(next_us - micros());
  if (wait > 0) delayMicroseconds(wait);
}
