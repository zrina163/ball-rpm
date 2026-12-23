"""Lokalni HTTP poslužitelj za razvoj i prijenos IMU očitanja."""
import json
import queue
import threading
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

HOST = "127.0.0.1"
PORT = 8787
URL = f"http://{HOST}:{PORT}"
PUBLIC = Path(__file__).resolve().parent / "public"
CONTENT_TYPES = {
    ".html": "text/html; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".csv": "text/csv; charset=utf-8",
    ".json": "application/json",
    ".glb": "model/gltf-binary",
}


class SensorStream:
    """Svaka otvorena kartica prima vlastiti red poruka."""

    def __init__(self):
        self.listeners = set()
        self.lock = threading.Lock()
        self.status = "Tražim senzor…"

    def subscribe(self):
        messages = queue.Queue(maxsize=128)
        with self.lock:
            self.listeners.add(messages)
            messages.put_nowait({"status": self.status})
        return messages

    def unsubscribe(self, messages):
        with self.lock:
            self.listeners.discard(messages)

    def publish(self, message):
        with self.lock:
            if "status" in message:
                self.status = message["status"]
                print(self.status, flush=True)
            for messages in self.listeners:
                # Spora kartica ne smije zaustaviti očitavanje Bluetootha.
                try:
                    messages.put_nowait(message)
                except queue.Full:
                    try:
                        messages.get_nowait()
                    except queue.Empty:
                        pass
                    messages.put_nowait(message)


class Page(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.headers.get("Host") != f"{HOST}:{PORT}" or self.headers.get("Origin", URL) != URL:
            return self.send_error(403)

        route = urlsplit(self.path).path
        if route == "/imu":
            if self.server.sensor is None:
                return self.send_error(404)
            return self.send_events()
        if route == "/config":
            config = {"pythonImu": self.server.sensor is not None}
            return self.send_bytes(json.dumps(config).encode(), "application/json")

        # Izvan public/ su postavke pločice. Ne poslužujemo ih pregledniku.
        filename = route.lstrip("/") or "index.html"
        path = (PUBLIC / filename).resolve()
        if PUBLIC not in path.parents or path.suffix not in CONTENT_TYPES or not path.is_file():
            return self.send_error(404)
        self.send_bytes(path.read_bytes(), CONTENT_TYPES[path.suffix])

    def send_bytes(self, data, content_type):
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def send_events(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        sensor = self.server.sensor
        messages = sensor.subscribe()
        try:
            while True:
                try:
                    message = messages.get(timeout=1)
                    line = "data: " + json.dumps(message) + "\n\n"
                except queue.Empty:
                    line = ": ping\n\n"
                self.wfile.write(line.encode())
                self.wfile.flush()
        except OSError:
            pass  # Kartica je prekinula vezu.
        finally:
            sensor.unsubscribe(messages)


def create_server(sensor=None):
    try:
        server = ThreadingHTTPServer((HOST, PORT), Page)
    except OSError as error:
        raise SystemExit(f"Ne mogu otvoriti {URL}. Zatvori stari RPM terminal. {error}")
    server.sensor = sensor
    return server


def open_page(server):
    threading.Thread(target=server.serve_forever, daemon=True).start()
    print(f"Otvori {URL} u Chromeu ili Edgeu. Za kraj pritisni Ctrl+C.", flush=True)
    webbrowser.open(URL)


if __name__ == "__main__":
    with create_server() as server:
        open_page(server)
        try:
            while True:
                threading.Event().wait(0.5)
        except KeyboardInterrupt:
            server.shutdown()
