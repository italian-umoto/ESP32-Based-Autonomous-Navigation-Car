import asyncio
import json
import sys
import websockets

PORT = (
    8080  # port 80 needs sudo on Linux/macOS; change SERVER_PORT in firmware to match
)
SHORT = {"1": "MAGICSMOKE67", "2": "MSMOKETEST01"}
BOT_IDS = set(SHORT.values())
clients = {}  # bot id -> websocket


def wrap(text):
    return json.dumps({"from": "server", "echo": text})


async def handler(ws):
    client_id = None
    await ws.send(
        json.dumps(
            {"type": "authentication_required", "message": "Send your approved ID"}
        )
    )
    try:
        async for message in ws:
            if client_id is None:
                if message in BOT_IDS:
                    client_id = message
                    clients[client_id] = ws
                    await ws.send(json.dumps({"type": "authenticated", "status": "ok"}))
                    print(f"[{client_id}] authenticated from {ws.remote_address[0]}")
                else:
                    await ws.send(
                        json.dumps({"type": "error", "message": "unknown ID"})
                    )
                continue

            print(f"[{client_id}] {message}")

            # route "<TARGET> set: STATE=x,y" to the target bot
            target, sep, _ = message.partition(" set: ")
            if sep and target in clients:
                await clients[target].send(wrap(message))
    except websockets.exceptions.ConnectionClosed:
        pass
    finally:
        if client_id and clients.get(client_id) is ws:
            del clients[client_id]
        print(f"[{client_id or ws.remote_address[0]}] disconnected")


async def stdin_sender():
    """Type '<1|2|all> X,Y', e.g. 'all 7,0' to start both, '1 0,0' to stop bot 1."""
    loop = asyncio.get_running_loop()
    while True:
        line = (await loop.run_in_executor(None, sys.stdin.readline)).strip()
        try:
            who, xy = line.split()
            x, y = (int(v) for v in xy.split(","))
        except ValueError:
            print("Format: <1|2|all> X,Y   e.g.  all 7,0")
            continue
        targets = list(BOT_IDS) if who == "all" else [SHORT.get(who, who)]
        for t in targets:
            if t in clients:
                await clients[t].send(wrap(f"{t} set: STATE={x},{y}"))
                print(f"-> {t}: STATE={x},{y}")
            else:
                print(f"{t} not connected")


async def main():
    async with websockets.serve(handler, "0.0.0.0", PORT):
        print(f"Server on port {PORT}. Bots: {SHORT}")
        await stdin_sender()


asyncio.run(main())
