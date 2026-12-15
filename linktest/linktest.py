#!/usr/bin/env -S uv run --script
# /// script
# dependencies = ["pyserial"]
# ///
"""Nonfunctional tests of the C3 -> NINA ESP-NOW link: latency, jitter, packet loss, throughput.

Needs the test firmware in this folder on both boards (see README.md). Run: ./linktest.py
Prints live per-second lines while each test runs, then a summary per test.
"""
import argparse, glob, queue, statistics, sys, threading, time
from collections import defaultdict

import serial

C3_GLOB = "/dev/serial/by-id/usb-Espressif*"
MKR_GLOB = "/dev/serial/by-id/usb-Arduino*MKR*"


def open_port(pattern, override):
    path = override or next(iter(glob.glob(pattern)), None)
    if not path:
        sys.exit(f"no serial port matches {pattern}")
    s = serial.Serial()
    s.port, s.baudrate, s.timeout, s.write_timeout = path, 115200, 0.2, 2
    s.dtr = s.rts = False  # don't reset the C3 into its bootloader on open
    s.open()
    return s


def reader(name, ser, q):
    buf = b""
    while True:
        buf += ser.read(ser.in_waiting or 1)
        *lines, buf = buf.split(b"\n")
        for l in lines:
            q.put((name, l.decode(errors="replace").strip()))


def pct(xs, p):
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(round(p / 100 * (len(xs) - 1))))]


def jitter(xs):
    """Mean absolute difference of consecutive samples (RFC 3550 style, unsmoothed)."""
    return statistics.mean(abs(a - b) for a, b in zip(xs, xs[1:])) if len(xs) > 1 else 0.0


class Ping:
    """Aggregates S/E lines from the C3 and 'N P' lines from the NINA."""

    def __init__(self):
        self.sent = self.ack_fail = self.nina_rx = self.nina_gaps = 0
        self.echo = defaultdict(dict)  # seq -> {idx: rtt_us}
        self.cnt = {}
        self.rssi_fwd, self.rssi_back = [], []

    def feed(self, src, f):
        if src == "c3" and f[0] == "S":
            self.sent += 1
            self.ack_fail += f[3] == "0"
        elif src == "c3" and f[0] == "E":
            seq, idx, cnt, rtt = map(int, f[1:5])
            self.echo[seq][idx] = rtt
            self.cnt[seq] = cnt
            self.rssi_fwd.append(int(f[5])); self.rssi_back.append(int(f[6]))
        elif src == "mkr" and f[:2] == ["N", "P"]:
            self.nina_rx += int(f[2]); self.nina_gaps += int(f[4])

    def frame_lat_ms(self):
        """Per completed frame: latency from first packet sent to last echo back."""
        return [max(e.values()) / 1000 for s, e in sorted(self.echo.items()) if len(e) == self.cnt[s]]

    def summary(self, frames):
        lat = self.frame_lat_ms()
        echoes = sum(len(e) for e in self.echo.values())
        out = {
            "frames": frames, "frames_ok": len(lat),
            "frame_loss_%": 100 * (1 - len(lat) / frames) if frames else 0,
            "pkts_sent": self.sent, "ack_fail": self.ack_fail,
            "fwd_loss_%": 100 * (1 - self.nina_rx / self.sent) if self.sent else 0,
            "echo_loss_%": 100 * (1 - echoes / self.nina_rx) if self.nina_rx else 0,
        }
        if lat:
            out.update({"rtt_min": min(lat), "rtt_avg": statistics.mean(lat), "rtt_p50": pct(lat, 50),
                        "rtt_p95": pct(lat, 95), "rtt_p99": pct(lat, 99), "rtt_max": max(lat),
                        "jitter": jitter(lat), "one_way_est": statistics.mean(lat) / 2,
                        "rssi_fwd": statistics.mean(self.rssi_fwd), "rssi_back": statistics.mean(self.rssi_back)})
        return out


class Rig:
    def __init__(self, c3, mkr):
        self.q = queue.Queue()
        self.c3 = open_port(C3_GLOB, c3)
        self.mkr = open_port(MKR_GLOB, mkr)
        for n, s in (("c3", self.c3), ("mkr", self.mkr)):
            threading.Thread(target=reader, args=(n, s, self.q), daemon=True).start()
        # Opening the port reboots the C3. Bytes sent before its Serial.begin() wedge the USB FIFO, so wait for the boot READY.
        if self.wait_for("READY", 4):
            return
        for _ in range(5):
            self.c3.write(b"HELLO\n")
            if self.wait_for("READY", 0.5):
                return
        sys.exit("C3 test firmware not answering (is c3_linktest flashed? if it was, replug the C3)")

    def wait_for(self, word, timeout):
        end = time.time() + timeout
        while time.time() < end:
            try:
                src, l = self.q.get(timeout=0.1)
            except queue.Empty:
                continue
            if src == "c3" and l.startswith(word):
                print(f"  C3 {l}")
                return True
        return False

    def run(self, cmd, timeout, on_line, on_tick):
        while not self.q.empty():
            self.q.get()
        self.c3.write((cmd + "\n").encode())
        end, tick = time.time() + timeout, time.time() + 1
        while time.time() < end:
            try:
                src, l = self.q.get(timeout=0.05)
                f = l.split()
                if src == "c3" and l == "DONE":
                    break
                if f:
                    on_line(src, f)
            except queue.Empty:
                pass
            if time.time() >= tick:
                on_tick(); tick += 1
        else:
            print("  !! timed out waiting for DONE")
        # the NINA reports once a second: collect its last report
        end = time.time() + 1.2
        while time.time() < end:
            try:
                src, l = self.q.get(timeout=0.05)
                if src == "mkr" and l.split():
                    on_line(src, l.split())
            except queue.Empty:
                pass


