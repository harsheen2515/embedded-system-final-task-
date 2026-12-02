from gpiozero import LED, Buzzer
from time import sleep

green = LED(17)
red = LED(27)
buzzer = Buzzer(22)

REQUIRED_ROOMS = {"ROOM_A", "ROOM_B", "ROOM_C", "ROOM_D"}

def update_indicators():
    from sensors import get_room_status
    from database import get_latest_data
    from alerts import get_priority

    connections = get_room_status()
    latest = get_latest_data()

    data_by_room = {
        str(item.get("room", "")).upper(): item
        for item in latest
    }

    all_safe = set(connections.keys()) == REQUIRED_ROOMS

    for room in REQUIRED_ROOMS:
        connection = connections.get(room, {}).get("connection")
        sensor_data = data_by_room.get(room)

        if connection != "ONLINE" or not sensor_data:
            all_safe = False
            break

        if get_priority(sensor_data) != "NORMAL":
            all_safe = False
            break

        status = str(sensor_data.get("status", "")).upper()
        if status not in {"NORMAL", "SAFE", "CLEAR"}:
            all_safe = False
            break

    if all_safe:
        green.on()
        red.off()
        buzzer.off()
    else:
        green.off()
        red.on()
        buzzer.on()

def gpio_monitor():
    print("[GPIO] Fail-safe room monitoring started")
    while True:
        try:
            update_indicators()
        except Exception as error:
            print("[GPIO ERROR]", error)
            green.off()
            red.on()
            buzzer.on()
        sleep(2)
