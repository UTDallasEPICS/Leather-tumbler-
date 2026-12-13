"""Reach the tumbler controller over its USB cable instead of Wi-Fi.

Serves the controller's API on http://localhost:8765 (REST + /ws) and carries every request down the
USB serial line to the ESP32, which replays it against its own web server (firmware/src/net/SerialBridge.h).
Point the app's Server IP at "localhost", port 8765, Demo Mode off.

    backend/venv/bin/python tools/usb_bridge.py [--port /dev/ttyUSB0] [--http-port 8765]

Over Bluetooth instead (firmware built with DEFAULT_BLUETOOTH): pair once, then bind a serial port:
    bluetoothctl   ->  scan on / pair <addr> / trust <addr>   (the board shows up as "DAVA-Tumbler")
    backend/venv/bin/python tools/usb_bridge.py --bt 70:4B:CA:26:82:12 --sensors 70:4B:CA:26:EC:EE
(--sensors also relays the separate DAVA-Sensors board's temperature + pH into the app.)
Pair only; don't press "Connect" in the desktop Bluetooth settings. The bridge opens the link. After reflashing or erasing the board, "remove <addr>" and pair again.

Needs fastapi, uvicorn and pyserial (backend/venv has them). The ESP32's own log lines are printed
here too, prefixed "esp32 |".
"""

import argparse
import asyncio
import itertools
import json
import logging
import re
import socket
import threading
import time

import serial
from serial.tools import list_ports
import uvicorn
from fastapi import FastAPI, Request, WebSocket, WebSocketDisconnect
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import Response

log = logging.getLogger("usb-bridge")


class BtPort:
    """A Bluetooth serial (RFCOMM) link with the few pyserial calls Link uses. Needs no root and no
    rfcomm tool: pair the board once in bluetoothctl, then pass --bt <address>."""

    def __init__(self, addr: str, channel: int = 1):
        self.sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_STREAM, socket.BTPROTO_RFCOMM)
        self.sock.settimeout(15)
        self.sock.connect((addr, channel))
        self.sock.settimeout(0.2)

    def read(self, n: int) -> bytes:
        try:
            data = self.sock.recv(n)
        except socket.timeout:
            return b""
        if not data:
            raise OSError("bluetooth link closed")
        return data

    # The ESP32's BluetoothSerial RX queue holds only 512 bytes and silently drops the rest
    # ("RX Full! Discarding"), so a run save (~1 KB) arrived corrupted: 400 or no answer at all.
    # Pace writes in small chunks so the bridge task (polls every 5 ms) drains the queue between them.
    CHUNK = 256
    GAP_S = 0.02

    def write(self, data: bytes) -> int:
        for i in range(0, len(data), self.CHUNK):
            if i:
                time.sleep(self.GAP_S)
            self.sock.sendall(data[i : i + self.CHUNK])
        return len(data)

    def close(self) -> None:
        self.sock.close()


