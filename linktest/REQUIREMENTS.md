# Non-functional requirements for the radar → display radio link

Scope: the ESP-NOW link from the ESP32-C3 (radar side) to the NINA-W102 on the MKR WiFi 1010 (display side), measured with `linktest.py`. Thresholds are proposed values derived from the product (10 fps radar frames of up to 352 B, red band at 1.5 m). They haven't been agreed yet.

Metric names are as the script prints them in its `RESULT` lines; times are in ms. One-way latency is taken as half the round trip, because the boards share no clock.

## Requirements

| ID     | Requirement                                 | Metric (script output)                                    | Threshold                                | Desk baseline (2026-12-15) | Rationale                                                                        |
|--------|---------------------------------------------|-----------------------------------------------------------|------------------------------------------|----------------------------|----------------------------------------------------------------------------------|
| NFR-01 | Radar frames reach the display side quickly | stream `rtt_p95` / 2                                    | ≤ 25 ms one way (p95)                    | 7.6 ms                     | A car closing at 30 km/h covers 0.2 m in 25 ms; small against the 1.5 m red band |
| NFR-02 | No frame is badly late                      | stream `rtt_max` / 2                                    | ≤ 50 ms one way                          | 15 ms                      | Half the 100 ms frame period so a late frame never overlaps the next one         |
| NFR-03 | Small-message latency is low                | latency `rtt_p99`                                       | ≤ 20 ms round trip                       | 10.1 ms                    | Headroom for future control or acknowledgement messages                          |
| NFR-04 | Frame timing is steady                      | stream `jitter`                                         | ≤ 10 ms                                  | 2.4 ms                     | Keeps the distance and arrow updates evenly spaced at 10 fps                     |
| NFR-05 | Few radar frames are lost                   | stream `frame_loss_%`                                  | ≤ 1 %                                    | 0 %                        | One lost frame in 100 is one missing 100 ms update every 10 s                    |
| NFR-06 | Forward packet loss is low                  | stream and latency `fwd_loss_%`                        | ≤ 1 %                                    | 0 %                        | Isolates the C3 → NINA direction the product actually uses                       |
| NFR-07 | Retries absorb interference                 | `ack_fail` / `pkts_sent` and throughput `ack_ok_%` | ≥ 99 % acknowledged                      | 100 %                      | Unicast hardware retries should hide short dropouts                              |
| NFR-08 | No duplicate packets are delivered          | throughput `dups`                                       | 0 per run                                | 0                          | A duplicate frame would be shown twice and upset the arrow logic                 |
| NFR-09 | Link has bandwidth headroom                 | throughput `goodput_kbit/s` at 250 B                    | ≥ 140 kbit/s                             | 492 kbit/s                 | 5× the 28 kbit/s peak radar stream (352 B at 10 fps)                             |
| NFR-10 | Link has signal margin                      | `rssi_fwd` and `rssi_back`                            | ≥ −80 dBm                                | −52 / −37 dBm              | Leaves ≥ 15 dB above LR mode sensitivity for fading and body blocking            |
| NFR-11 | Performance holds over a ride               | NFR-01 to NFR-08 over a long stream                       | all met for 10 min; no timeout or reboot | not run                    | A short run hides slow leaks and drift                                           |
| NFR-12 | Performance holds when mounted              | NFR-01 to NFR-10 with boards in place on the bike         | all met                                  | not run                    | Real distance and the rider's body sit between radar and display                 |
| NFR-13 | Performance holds in a busy 2.4 GHz band    | NFR-01 to NFR-08 with interference on channel 6           | all met                                  | not run                    | Phones and Wi-Fi share channel 6 on the road                                     |

## Tests

Run from `linktest/` with the test firmware flashed (see `README.md`). A test passes when every check in its last column holds on the `RESULT` lines.

| Test              | Verifies                           | Set-up                                                                            | Command                                                                 | Pass when                                                                                   |
|-------------------|------------------------------------|-----------------------------------------------------------------------------------|-------------------------------------------------------------------------|---------------------------------------------------------------------------------------------|
| T-01 Latency      | NFR-03 NFR-06 NFR-07 NFR-10        | Boards on a desk 1 m apart                                                        | `./linktest.py --tests latency --latency-pings 1000`                  | `rtt_p99` ≤ 20; `fwd_loss_%` ≤ 1; `ack_fail` ≤ 1 % of `pkts_sent`; both RSSI ≥ −80 |
| T-02 Stream       | NFR-01 NFR-02 NFR-04 NFR-05 NFR-06 | As T-01                                                                           | `./linktest.py --tests stream --stream-secs 60`                       | `rtt_p95` ≤ 50; `rtt_max` ≤ 100; `jitter` ≤ 10; `frame_loss_%` ≤ 1                 |
| T-03 Throughput   | NFR-07 NFR-08 NFR-09               | As T-01                                                                           | `./linktest.py --tests throughput --sizes 32,128,250 --blast-secs 10` | 250 B `goodput_kbit/s` ≥ 140; every `ack_ok_%` ≥ 99; every `dups` = 0                |
| T-04 Endurance    | NFR-11                             | As T-01                                                                           | `./linktest.py --tests stream --stream-secs 600`                      | T-02 limits met; no `timed out` line; second-by-second `rtt avg` does not trend upwards |
| T-05 Mounted      | NFR-12                             | Radar board at the rear of the bike; display board on the handlebar; rider seated | `./linktest.py \| tee mounted.log`                                    | T-01 to T-03 limits met                                                                     |
| T-06 Range sweep  | NFR-10 NFR-12                      | Line of sight at 1 m; 2 m; 5 m; 10 m                                              | `./linktest.py --tests latency`                                       | RSSI ≥ −80 at the mounted distance; note where loss starts                                  |
| T-07 Interference | NFR-13                             | As T-01 plus a phone hotspot or laptop streaming video on channel 6 within 1 m    | `./linktest.py --tests latency,stream`                                | T-01 and T-02 limits met                                                                    |

## Limits of these tests

- The test firmware keeps the C3 radio on. Production wakes it every 100 ms for a 5 ms window, which these tests don't exercise, so production latency could be higher.
- The NINA → SAMD21 UART leg (460800 baud) and the display update aren't covered. NFR-01 and NFR-02 therefore cover the radio leg only, not the time until the LEDs change.
- `frame_loss_%` counts a frame as lost when any of its echoes is missing, so it overstates forward loss. If it fails, check `fwd_loss_%` and `echo_loss_%` to see which direction lost the packets.
- The desk baseline comes from a short run (100 pings, 5 s of stream, 3 s per packet size). It shows the link is far inside every threshold on a desk. It doesn't show the thresholds hold on a bike.
