#!/usr/bin/env python3
"""Read-only websocket monitor that streams prefixed messages to a web page.

usage: ws_monitor.py [WS_URL] [--port N] [--auth]
then open http://localhost:8000 in a browser.
"""

import asyncio
import collections
import json
import sys
import time

import websockets

AUTH_ID = "MSMOKETEST01"
# AUTH_ID     = "MAGICSMOKE67"
PREFIXES = ("MAGICSMOKE67", "MSMOKETEST01")
DEFAULT_URL = "ws://10.5.9.24:80/ws"
# DEFAULT_URL = "ws://10.0.0.95:80/ws"
HTTP_HOST = "0.0.0.0"
HTTP_PORT = 8000
HISTORY = 500  # messages replayed to a newly opened page
USE_AUTH = False  # set True (or pass --auth) if the car only talks to authed clients

history = collections.deque(maxlen=HISTORY)
clients: set[asyncio.Queue] = set()


def publish(kind: str, text: str, tag: str = ""):
    event = {"t": time.time(), "kind": kind, "tag": tag, "text": text}
    if kind == "msg":
        history.append(event)
    for q in list(clients):
        try:
            q.put_nowait(event)
        except asyncio.QueueFull:
            pass  # slow browser tab; drop rather than block


def match_prefix(msg: str):
    for p in PREFIXES:
        if msg.startswith(p):
            return p, msg[len(p) :].lstrip(" :")
    return None, None


# ---------------------------------------------------------------- websocket


class AuthError(Exception):
    pass


async def authenticate(ws, timeout: float = 5.0):
    await ws.send(AUTH_ID)
    loop = asyncio.get_running_loop()
    deadline = loop.time() + timeout
    while True:
        remaining = deadline - loop.time()
        if remaining <= 0:
            raise AuthError("no auth reply from server")
        msg = await asyncio.wait_for(ws.recv(), remaining)
        print(f"<- {msg}")
        if '"error"' in msg:
            raise AuthError(msg)
        if '"authenticated"' in msg and '"ok"' in msg:
            return


async def ws_loop(url: str):
    while True:
        try:
            print(f"Connecting to {url} ...")
            publish("status", f"connecting to {url}")
            async with websockets.connect(url, ping_interval=20) as ws:
                if USE_AUTH:
                    await authenticate(ws)
                    print(f"Authenticated as {AUTH_ID}")
                    publish("status", f"connected, authenticated as {AUTH_ID}")
                else:
                    print("Connected (no auth)")
                    publish("status", "connected (listening, no auth)")
                async for msg in ws:
                    if isinstance(msg, bytes):
                        msg = msg.decode(errors="replace")
                    tag, body = match_prefix(msg)
                    if tag is None:
                        continue  # ignore anything without a known prefix
                    print(f"<- {msg}")
                    publish("msg", body, tag)
        except AuthError as e:
            print(f"Authentication failed: {e}")
            publish("status", f"authentication failed: {e}")
            return
        except (OSError, asyncio.TimeoutError, websockets.ConnectionClosed) as e:
            print(f"Connection lost ({e}); retrying in 2 s")
            publish("status", f"disconnected ({e}); retrying in 2 s")
            await asyncio.sleep(2)


# --------------------------------------------------------------- http + SSE

