#!/usr/bin/env python3
"""Interactive websocket client: watch server traffic, send bot commands, and
log everything to logs/.

Usage: webserver_client.py [--bot 1|2] [--all] [ws://host:port/ws]
Commands: STATE[,VALUE] (e.g. 7,1 start route, 0 stop), r = reconnect, q = quit

Every message in and out goes to logs/ws_<time>.log. Bot telemetry is also
parsed into logs/telemetry_<time>.csv (one row per packet: colors, raw RGB,
collision, FSM state, encoders, wheel commands, battery).

The console only shows telemetry when the bot's state or a detected color
changes, so the prompt stays usable. --all prints every packet.
"""
import argparse
import asyncio
import csv
import json
import datetime
import pathlib
import re
import sys
import threading

import websockets
from websockets.exceptions import WebSocketException

# Must match CLIENT_ID in include/bot_config.h for each BOT_ID.
BOT_IDS = {1: "MAGICSMOKE67", 2: "MSMOKETEST01"}
DEFAULT_BOT = 2
# Set from --bot in __main__: commands go to that bot, and this client logs in
# as the other bot's ID so it doesn't kick the bot off the server.
CMD_PREFIX = BOT_IDS[DEFAULT_BOT]
AUTH_ID = BOT_IDS[3 - DEFAULT_BOT]
DEFAULT_URL = "ws://10.5.9.24:80/ws"
# DEFAULT_URL = "ws://10.0.0.95:80/ws"
NUM_STATES = 12  # 0-6 manual, 7 start route, 8-11 joint-demo signals

CONNECT_TIMEOUT = 2
# Keepalive pings off: the course server doesn't answer websocket pings, so
# with pings on, every connection was dropped after exactly 20 or 40 s.
# A dead link is caught by IDLE_TIMEOUT instead.
PING_INTERVAL = None
PING_TIMEOUT = None
CLOSE_TIMEOUT = 0.2
AUTH_TIMEOUT = 2.0
# Aggressive: the bot sends telemetry every ~100 ms, so 0.5 s of silence means
# the link (or the bot's connection) has stalled -> reconnect right away.
# Note: with no bot online this reconnects every ~0.5 s.
IDLE_TIMEOUT = 0.5
RETRY_DELAY = 0


LOG_DIR = pathlib.Path(__file__).resolve().parent.parent / "logs"

# "<ID> color: boot=.. seq=.. t_ms=.. L=r,g,b (Color) R=r,g,b (Color),
#  Collision: N [key=value ...]"
TELEMETRY_RE = re.compile(
    r"(?P<bot>\S+) color: boot=(?P<boot>\w+) seq=(?P<seq>\d+) "
    r"t_ms=(?P<t_ms>\d+) "
    r"L=(?P<L_r>-?\d+),(?P<L_g>-?\d+),(?P<L_b>-?\d+) \((?P<L_color>\w+)\) "
    r"R=(?P<R_r>-?\d+),(?P<R_g>-?\d+),(?P<R_b>-?\d+) \((?P<R_color>\w+)\), "
    r"Collision: (?P<collision>-?\d+)(?P<rest>.*)")
EXTRA_FIELDS = ["st", "solo", "wall", "lm", "tr", "encL", "encR",
                "cmdL", "cmdR", "bat",
                # collision sensor: LED-off (ambient) ADC, LED-on ADC,
                # learned resting level of "collision", saturated flag
                "cbg", "cil", "cbase", "csat",
                # bot link health: websocket drops since boot, Wi-Fi dBm
                "wsd", "rssi"]
CSV_FIELDS = (["host_time", "bot", "boot", "seq", "t_ms",
               "L_r", "L_g", "L_b", "L_color",
               "R_r", "R_g", "R_b", "R_color", "collision"] + EXTRA_FIELDS)


def parse_telemetry(text):
    m = TELEMETRY_RE.fullmatch(text.strip())
    if not m:
        return None
    row = m.groupdict()
    rest = row.pop("rest")
    for key, value in re.findall(r"(\w+)=(\S+)", rest):
        row[key] = value
    return row


