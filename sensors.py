import socket, json, threading, time
from database import save_sensor_data, add_system_log
from config import SERIAL_PORTS, SERIAL_BAUD

UDP_HOST, UDP_PORT = "0.0.0.0", 5005
ROOMS = ["ROOM_A", "ROOM_B", "ROOM_C", "ROOM_D"]
last_seen, room_status = {}, {}
receiver_running = False
serial_threads_started = set()
lock = threading.Lock()

def _mark_online(room):
    with lock:
        last_seen[room] = time.time()
        room_status[room] = "ONLINE"

def process_packet(data, address=None, source="UDP"):
    try:
        packet = json.loads(data)

        if not isinstance(packet, dict):
            print(f"[PACKET REJECTED:{source}] Invalid packet structure")
            return

        board = str(packet.get("room") or packet.get("board") or "").upper()

        if board not in ROOMS and board != "ROOM_CD":
            print(f"[PACKET REJECTED:{source}] Unknown room: {board}")
            return
        if board == "ROOM_CD":
            _mark_online("ROOM_C")
            _mark_online("ROOM_D")
            return
        if board not in ROOMS:
            return
        _mark_online(board)
        packet["room"] = board
        if packet.get("type", "DATA") != "DATA":
            return
        if board == "ROOM_A":
            packet["temperature"] = packet.get("temp", packet.get("temperature"))
            packet["fire"] = packet.get("flame", packet.get("fire", 0))
        save_sensor_data(packet)
        print(f"[RECEIVED:{source}] {board} | {packet.get('status', 'UNKNOWN')}")
    except Exception as exc:
        print(f"[PACKET ERROR:{source}] {exc}")

def start_udp_receiver():
    retry_delay = 2

    while True:
        sock = None
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            sock.bind((UDP_HOST, UDP_PORT))

            print(f"[UDP] Receiver active on port {UDP_PORT}")
            retry_delay = 2

            while True:
                data, address = sock.recvfrom(4096)
                process_packet(
                    data.decode("utf-8", errors="ignore").strip(),
                    address,
                    "UDP"
                )

        except OSError as exc:
            print(f"[UDP] Receiver error: {exc}; retry in {retry_delay}s")

        finally:
            if sock:
                try:
                    sock.close()
                except OSError:
                    pass

        time.sleep(retry_delay)
        retry_delay = min(retry_delay * 2, 30)

def serial_receiver(port):
    try:
        import serial
    except ImportError:
        print("[SERIAL] pyserial unavailable; serial receiver disabled")
        return

    retry_delay = 5
    last_error = None

    while True:
        try:
            with serial.Serial(port, SERIAL_BAUD, timeout=1) as ser:
                print(f"[SERIAL] Connected: {port}")
                last_error = None
                retry_delay = 5

                while True:
                    line = ser.readline().decode("utf-8", errors="ignore").strip()
                    if line.startswith("{") and line.endswith("}"):
                        process_packet(line, source=port)

        except Exception as exc:
            error = str(exc)
            if error != last_error:
                print(f"[SERIAL] {port} unavailable: {error}")
                last_error = error

            time.sleep(retry_delay)
            retry_delay = min(retry_delay * 2, 30)

def monitor_rooms():
    while True:
        now = time.time()
        changes = []

        with lock:
            for room in ROOMS:
                last = last_seen.get(room)

                if last is None:
                    new_status = "WAITING"
                elif now - last > 10:
                    new_status = "OFFLINE"
                else:
                    new_status = "ONLINE"

                old_status = room_status.get(room)
                room_status[room] = new_status

                if old_status != new_status and old_status is not None:
                    changes.append((room, old_status, new_status))

        for room, old_status, new_status in changes:
            if new_status == "OFFLINE":
                message = f"{room}: {old_status} -> OFFLINE"
                print(f"[FAULT] {message}")
                add_system_log("ERROR", f"ROOM FAULT: {message}")
            elif new_status == "ONLINE" and old_status == "OFFLINE":
                message = f"{room}: OFFLINE -> ONLINE"
                print(f"[RECOVERY] {message}")
                add_system_log("INFO", f"ROOM RECOVERY: {message}")

        time.sleep(2)


def get_room_status():
    with lock:
        return {
            room: {
                "connection": room_status.get(room, "WAITING"),
                "last_seen": last_seen.get(room)
            }
            for room in ROOMS
        }

def run_receiver():
    global receiver_running
    if receiver_running:
        return
    receiver_running = True
    threading.Thread(target=start_udp_receiver, daemon=True).start()
    threading.Thread(target=monitor_rooms, daemon=True).start()
    for port in set(SERIAL_PORTS.values()):
        threading.Thread(target=serial_receiver, args=(port,), daemon=True).start()
