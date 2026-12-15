// Link test receiver for the NINA-W102 on the MKR WiFi 1010.
// Echoes 'P' packets straight back to the sender and reports per-second rx stats over UART (460800, same as nina_fw).
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint32_t seq;
  uint8_t idx, cnt;
  uint32_t t_us;
  int8_t fwd_rssi;
} hdr_t;
#define HDR sizeof(hdr_t)

typedef struct { uint8_t mac[6]; hdr_t h; } echo_job_t;

typedef struct { uint32_t rx, bytes, gaps, dups; int32_t rssi_sum; } stats_t;
static stats_t st[2];  // 0 = P, 1 = B
static int64_t last_lin[2] = {-1, -1};
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static QueueHandle_t echo_q;

static void onRecv(const esp_now_recv_info_t *info, const uint8_t *d, int len) {
  if (len < (int)HDR || (d[0] != 'P' && d[0] != 'B')) return;
  hdr_t h; memcpy(&h, d, HDR);
  int k = h.type == 'B';
  int8_t rssi = info->rx_ctrl->rssi;
  int64_t lin = (int64_t)h.seq * h.cnt + h.idx;  // packet number within a test run
  portENTER_CRITICAL(&mux);
  stats_t &s = st[k];
  s.rx++; s.bytes += len; s.rssi_sum += rssi;
  if (lin == last_lin[k]) s.dups++;
  else if (lin > last_lin[k]) s.gaps += lin - last_lin[k] - 1;
  // lin < last: a new run started, no gap
  last_lin[k] = lin;
  portEXIT_CRITICAL(&mux);
  if (h.type == 'P') {
    echo_job_t j;
    memcpy(j.mac, info->src_addr, 6);
    j.h = h; j.h.type = 'E'; j.h.fwd_rssi = rssi;
    xQueueSend(echo_q, &j, 0);
  }
}

// Sends echoes outside the Wi-Fi task; high priority keeps the added latency small.
static void echoTask(void *) {
  echo_job_t j;
  for (;;) {
    xQueueReceive(echo_q, &j, portMAX_DELAY);
    if (!esp_now_is_peer_exist(j.mac)) {
      esp_now_peer_info_t p = {};
      memcpy(p.peer_addr, j.mac, 6);
      p.channel = 6;
      esp_now_add_peer(&p);
    }
    esp_now_send(j.mac, (uint8_t *)&j.h, HDR);
  }
}

void setup() {
  Serial.begin(460800);
  echo_q = xQueueCreate(32, sizeof(echo_job_t));
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);
  esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE);
  esp_now_init();
  xTaskCreate(echoTask, "echo", 4096, NULL, 20, NULL);
  esp_now_register_recv_cb(onRecv);
  Serial.printf("NREADY %s\n", WiFi.macAddress().c_str());
}

void loop() {
  delay(1000);
  stats_t snap[2];
  portENTER_CRITICAL(&mux);
  memcpy(snap, st, sizeof st);
  memset(st, 0, sizeof st);
  portEXIT_CRITICAL(&mux);
  for (int k = 0; k < 2; k++)
    if (snap[k].rx)
      Serial.printf("N %c %lu %lu %lu %lu %ld\n", k ? 'B' : 'P', snap[k].rx, snap[k].bytes,
                    snap[k].gaps, snap[k].dups, snap[k].rssi_sum / (int32_t)snap[k].rx);
}