class Logger:
    def __init__(self, show_all=False):
        LOG_DIR.mkdir(exist_ok=True)
        stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
        self.raw_path = LOG_DIR / f"ws_{stamp}.log"
        self.csv_path = LOG_DIR / f"telemetry_{stamp}.csv"
        self.raw = open(self.raw_path, "a", buffering=1)
        self.csv_file = open(self.csv_path, "a", newline="", buffering=1)
        self.csv = csv.DictWriter(self.csv_file, CSV_FIELDS,
                                  extrasaction="ignore")
        self.csv.writeheader()
        self.show_all = show_all
        self.last_key = {}

    @staticmethod
    def now():
        return datetime.datetime.now().isoformat(timespec="milliseconds")

    def event(self, direction, text):
        """Log one message. Returns the line to print, or None to stay quiet."""
        ts = self.now()
        self.raw.write(f"{ts} {direction} {text}\n")
        if direction != "<-":
            return f"{direction} {text}"

        echo = text
        if text.startswith("{"):
            try:
                echo = json.loads(text).get("echo", text)
            except ValueError:
                pass
        row = parse_telemetry(echo) if isinstance(echo, str) else None
        if row is None:
            return f"<- {text}"

        row["host_time"] = ts
        self.csv.writerow(row)
        summary = (f"[{row['bot']}] {row.get('st', '?')} "
                   f"L={row['L_color']}({row['L_r']},{row['L_g']},{row['L_b']}) "
                   f"R={row['R_color']}({row['R_r']},{row['R_g']},{row['R_b']}) "
                   f"col={row['collision']}/base={row.get('cbase', '?')}"
                   f"/amb={row.get('cbg', '?')}/on={row.get('cil', '?')}"
                   f" wifi={row.get('rssi', '?')}dBm"
                   f"/drops={row.get('wsd', '?')} cmd={row.get('cmdL', '?')},"
                   f"{row.get('cmdR', '?')} lm={row.get('lm', '?')}")
        key = (row.get("st"), row["L_color"], row["R_color"])
        changed = self.last_key.get(row["bot"]) != key
        self.last_key[row["bot"]] = key
        return summary if (self.show_all or changed) else None

    def close(self):
        self.raw.close()
        self.csv_file.close()


LOG = None


def show(line):
    if line is not None:
        print(f"\r{line}\n> ", end="", flush=True)


class Reconnect(Exception):
    pass


class AuthError(Reconnect):
    pass


def build_command(line: str):
    parts = [p.strip() for p in line.split(",")]
    if len(parts) not in (1, 2):
        return None
    try:
        state = int(parts[0])
    except ValueError:
        return None
    if not 0 <= state < NUM_STATES:
        return None
    if len(parts) == 1 or parts[1].upper() == "X":
        arg = "0"
    else:
        try:
            arg = str(int(parts[1]))
        except ValueError:
            return None
    return f"{CMD_PREFIX} set: STATE={state},{arg}"


async def send(ws, msg):
    await ws.send(msg)
    LOG.event("->", msg)


async def authenticate(ws, timeout: float = AUTH_TIMEOUT):
    await ws.send(AUTH_ID)
    loop = asyncio.get_running_loop()
    deadline = loop.time() + timeout
    while True:
        remaining = deadline - loop.time()
        if remaining <= 0:
            raise AuthError("no auth reply from server")
        msg = await asyncio.wait_for(ws.recv(), remaining)
        LOG.event("<-", msg)
        print(f"<- {msg}")
        if '"error"' in msg:
            raise AuthError(msg)
        if '"authenticated"' in msg and '"ok"' in msg:
            return


async def receiver(ws):
    while True:
        msg = await asyncio.wait_for(ws.recv(), IDLE_TIMEOUT)
        show(LOG.event("<-", msg))


async def sender(ws, commands):
    while True:
        cmd = await commands.get()
        await send(ws, cmd)
        print(f"-> {cmd}", flush=True)


