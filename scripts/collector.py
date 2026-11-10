"""MeshCore Companion data logger for the LoRa sensor network.

Connects to the gateway over USB or Wi-Fi TCP, reads messages through the binary
Companion protocol, writes every frame to CSV and reports Packet Delivery Ratio.

Channel frame format:  <name>: <type>#<seq> <key>=<value> ...

Usage:
    python scripts/collector.py --port COM7
    python scripts/collector.py --host 192.168.137.43 --duration 3600 --output test1.csv
"""

import argparse
import csv
import os
import re
import socket
import sys
import time
from collections import Counter
from datetime import datetime

try:
    import serial
except ImportError:
    serial = None

CMD_APP_START = 0x01
CMD_SYNC_NEXT_MESSAGE = 0x0A
CMD_DEVICE_QUERY = 0x16
PROTOCOL_VERSION = 0x03

RESP_NO_MORE_MESSAGES = 0x0A
RESP_CONTACT_MSG_V3 = 0x10
RESP_CHANNEL_MSG_V3 = 0x11
PUSH_MSG_WAITING = 0x83

PATH_DIRECT = 0xFF
MAX_FRAME_LEN = 300
POLL_INTERVAL_S = 2.0
OUT_OF_ORDER_WINDOW = 64  # a larger backward jump in seq means the node rebooted
CLOCK_BACK_TOLERANCE_S = 10  # the node RTC only moves back after a reboot

FRAME_RE = re.compile(r"^(?P<node>[^:]+): (?P<type>D|ALARM|OK|HB|BOOT)#(?P<seq>\d+)(?P<fields>(?: \S+=\S+)*)\s*$")
KNOWN_KEYS = ["T", "H", "P", "D", "L", "TH", "V", "E", "TEST", "RST"]
CSV_COLUMNS = ["pc_time", "node", "type", "seq", "session", "hops", "path_hash_size", "snr_db",
              "sender_ts", *KNOWN_KEYS, "duplicate", "gap", "raw"]


def build_frame(payload: bytes) -> bytes:
    return b"<" + len(payload).to_bytes(2, "little") + payload


def parse_frame_text(text: str):
    """Returns the parsed frame, or None for text that is not a sensor frame."""
    match = FRAME_RE.match(text)
    if not match:
        return None
    fields = dict(item.split("=", 1) for item in match.group("fields").split())
    return {"node": match.group("node"), "type": match.group("type"),
            "seq": int(match.group("seq")), "fields": fields}


def decode_path(path_len: int):
    """Returns (hops, hash size); hops is None for a packet sent on a direct route."""
    if path_len == PATH_DIRECT:
        return None, None
    return path_len & 63, (path_len >> 6) + 1


def signed_snr(raw: int) -> float:
    return (raw - 256 if raw > 127 else raw) / 4.0


class FrameReader:
    """Reassembles '>' + 2-byte LE length + payload frames from a byte stream."""

    def __init__(self):
        self.buffer = bytearray()

    def feed(self, data: bytes):
        self.buffer.extend(data)
        frames = []
        while True:
            start = self.buffer.find(b">")
            if start < 0:
                self.buffer.clear()
                return frames
            del self.buffer[:start]
            if len(self.buffer) < 3:
                return frames
            length = int.from_bytes(self.buffer[1:3], "little")
            if length == 0 or length > MAX_FRAME_LEN:  # stray '>' in debug text
                del self.buffer[0]
                continue
            if len(self.buffer) < 3 + length:
                return frames
            frames.append(bytes(self.buffer[3:3 + length]))
            del self.buffer[:3 + length]


class NodeStats:
    """Tracks delivery per boot session, since seq restarts after a reboot."""

    def __init__(self):
        self.sessions = []
        self.hops = Counter()
        self.snr_values = []

    def _new_session(self, seq, sender_ts):
        self.sessions.append({"first": seq, "last": seq, "last_ts": sender_ts, "seen": {}})

    @staticmethod
    def _is_reboot(session, frame_type, seq, sender_ts):
        if frame_type == "BOOT":
            return True
        if seq in session["seen"] and session["seen"][seq] != sender_ts:  # seq reused with another timestamp
            return True
        return seq < session["last"] - OUT_OF_ORDER_WINDOW or sender_ts < session["last_ts"] - CLOCK_BACK_TOLERANCE_S

    def update(self, frame_type, seq, hops, snr, sender_ts):
        """Returns (session number, is duplicate, frames missing before this one)."""
        current = self.sessions[-1] if self.sessions else None
        if current is None or self._is_reboot(current, frame_type, seq, sender_ts):
            self._new_session(seq, sender_ts)
            current = self.sessions[-1]

        duplicate = seq in current["seen"]
        gap = 0
        if not duplicate:
            current["seen"][seq] = sender_ts
            gap = max(0, seq - current["last"] - 1)
            current["first"] = min(current["first"], seq)
            current["last"] = max(current["last"], seq)
            current["last_ts"] = max(current["last_ts"], sender_ts)
            self.hops["direct" if hops is None else hops] += 1
            self.snr_values.append(snr)
        return len(self.sessions), duplicate, gap

    def totals(self):
        received = sum(len(s["seen"]) for s in self.sessions)
        expected = sum(s["last"] - s["first"] + 1 for s in self.sessions)
        return received, expected