def fmt(d):
    return "  ".join(f"{k}={v:.2f}" if isinstance(v, float) else f"{k}={v}" for k, v in d.items())


def test_ping(rig, title, frames, size, interval_ms):
    print(f"\n== {title}: {frames} frames x {size} B every {interval_ms} ms ==")
    p, t0 = Ping(), time.time()

    def tick():
        lat = p.frame_lat_ms()[-50:]
        last = f"rtt avg {statistics.mean(lat):6.2f} ms  p95 {pct(lat, 95):6.2f} ms" if lat else "no echoes yet"
        print(f"  t={time.time() - t0:5.1f}s  pkts {p.sent:5d}  nina_rx {p.nina_rx:5d}  "
              f"frames_ok {len(p.frame_lat_ms()):5d}  {last}", flush=True)

    rig.run(f"PING {frames} {size} {interval_ms}", frames * interval_ms / 1000 * 2 + 15, p.feed, tick)
    print("  RESULT " + fmt(p.summary(frames)) + "   (times in ms, RSSI in dBm)")


def test_blast(rig, secs, size):
    print(f"\n== Throughput: {secs} s back-to-back, {size} B packets, each waits for its ACK ==")
    tot = defaultdict(int)
    rssi = []

    def line(src, f):
        if src == "c3" and f[0] == "B":
            sent, ok, b = map(int, f[1:4])
            tot["sent"] += sent; tot["acked"] += ok
            print(f"  C3   sent {sent:5d}  acked {ok:5d}  tx_goodput {b * 8 / 1000:7.1f} kbit/s", flush=True)
        elif src == "mkr" and f[:2] == ["N", "B"]:
            rx, b, gaps, dups, r = map(int, f[2:7])
            tot["rx"] += rx; tot["bytes"] += b; tot["gaps"] += gaps; tot["dups"] += dups; tot["secs"] += 1
            rssi.append(r)
            print(f"  NINA rx   {rx:5d}  lost {gaps:4d}  dup {dups:3d}  rx_rate {b * 8 / 1000:7.1f} kbit/s  rssi {r} dBm", flush=True)

    rig.run(f"BLAST {secs} {size}", secs + 15, line, lambda: None)
    rx = tot["rx"]
    res = {"pkt_size": size, "pkts_sent": tot["sent"],
           "ack_ok_%": 100 * tot["acked"] / tot["sent"] if tot["sent"] else 0,
           "rx_loss_%": 100 * tot["gaps"] / (rx + tot["gaps"]) if rx else 100.0, "dups": tot["dups"],
           "goodput_kbit/s": tot["bytes"] * 8 / 1000 / secs, "pkts/s": rx / secs,
           "rssi": statistics.mean(rssi) if rssi else float("nan")}
    print("  RESULT " + fmt(res))
    return res


def selftest():
    p = Ping()
    for l in ["S 0 0 1", "S 0 1 1", "S 1 0 0", "S 1 1 1", "E 0 0 2 1000 -50 -60", "E 0 1 2 3000 -50 -60",
              "E 1 1 2 2000 -52 -62"]:
        p.feed("c3", l.split())
    p.feed("mkr", "N P 3 99 1 0 -50".split())
    s = p.summary(2)
    assert s["frames_ok"] == 1 and s["frame_loss_%"] == 50 and s["ack_fail"] == 1, s
    assert s["rtt_max"] == 3.0 and abs(s["fwd_loss_%"] - 25) < 1e-9 and s["echo_loss_%"] == 0, s
    assert jitter([1, 3, 2]) == 1.5 and pct([1, 2, 3, 4], 50) == 3
    print("selftest ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tests", default="latency,stream,throughput", help="comma list of latency,stream,throughput")
    ap.add_argument("--latency-pings", type=int, default=300, help="pings in the latency test (32 B, 50 Hz)")
    ap.add_argument("--stream-secs", type=int, default=30, help="production-like stream: 352 B frames at 10 fps")
    ap.add_argument("--blast-secs", type=int, default=5, help="seconds per throughput size")
    ap.add_argument("--sizes", default="32,128,250", help="packet sizes for the throughput sweep (max 250)")
    ap.add_argument("--c3", help="C3 port (default: auto)")
    ap.add_argument("--mkr", help="MKR port (default: auto)")
    ap.add_argument("--selftest", action="store_true", help="check the statistics code, no hardware")
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    tests = a.tests.split(",")
    rig = Rig(a.c3, a.mkr)
    if "latency" in tests:
        test_ping(rig, "Latency / jitter", a.latency_pings, 32, 20)
    if "stream" in tests:
        test_ping(rig, "Production-like stream", a.stream_secs * 10, 352, 100)
    if "throughput" in tests:
        res = [test_blast(rig, a.blast_secs, int(s)) for s in a.sizes.split(",")]
        print("\n== Throughput summary ==")
        for r in res:
            print("  " + fmt(r))


if __name__ == "__main__":
    main()