PAGE = r"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MagicSmoke monitor</title>
<style>
  :root { color-scheme: dark; --bg:#111418; --panel:#1a1f26; --fg:#d8dee9; --dim:#7b8594;
          --a:#e5a54b; --b:#6cb6ff; --ok:#57c785; --bad:#e06c75; }
  * { box-sizing: border-box; }
  body { margin:0; background:var(--bg); color:var(--fg);
         font:14px/1.45 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;
         display:flex; flex-direction:column; height:100vh; }
  header { display:flex; gap:12px; align-items:center; flex-wrap:wrap;
           padding:10px 14px; background:var(--panel); border-bottom:1px solid #2a313b; }
  h1 { font-size:15px; margin:0 8px 0 0; }
  #status { color:var(--dim); flex:1; min-width:200px; }
  #status.ok { color:var(--ok); } #status.bad { color:var(--bad); }
  label { color:var(--dim); cursor:pointer; user-select:none; }
  input[type=text] { background:var(--bg); color:var(--fg); border:1px solid #2a313b;
                     border-radius:4px; padding:4px 8px; font:inherit; width:180px; }
  button { background:#2a313b; color:var(--fg); border:0; border-radius:4px;
           padding:5px 10px; font:inherit; cursor:pointer; }
  button:hover { background:#36404c; }
  #log { flex:1; overflow-y:auto; padding:6px 0; }
  .row { display:grid; grid-template-columns:100px 120px 1fr; gap:10px; padding:1px 14px; }
  .row:hover { background:#1d232b; }
  .ts { color:var(--dim); }
  .tag-MAGICSMOKE67 { color:var(--a); } .tag-MSMOKETEST01 { color:var(--b); }
  .text { white-space:pre-wrap; word-break:break-word; }
  .sys { color:var(--dim); font-style:italic; }
  footer { padding:4px 14px; color:var(--dim); background:var(--panel); border-top:1px solid #2a313b; }
</style></head>
<body>
<header>
  <h1>MagicSmoke monitor</h1>
  <span id="status">connecting…</span>
  <label><input type="checkbox" class="pf" value="MAGICSMOKE67" checked> MAGICSMOKE67</label>
  <label><input type="checkbox" class="pf" value="MSMOKETEST01" checked> MSMOKETEST01</label>
  <input type="text" id="search" placeholder="filter text…">
  <label><input type="checkbox" id="auto" checked> autoscroll</label>
  <button id="pause">Pause</button>
  <button id="clear">Clear</button>
</header>
<div id="log"></div>
<footer><span id="count">0</span> messages</footer>
<script>
const log = document.getElementById('log'), statusEl = document.getElementById('status');
const search = document.getElementById('search'), auto = document.getElementById('auto');
const pauseBtn = document.getElementById('pause'), countEl = document.getElementById('count');
const MAX_ROWS = 5000;
let paused = false, buffered = [], count = 0;

const fmt = t => { const d = new Date(t * 1000);
  return d.toLocaleTimeString([], {hour12:false}) + '.' + String(d.getMilliseconds()).padStart(3,'0'); };

function visible(row) {
  const on = [...document.querySelectorAll('.pf:checked')].map(c => c.value);
  if (row.dataset.tag && !on.includes(row.dataset.tag)) return false;
  const q = search.value.toLowerCase();
  return !q || row.textContent.toLowerCase().includes(q);
}
function applyFilters() { for (const r of log.children) r.hidden = !visible(r); }

function addRow(ev) {
  const row = document.createElement('div');
  row.className = 'row';
  const ts = document.createElement('span'); ts.className = 'ts'; ts.textContent = fmt(ev.t);
  const tag = document.createElement('span'); const text = document.createElement('span');
  text.className = 'text';
  if (ev.kind === 'msg') {
    row.dataset.tag = ev.tag; tag.className = 'tag-' + ev.tag; tag.textContent = ev.tag;
    text.textContent = ev.text; countEl.textContent = ++count;
  } else {
    tag.className = 'sys'; tag.textContent = '[status]';
    text.className += ' sys'; text.textContent = ev.text;
  }
  row.append(ts, tag, text);
  row.hidden = !visible(row);
  log.append(row);
  while (log.children.length > MAX_ROWS) log.firstChild.remove();
  if (auto.checked) log.scrollTop = log.scrollHeight;
}

function handle(ev) {
  if (ev.kind === 'status') {
    statusEl.textContent = ev.text;
    statusEl.className = /(fail|disconnected)/.test(ev.text) ? 'bad'
                       : /^connected/.test(ev.text) ? 'ok' : '';
  }
  if (paused) buffered.push(ev); else addRow(ev);
}

pauseBtn.onclick = () => {
  paused = !paused; pauseBtn.textContent = paused ? 'Resume (' + buffered.length + ')' : 'Pause';
  if (!paused) { buffered.forEach(addRow); buffered = []; }
};
setInterval(() => { if (paused) pauseBtn.textContent = 'Resume (' + buffered.length + ')'; }, 500);
document.getElementById('clear').onclick = () => { log.replaceChildren(); count = 0; countEl.textContent = 0; };
search.oninput = applyFilters;
document.querySelectorAll('.pf').forEach(c => c.onchange = applyFilters);

const es = new EventSource('/events');
es.onmessage = e => handle(JSON.parse(e.data));
es.onerror = () => { statusEl.textContent = 'lost connection to monitor script'; statusEl.className = 'bad'; };
</script>
</body></html>
"""

last_status = {"text": "starting"}


async def handle_http(reader, writer):
    try:
        request = await asyncio.wait_for(reader.readline(), 10)
        while (await reader.readline()) not in (b"\r\n", b"\n", b""):
            pass  # discard headers
        parts = request.decode(errors="replace").split()
        path = parts[1] if len(parts) >= 2 else "/"

        if path == "/events":
            writer.write(
                b"HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                b"Cache-Control: no-cache\r\nConnection: keep-alive\r\n\r\n"
            )
            q: asyncio.Queue = asyncio.Queue(maxsize=1000)
            for ev in history:
                q.put_nowait(ev)
            q.put_nowait(
                {
                    "t": time.time(),
                    "kind": "status",
                    "tag": "",
                    "text": last_status["text"],
                }
            )
            clients.add(q)
            try:
                while True:
                    try:
                        ev = await asyncio.wait_for(q.get(), 15)
                        writer.write(f"data: {json.dumps(ev)}\n\n".encode())
                    except asyncio.TimeoutError:
                        writer.write(b": keepalive\n\n")
                    await writer.drain()
            finally:
                clients.discard(q)
        elif path in ("/", "/index.html"):
            body = PAGE.encode()
            writer.write(
                b"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                + f"Content-Length: {len(body)}\r\n".encode()
                + b"Connection: close\r\n\r\n"
                + body
            )
            await writer.drain()
        else:
            writer.write(
                b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"
            )
            await writer.drain()
    except (ConnectionError, asyncio.TimeoutError, asyncio.IncompleteReadError):
        pass
    finally:
        writer.close()


async def main(url: str, port: int):
    global publish
    raw_publish = publish

    def tracking_publish(kind, text, tag=""):
        if kind == "status":
            last_status["text"] = text
        raw_publish(kind, text, tag)

    publish = tracking_publish

    server = await asyncio.start_server(handle_http, HTTP_HOST, port)
    print(f"Monitor page: http://localhost:{port}")
    async with server:
        await ws_loop(url)
        # auth failed: keep serving so the page shows why
        await server.serve_forever()


if __name__ == "__main__":
    args = sys.argv[1:]
    port = HTTP_PORT
    if "--auth" in args:
        USE_AUTH = True
        args.remove("--auth")
    if "--port" in args:
        i = args.index("--port")
        port = int(args[i + 1])
        del args[i : i + 2]
    if len(args) > 1:
        print(__doc__)
        sys.exit(1)
    url = args[0] if args else DEFAULT_URL
    try:
        asyncio.run(main(url, port))
    except KeyboardInterrupt:
        pass