class Link:
    """One serial port, one line of JSON per message, replies matched by id."""

    def __init__(self, port: str | None, baud: int = 115200, bt: str | None = None):
        self.want, self.baud, self.bt = port, baud, bt
        self.ser: serial.Serial | None = None
        self._open()
        self.ids = itertools.count(1)
        self.waiting: dict[int, asyncio.Future] = {}
        self.clients: set[WebSocket] = set()
        self.write_lock = asyncio.Lock()
        self.loop: asyncio.AbstractEventLoop | None = None

    def _find(self) -> str | None:
        if self.want:
            return self.want
        # the board's USB-serial chip (CP210x / CH340 / native USB); its ttyUSB number changes on replug
        for p in list_ports.comports():
            if p.vid in (0x10C4, 0x1A86, 0x303A):
                return p.device
        return None

    def _open(self) -> bool:
        if self.bt:
            try:
                self.ser = BtPort(self.bt)
            except OSError as e:
                log.info("bluetooth %s not reachable (%s); retrying", self.bt, e)
                time.sleep(2)
                return False
            log.info("connected to controller over bluetooth %s", self.bt)
            return True
        dev = self._find()
        if not dev:
            return False
        s = serial.Serial()
        s.port, s.baudrate, s.timeout = dev, self.baud, 0.2
        # leave DTR/RTS released so opening the port doesn't reset the board
        s.dtr = False
        s.rts = False
        try:
            s.open()
        except serial.SerialException:
            return False
        self.ser = s
        log.info("connected to controller on %s", dev)
        return True

    def start(self, loop: asyncio.AbstractEventLoop) -> None:
        self.loop = loop
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self) -> None:
        buf = b""
        while True:
            if self.ser is None:
                if not self._open():
                    time.sleep(1)
                    continue
            ser = self.ser
            if ser is None:
                continue
            try:
                buf += ser.read(4096)
            except (serial.SerialException, OSError, AttributeError):
                log.warning("lost the link to the controller; waiting for it to come back")
                self._drop(ser)
                buf = b""
                continue
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode(errors="replace").strip()
                if not line:
                    continue
                if line.startswith('{"i":') or line.startswith('{"w":'):
                    try:
                        msg = json.loads(line)
                    except ValueError:
                        log.warning("garbled line from controller (%d bytes)", len(line))
                        continue
                    self.loop.call_soon_threadsafe(self._deliver, msg)
                else:
                    print(f"esp32 | {line}", flush=True)

    def _drop(self, ser) -> None:
        """Close a dead link so the reader opens a fresh one (a Bluetooth link that died while idle
        only shows up as a failed write, never as a read error)."""
        try:
            ser.close()
        except Exception:
            pass
        if self.ser is ser:
            self.ser = None

    def _deliver(self, msg: dict) -> None:
        if "w" in msg:
            for ws in list(self.clients):
                asyncio.ensure_future(self._send_ws(ws, msg["w"]))
            return
        fut = self.waiting.pop(msg.get("i"), None)
        if fut and not fut.done():
            fut.set_result(msg)

    async def _send_ws(self, ws: WebSocket, frame: str) -> None:
        try:
            await ws.send_text(frame)
        except Exception:
            self.clients.discard(ws)

    async def request(self, method: str, path: str, body: str, timeout: float = 15) -> tuple[int, str]:
        i = next(self.ids)
        fut = asyncio.get_running_loop().create_future()
        self.waiting[i] = fut
        line = json.dumps({"i": i, "m": method, "p": path, "b": body}, separators=(",", ":")) + "\n"
        ser = self.ser
        if ser is None:
            self.waiting.pop(i, None)
            return 503, '{"detail":"controller not connected (reconnecting)"}'
        try:
            async with self.write_lock:
                await asyncio.to_thread(ser.write, line.encode())
        except (serial.SerialException, OSError):
            self.waiting.pop(i, None)
            log.warning("write to the controller failed; reconnecting")
            self._drop(ser)
            return 503, '{"detail":"controller not connected (reconnecting)"}'
        try:
            msg = await asyncio.wait_for(fut, timeout)
        except asyncio.TimeoutError:
            self.waiting.pop(i, None)
            return 504, '{"detail":"controller did not answer over USB"}'
        return int(msg.get("s", 502)), msg.get("b", "")