class Client:
    def __init__(self):
        self.quit = asyncio.Event()
        self.reset = asyncio.Event()
        self.commands = None

    def handle_input(self, line):
        # Runs in the asyncio event loop, not the keyboard thread.
        if self.quit.is_set():
            return
        if not line or line.strip().lower() in ("q", "quit"):
            self.quit.set()
            return
        line = line.strip()
        if line.lower() in ("r", "reset", "reconnect"):
            if self.commands is not None:
                self.reset.set()
                print("Manual reconnect requested.")
            else:
                print("Already connecting/reconnecting.")
        elif line:
            cmd = build_command(line)
            if cmd is None:
                print(f"Format: STATE[,VALUE], state 0-{NUM_STATES - 1}")
            elif self.commands is None or self.reset.is_set():
                print("Disconnected/reconnecting; command not sent.")
            elif self.commands.full():
                print("Command queue full; command not sent.")
            else:
                self.commands.put_nowait(cmd)
        print("> ", end="", flush=True)

    def keyboard(self, loop):
        # Exactly one stdin reader for the entire lifetime of the process.
        while True:
            try:
                line = sys.stdin.readline()
            except (OSError, ValueError):
                line = ""
            try:
                loop.call_soon_threadsafe(self.handle_input, line)
            except RuntimeError:  # Event loop has already shut down.
                return
            if not line or line.strip().lower() in ("q", "quit"):
                return

    async def session(self, ws):
        await authenticate(ws)
        self.reset.clear()
        commands = asyncio.Queue(maxsize=32)
        self.commands = commands
        print(f"Authenticated as {AUTH_ID}. r = reconnect, q = quit")
        print("> ", end="", flush=True)
        tasks = [asyncio.create_task(receiver(ws)),
                 asyncio.create_task(sender(ws, commands)),
                 asyncio.create_task(self.reset.wait())]
        try:
            done, _ = await asyncio.wait(
                tasks, return_when=asyncio.FIRST_COMPLETED)
            for task in done:
                task.result()  # Propagate connection errors and timeouts.
            raise Reconnect("manual reset or session ended")
        finally:
            # Never replay pending commands on the next connection.
            self.commands = None
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)

    async def connection_loop(self, url):
        while True:
            try:
                print(f"Connecting to {url} ...", flush=True)
                LOG.event("!!", f"connecting to {url}")
                async with websockets.connect(
                    url,
                    open_timeout=CONNECT_TIMEOUT,
                    ping_interval=PING_INTERVAL,
                    ping_timeout=PING_TIMEOUT,
                    close_timeout=CLOSE_TIMEOUT,
                ) as ws:
                    await self.session(ws)
            except (OSError, asyncio.TimeoutError, WebSocketException,
                    Reconnect) as exc:
                reason = str(exc) or type(exc).__name__
                LOG.event("!!", f"connection reset: {reason}")
                print(f"\nConnection reset ({reason}); reconnecting",
                      flush=True)
                await asyncio.sleep(RETRY_DELAY)


async def main(url, show_all):
    global LOG
    LOG = Logger(show_all)
    print(f"Commanding {CMD_PREFIX}, logged in as {AUTH_ID}")
    print(f"Logging to {LOG.raw_path}\n       and {LOG.csv_path}")
    client = Client()
    loop = asyncio.get_running_loop()
    threading.Thread(target=client.keyboard, args=(loop,), daemon=True).start()
    tasks = [asyncio.create_task(client.connection_loop(url)),
             asyncio.create_task(client.quit.wait())]
    try:
        done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        for task in done:
            task.result()
    finally:
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)
        LOG.close()
        print(f"\nStopped. Logs: {LOG.raw_path.name}, {LOG.csv_path.name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("url", nargs="?", default=DEFAULT_URL)
    parser.add_argument("--bot", type=int, choices=(1, 2), default=DEFAULT_BOT,
                        help=f"which bot to command (default {DEFAULT_BOT})")
    parser.add_argument("--all", action="store_true",
                        help="print every telemetry packet, not just changes")
    args = parser.parse_args()
    CMD_PREFIX = BOT_IDS[args.bot]
    AUTH_ID = BOT_IDS[3 - args.bot]
    try:
        asyncio.run(main(args.url, args.all))
    except KeyboardInterrupt:
        pass