class Logger:
    def __init__(self, path):
        self.stats = {}
        is_new = not os.path.exists(path)
        self.file = open(path, "a", newline="", encoding="utf-8")
        self.writer = csv.DictWriter(self.file, fieldnames=CSV_COLUMNS)
        if is_new:
            self.writer.writeheader()
            self.file.flush()

    def _write(self, row):
        row["pc_time"] = datetime.now().isoformat(timespec="milliseconds")
        self.writer.writerow(row)
        self.file.flush()

    def on_channel_message(self, frame: bytes):
        path_len, sender_ts = frame[5], int.from_bytes(frame[7:11], "little")
        text = frame[11:].decode("utf-8", errors="replace").rstrip("\x00")
        snr = signed_snr(frame[1])
        hops, hash_size = decode_path(path_len)
        row = {"hops": "direct" if hops is None else hops, "path_hash_size": hash_size,
               "snr_db": snr, "sender_ts": sender_ts, "raw": text}

        parsed = parse_frame_text(text)
        if parsed is None:
            print(f"  [MSG] {text}")
            self._write({**row, "type": "TEXT"})
            return

        node_stats = self.stats.setdefault(parsed["node"], NodeStats())
        session, duplicate, gap = node_stats.update(parsed["type"], parsed["seq"], hops, snr, sender_ts)
        known = {key: value for key, value in parsed["fields"].items() if key in KNOWN_KEYS}
        self._write({**row, **known, "node": parsed["node"], "type": parsed["type"], "seq": parsed["seq"],
                     "session": session, "duplicate": int(duplicate), "gap": gap})

        tag = "DUP" if duplicate else ("GAP" if gap else "OK ")
        print(f"[{tag}] {parsed['node']} {parsed['type']}#{parsed['seq']} hops={row['hops']} snr={snr:.2f} {parsed['fields']}")

    def on_direct_message(self, frame: bytes):
        """Direct alerts reach the gateway identity that logged in to the sensor."""
        hops, hash_size = decode_path(frame[10])
        offset = 20 if frame[11] == 2 else 16  # signed messages carry a 4-byte sender prefix
        text = frame[offset:].decode("utf-8", errors="replace").rstrip("\x00")
        print(f"  [DM ] {text}")
        self._write({"type": "DM", "hops": "direct" if hops is None else hops, "path_hash_size": hash_size,
                     "snr_db": signed_snr(frame[1]), "sender_ts": int.from_bytes(frame[12:16], "little"), "raw": text})

    def print_summary(self):
        print("\nNode      Boots  Received  Expected  Lost    PDR      Mean SNR  Hops")
        for node, stats in sorted(self.stats.items()):
            received, expected = stats.totals()
            pdr = 100.0 * received / expected if expected else 0.0
            snr = sum(stats.snr_values) / len(stats.snr_values) if stats.snr_values else 0.0
            print(f"{node:<9} {len(stats.sessions):>5}  {received:>8}  {expected:>8}  {expected - received:>4}  "
                  f"{pdr:6.2f}%  {snr:8.2f}  {dict(stats.hops)}")
        print("Frames lost after the last received one in a session are not counted.")

    def close(self):
        self.file.close()


class Link:
    def __init__(self, args):
        self.sock = self.ser = None
        if args.host:
            self.sock = socket.create_connection((args.host, args.tcp_port), timeout=5.0)
            self.sock.settimeout(0.2)
        else:
            if serial is None:
                raise SystemExit("pyserial is not installed")
            self.ser = serial.Serial(args.port, args.baud, timeout=0.2)

    def send(self, data: bytes):
        (self.sock.sendall if self.sock else self.ser.write)(data)

    def recv(self) -> bytes:
        if self.ser:
            return self.ser.read(self.ser.in_waiting or 1)
        try:
            data = self.sock.recv(512)
        except socket.timeout:
            return b""
        if not data:
            raise ConnectionError("gateway closed the connection")
        return data

    def close(self):
        (self.sock or self.ser).close()


def run_session(args, logger, deadline):
    link = Link(args)
    reader = FrameReader()
    sync = build_frame(bytes([CMD_SYNC_NEXT_MESSAGE]))
    try:
        link.send(build_frame(bytes([CMD_DEVICE_QUERY, PROTOCOL_VERSION])))
        time.sleep(0.05)
        link.send(build_frame(bytes([CMD_APP_START]) + bytes(7) + b"collector"))
        time.sleep(0.05)
        link.send(sync)
        last_poll = time.monotonic()

        while deadline is None or time.monotonic() < deadline:
            for frame in reader.feed(link.recv()):
                code = frame[0]
                if code == PUSH_MSG_WAITING:
                    link.send(sync)
                elif code == RESP_CHANNEL_MSG_V3:
                    logger.on_channel_message(frame)
                    link.send(sync)
                elif code == RESP_CONTACT_MSG_V3:
                    logger.on_direct_message(frame)
                    link.send(sync)
            if time.monotonic() - last_poll >= POLL_INTERVAL_S:
                link.send(sync)
                last_poll = time.monotonic()
    finally:
        link.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--port", help="gateway serial port, e.g. COM7")
    target.add_argument("--host", help="gateway IP address (Wi-Fi TCP)")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--tcp-port", type=int, default=5000)
    parser.add_argument("--duration", type=float, help="stop after this many seconds")
    parser.add_argument("--output", default=f"telemetry_{datetime.now():%Y%m%d_%H%M%S}.csv")
    args = parser.parse_args()

    sys.stdout.reconfigure(errors="replace")  # a character outside the console code page must not stop logging
    logger = Logger(args.output)
    deadline = time.monotonic() + args.duration if args.duration else None
    print(f"Logging to {os.path.abspath(args.output)}. Press Ctrl+C to stop.")
    try:
        while deadline is None or time.monotonic() < deadline:
            try:
                run_session(args, logger, deadline)
            except (OSError, ConnectionError) as error:
                print(f"Connection lost: {error}. Retrying in 3 s.")
                time.sleep(3)
    except KeyboardInterrupt:
        pass
    finally:
        logger.print_summary()
        logger.close()


if __name__ == "__main__":
    main()
