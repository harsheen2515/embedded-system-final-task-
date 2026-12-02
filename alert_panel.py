
import time
import json
import urllib.request
from datetime import datetime, timezone
from gpiozero import LED, Buzzer

# ==========================================
# SMART EMERGENCY MONITORING SYSTEM
# AUTOMATIC ALERT PANEL - FINAL
# ==========================================

API_URL = "http://127.0.0.1:5000/api/live"

GREEN_PIN = 17
RED_PIN = 27
BUZZER_PIN = 22

POLL_INTERVAL = 2
OFFLINE_TIMEOUT = 15

ROOMS = ["ROOM_A", "ROOM_B", "ROOM_C", "ROOM_D"]

# Room A is disconnected until physically connected
MANUAL_OFFLINE_ROOMS = {"ROOM_A"}

green_led = LED(GREEN_PIN, initial_value=False)
red_led = LED(RED_PIN, initial_value=False)
buzzer = Buzzer(BUZZER_PIN, initial_value=False)

warning_beep_start = 0
warning_cycle_start = 0


def get_data():
    try:
        req = urllib.request.Request(
            API_URL,
            headers={"Accept": "application/json"}
        )

        with urllib.request.urlopen(req, timeout=3) as response:
            data = json.loads(response.read().decode())

        if not isinstance(data, list):
            return None

        return data

    except Exception as e:
        print("BACKEND CONNECTION FAULT:", e)
        return None


def parse_timestamp(value):
    if not value:
        return None

    try:
        parsed = datetime.fromisoformat(
            str(value).strip().replace("Z", "+00:00")
        )

        # SQLite CURRENT_TIMESTAMP is UTC.
        # Convert naive database timestamps into local IST.
        if parsed.tzinfo is None:
            parsed = parsed.replace(tzinfo=timezone.utc).astimezone()

        return parsed
    except Exception:
        return None


def is_true(value):
    if isinstance(value, bool):
        return value

    if isinstance(value, (int, float)):
        return value != 0

    if isinstance(value, str):
        return value.strip().lower() in {
            "true", "yes", "on", "1", "fault", "active"
        }

    return False


def has_sensor_fault(room):
    for key, value in room.items():
        key_lower = key.lower()

        if ("fault" in key_lower or "error" in key_lower):
            if is_true(value):
                return True

    status = str(room.get("status", "")).upper()

    fault_statuses = {
        "SENSOR_FAULT",
        "SENSOR_ERROR",
        "FAULT",
        "ERROR",
        "OFFLINE",
        "COMMUNICATION_ERROR",
        "MONITORING_DEGRADED"
    }

    return status in fault_statuses


def is_emergency(room):
    priority = str(room.get("priority", "")).upper()
    status = str(room.get("status", "")).upper()

    emergency_words = [
        "CRITICAL",
        "EMERGENCY",
        "FIRE",
        "SMOKE",
        "FLOOD",
        "EARTHQUAKE",
        "GAS_ALERT"
    ]

    if priority == "CRITICAL":
        return True

    if any(word in status for word in emergency_words):
        return True

    emergency_fields = [
        "fire",
        "smoke",
        "flood",
        "earthquake",
        "gas_alert",
        "emergency",
        "flame_detected"
    ]

    for key in emergency_fields:
        if key in room and is_true(room[key]):
            return True

    return False


def build_room_map(data):
    room_map = {name: None for name in ROOMS}

    if not isinstance(data, list):
        return room_map

    for item in data:
        if not isinstance(item, dict):
            continue

        name = item.get("room") or item.get("board")

        if name in room_map:
            room_map[name] = item

    return room_map


def check_rooms(data):
    room_map = build_room_map(data)

    emergency = False
    warning = False

    print("\n========== ALERT PANEL ==========")

    for room_name in ROOMS:

        room = room_map.get(room_name)

        if room_name in MANUAL_OFFLINE_ROOMS:
            print(f"{room_name} | OFFLINE | NOT CONNECTED")
            warning = True
            continue

        if room is None:
            print(f"{room_name} | OFFLINE | NO DATA")
            warning = True
            continue

        timestamp = parse_timestamp(room.get("timestamp"))

        if timestamp is None:
            print(f"{room_name} | FAULT | INVALID TIMESTAMP")
            warning = True
            continue

        try:
            now = datetime.now(timestamp.tzinfo)
            age = (now - timestamp).total_seconds()
        except Exception:
            print(f"{room_name} | FAULT | TIME ERROR")
            warning = True
            continue

        if age > OFFLINE_TIMEOUT or age < -5:
            print(f"{room_name} | OFFLINE | STALE DATA ({age:.1f}s)")
            warning = True
            continue

        status = str(room.get("status", "UNKNOWN")).upper()
        priority = str(room.get("priority", "NORMAL")).upper()

        sensor_fault = has_sensor_fault(room)
        room_emergency = is_emergency(room)

        if room_emergency:
            emergency = True
            print(f"{room_name} | CRITICAL | {status}")

        elif sensor_fault or priority == "WARNING":
            warning = True
            print(f"{room_name} | WARNING | {status}")

        else:
            print(f"{room_name} | NORMAL | {status} | LIVE")

    return emergency, warning


def set_panel(emergency, warning):
    global warning_beep_start, warning_cycle_start

    now = time.monotonic()

    if emergency:
        red_led.on()
        green_led.off()
        buzzer.on()

    elif warning:
        red_led.on()
        green_led.off()

        # Short warning beep every 3 seconds
        if now - warning_cycle_start >= 3:
            buzzer.on()
            warning_beep_start = now
            warning_cycle_start = now

        elif buzzer.value and now - warning_beep_start >= 0.5:
            buzzer.off()

    else:
        green_led.on()
        red_led.off()
        buzzer.off()

        warning_beep_start = 0
        warning_cycle_start = 0


def backend_fault():
    set_panel(False, True)


# ==========================================
# MAIN LOOP
# ==========================================

print("======================================")
print(" SMART EMERGENCY ALERT PANEL STARTED")
print(" ROOM A - ROOM D MONITORING")
print("======================================")

try:
    while True:

        data = get_data()

        if data is None:
            print("\nSYSTEM FAULT | BACKEND/API OFFLINE")
            backend_fault()

        else:
            emergency, warning = check_rooms(data)

            set_panel(emergency, warning)

            if emergency:
                print("PANEL: EMERGENCY ALARM")

            elif warning:
                print("PANEL: WARNING / FAULT")

            else:
                print("PANEL: ALL ROOMS NORMAL")

        time.sleep(POLL_INTERVAL)

except KeyboardInterrupt:
    print("\nAlert Panel stopped")

finally:
    green_led.off()
    red_led.off()
    buzzer.off()

    green_led.close()
    red_led.close()
    buzzer.close()

    print("GPIO CLEANUP COMPLETE")
