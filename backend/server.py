import json
import socket
import threading

from generate_antipodal_loop import (
    DEFAULT_M,
    create_loop_message
)

from calculate_parameters import (
    create_params_message
)

HOST = "127.0.0.1"
PORT = 5000
DEFAULT_P0 = [0.0, 0.0, -1.0]

def recv_line(conn : socket.socket):
    """Prima bajtove s klijentske veze do novog retka."""
    buff = bytearray()
    while b'\n' not in buff:
        chunk = conn.recv(1024)
        if not chunk:
            break
        buff.extend(chunk)
    line, _, _ = bytes(buff).partition(b'\n')
    return line

def handle_client(conn: socket.socket, addr : tuple[str, int]):
    """Obradjuje jedan klijentski zahtjev i salje JSON odgovor ili gresku."""
    print(f'[+] Spojen: {addr}')
    try:
        raw = recv_line(conn)
        p0 = list(DEFAULT_P0)
        m = DEFAULT_M
        seed = None
        request_type = None
        g_cilj = 0.05

        # Svaka veza nosi jednu JSON poruku zavrsenu novim retkom.
        if raw.strip():
            data = json.loads(raw.decode('utf-8'))
            if isinstance(data, dict):
                request_type = data.get("type", request_type)
                if request_type == "params":
                    g_cilj = data.get("g_cilj", g_cilj)
                    msg = create_params_message(g_cilj)
                    # Jedna kompaktna JSON poruka po retku omogucuje jednostavno citanje klijentu.
                    payload = (json.dumps(msg, separators=(",", ":"), allow_nan=False) + '\n').encode('utf-8')
                    conn.sendall(payload)
                    print(f'[>] Poslani parametri za g_cilj = {msg["g_cilj"]} -> {addr}')
                elif request_type == "points":
                    p0 = data.get("p0", p0)
                    m = int(data.get("m", m))
                    seed = data.get("seed", seed)
                    msg = create_loop_message(p0, m, seed)
                    # Odbacuje NaN i Infinity kako bi odgovor bio valjan JSON.
                    payload = (json.dumps(msg, separators=(",", ":"), allow_nan=False) + '\n').encode('utf-8')
                    conn.sendall(payload)
                    print(f'[>] Poslano {msg["point_count"]} tocaka -> {addr}')
                else:
                    raise ValueError(f"[!] Nepodrzani tip poruke, type parametar je: '{request_type}', podrzano 'points', 'params'")

    except Exception as e:
        # Vracanje greske kroz protokol omogucuje klijentu da dobije razlog neuspjeha.
        err = (json.dumps({"type" : "error", "message" : str(e)})  + '\n').encode('utf-8')
        try:
            conn.sendall(err)
        except OSError:
            pass
        print(f'[!] Greska ({addr}): {e}')

def main():
    """Pokrece TCP server i obraduje klijente u zasebnim nitima."""
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as srv:
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind((HOST, PORT))
        srv.listen(8)
        print(f'[+] Server slusa na {HOST}:{PORT}')

        while True:
            conn, addr = srv.accept()

            # Zatvara klijentsku vezu nakon obrade zahtjeva.
            def _worker(c = conn, a = addr):
                with c:
                    handle_client(c, a)

            threading.Thread(target=_worker, daemon=True).start()

if __name__ == "__main__":
    main()
