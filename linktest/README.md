# ESP-NOW link test (C3 → NINA)

Nonfunctional tests of the radio link: latency/jitter, packet loss in each direction, throughput against packet size. Radio settings match production (LR, channel 6, 8.5 dBm on the C3, unicast with ACK), but the C3 radio stays on with no 100 ms wake window, so echoes can come back.

Run (needs `uv`; it installs pyserial itself):

    ./linktest.py                      # latency + 30 s production-like stream + throughput sweep
    ./linktest.py --tests throughput --sizes 50,100,150,200,250 --blast-secs 10
    ./linktest.py --help
    ./linktest.py | tee run.log        # keep a copy

Tests:
- **latency**: 32 B pings at 50 Hz. The NINA echoes each one straight back. Reports RTT min/avg/p50/p95/p99/max, jitter, and one-way latency estimated as RTT/2.
- **stream**: 352 B frames at 10 fps, sent as 2 packets like `espnow_ll`. Frame latency runs from the first packet sent to the last echo received.
- **throughput**: back-to-back packets, each one waiting for its MAC ACK, as `espnow_ll` does.

Loss columns: `ack_fail` means the C3 got no ACK after the hardware retries. `fwd_loss_%` means C3 → NINA. `echo_loss_%` means NINA → C3. `rx_loss_%` counts sequence gaps seen at the NINA.
Not covered: the NINA → SAMD21 UART leg. The NINA only sends its once-a-second stats over it.

## Flashing (Arduino CLI, esp32 core 4.0.0, samd 1.8.14)

    MKR=$(readlink -f /dev/serial/by-id/usb-Arduino*)
    C3=$(readlink -f /dev/serial/by-id/usb-Espressif*)
    arduino-cli upload -p $MKR --fqbn arduino:samd:mkrwifi1010 ~/Arduino/libraries/WiFiNINA/examples/Tools/SerialNINAPassthrough
    arduino-cli compile --upload -p $MKR --fqbn esp32:esp32:esp32:FlashSize=2M,FlashFreq=40,FlashMode=dio,PartitionScheme=minimal,UploadSpeed=115200 nina_linktest
    arduino-cli compile --upload -p $MKR --fqbn arduino:samd:mkrwifi1010 mkr_linktest_bridge
    arduino-cli compile --upload -p $C3  --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc c3_linktest

The C3 reboots every time its port is opened. If the script says the C3 is not answering, replug the C3.
To go back to production, flash `Firmware/mkr1010/src/nina_fw` (through the passthrough again) and `Firmware/mkr1010/src/main`, and the C3 production image.