class SensorFeed:
    """Reads the DAVA-Sensors board (DS18B20 + pH) over Bluetooth and pushes every reading to the
    tumbler controller (POST /api/sensors/push), which records it exactly like a probe wired to it:
    live in the app, in the history and in the current run. Reconnects on its own."""

    TEMP = re.compile(r"^Temperature\s*\|\s*(-?\d+(?:\.\d+)?)")
    PH = re.compile(r"^pH\s*\|\s*(-?\d+(?:\.\d+)?)\s")
    HALL = re.compile(r"^Hall\s*\|\s*(-?\d+(?:\.\d+)?) G .*?\s{2}(no magnet|MAGNET: [NS] pole)\s+\(([\d.]+) V\)")
    CSV = re.compile(r"^(-?\d+(?:\.\d+)?|nan),(-?\d+(?:\.\d+)?),")

    def __init__(self, link: Link, addr: str):
        self.link, self.addr = link, addr
        self.pushed, self.last_note = 0, 0.0
        self.last_temp: float | None = None  # last temperature written to the log
        self.last_hall: tuple[float, str] | None = None  # last Hall reading written to the log

    def start(self) -> None:
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self) -> None:
        while True:
            try:
                port = BtPort(self.addr)
            except OSError as e:
                log.info("sensors: DAVA-Sensors %s not reachable (%s); retrying", self.addr, e)
                time.sleep(3)
                continue
            log.info("sensors: connected to DAVA-Sensors %s", self.addr)
            try:
                self._read(port)
            except OSError:
                log.warning("sensors: lost DAVA-Sensors; reconnecting")
            finally:
                port.close()
            time.sleep(2)

    def _read(self, port: BtPort) -> None:
        buf, temp = b"", None
        while True:
            buf += port.read(1024)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode(errors="replace").strip()
                if m := self.TEMP.match(line):
                    temp = float(m.group(1))
                elif m := self.PH.match(line):
                    self._push(temp, float(m.group(1)))
                    temp = None
                elif line.startswith("pH") and "out of range" in line:
                    self._push(temp, None)
                    temp = None
                elif m := self.HALL.match(line):
                    self._note_hall(float(m.group(1)), m.group(2), float(m.group(3)))
                elif m := self.CSV.match(line):
                    t = None if m.group(1) == "nan" else float(m.group(1))
                    self._push(t, float(m.group(2)))

    def _note_hall(self, gauss: float, pole: str, volts: float) -> None:
        # the Hall reading isn't sent to the tumbler (the app has no field for it); it's only logged
        last = self.last_hall
        if last is None or abs(gauss - last[0]) >= 150 or pole != last[1]:
            log.info("sensors: hall %.0f G  %s  (%.3f V)", gauss, pole, volts)
            self.last_hall = (gauss, pole)

    def _push(self, temp: float | None, ph: float | None) -> None:
        if temp is not None and (self.last_temp is None or abs(temp - self.last_temp) >= 0.25):
            was = "" if self.last_temp is None else f" (was {self.last_temp:.2f})"
            log.info("sensors: temperature %.2f C%s", temp, was)
            self.last_temp = temp
        q = "&".join(f"{k}={v}" for k, v in (("temp", temp), ("ph", ph)) if v is not None)
        if not q or self.link.loop is None:
            return
        fut = asyncio.run_coroutine_threadsafe(self.link.request("POST", "/api/sensors/push?" + q, ""), self.link.loop)
        try:
            status, text = fut.result(timeout=20)
        except Exception as e:
            status, text = 0, str(e)
        self.pushed += 1
        now = time.time()
        if status != 200 or self.pushed == 1 or now - self.last_note > 60:
            self.last_note = now
            log.info("sensors: temp=%s ph=%s -> tumbler %s%s", temp, ph, status, "" if status == 200 else " " + text[:120])


def make_app(link: Link, sensors: str | None = None) -> FastAPI:
    app = FastAPI()
    app.add_middleware(CORSMiddleware, allow_origins=["*"], allow_methods=["*"], allow_headers=["*"])

    @app.on_event("startup")
    async def startup() -> None:
        link.start(asyncio.get_running_loop())
        if sensors:
            SensorFeed(link, sensors).start()

    @app.api_route("/api/{rest:path}", methods=["GET", "POST", "PUT", "DELETE"])
    async def forward(rest: str, request: Request) -> Response:
        path = "/api/" + rest + (f"?{request.url.query}" if request.url.query else "")
        body = (await request.body()).decode()
        status, text = await link.request(request.method, path, body)
        if request.method != "GET" or not rest.startswith(("readings", "system/state", "system/info", "runs")):
            log.info("%s %s -> %d %s", request.method, path, status, text[:160])
        return Response(content=text, status_code=status, media_type="application/json")

    @app.websocket("/ws")
    async def ws(socket: WebSocket) -> None:
        await socket.accept()
        # like the controller's own /ws: current state first, then live frames
        status, text = await link.request("GET", "/api/system/state", "")
        if status == 200:
            await socket.send_text(json.dumps({"type": "system_state", **json.loads(text)}))
        link.clients.add(socket)
        try:
            while True:
                await socket.receive_text()
        except WebSocketDisconnect:
            pass
        finally:
            link.clients.discard(socket)

    return app


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default=None, help="ESP32 serial port (default: find it)")
    ap.add_argument("--bt", default=None, metavar="ADDR", help="use Bluetooth instead, e.g. 70:4B:CA:26:82:12")
    ap.add_argument("--sensors", default=None, metavar="ADDR",
                    help="also relay the DAVA-Sensors board's readings, e.g. 70:4B:CA:26:EC:EE")
    ap.add_argument("--http-port", type=int, default=8765)
    args = ap.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(message)s", datefmt="%H:%M:%S")
    link = Link(args.port, bt=args.bt)
    log.info("serving http://localhost:%d", args.http_port)
    uvicorn.run(make_app(link, args.sensors), host="127.0.0.1", port=args.http_port, log_level="warning")


if __name__ == "__main__":
    main()
