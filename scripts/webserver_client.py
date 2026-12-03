    while True:
        msg = await asyncio.wait_for(ws.recv(), IDLE_TIMEOUT)
        print(f"\r<- {msg}\n> ", end="", flush=True)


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
                print(f"\nConnection reset ({reason}); retry in {RETRY_DELAY}s",
                      flush=True)
                await asyncio.sleep(RETRY_DELAY)


async def main(url):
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
        print("\nStopped.")


if __name__ == "__main__":
    if len(sys.argv) > 2:
        sys.exit(f"Usage: {sys.argv[0]} [ws://host:port/ws]")
    try:
        asyncio.run(main(sys.argv[1] if len(sys.argv) == 2 else DEFAULT_URL))
    except KeyboardInterrupt:
d        pass
