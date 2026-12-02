def truthy(value):
    if isinstance(value, str):
        return value.strip().lower() in {"1", "true", "yes", "on", "detected", "active", "alarm"}
    return bool(value)

def number(value, default=0):
    try:
        return float(value) if value not in (None, "") else default
    except (ValueError, TypeError):
        return default

def get_priority(data):
    status = str(data.get("status", "")).upper()
    smoke = number(data.get("smoke"))
    temp = number(data.get("temp", data.get("temperature")))
    if truthy(data.get("sos")) or "SOS" in status:
        return "CRITICAL"
    if truthy(data.get("flame", data.get("fire"))) or "FIRE" in status:
        return "CRITICAL"
    if truthy(data.get("flood")) or "FLOOD" in status:
        return "CRITICAL"
    if truthy(data.get("earthquake")) or "EARTHQUAKE" in status:
        return "CRITICAL"
    if smoke >= 850 or temp >= 45 or truthy(data.get("critical")):
        return "CRITICAL"
    if truthy(data.get("sensor_fault")) or truthy(data.get("warning")):
        return "WARNING"
    if smoke >= 500 or temp >= 35:
        return "WARNING"
    if truthy(data.get("entry_sensor_fault")) or truthy(data.get("exit_sensor_fault")):
        return "WARNING"
    if "WARNING" in status or "SENSOR_FAULT" in status:
        return "WARNING"
    return "NORMAL"

def get_event_types(data):
    room = str(data.get("room", data.get("board", ""))).upper()
    events = []
    if room == "ROOM_A":
        if truthy(data.get("flame", data.get("fire"))):
            events.append(("FIRE", "Fire detected"))
        if number(data.get("smoke")) >= 850:
            events.append(("SMOKE", "Critical smoke level"))
        if number(data.get("temp", data.get("temperature"))) >= 45:
            events.append(("TEMPERATURE", "Critical temperature"))
    elif room == "ROOM_B":
        if truthy(data.get("flood")):
            events.append(("FLOOD", "Flood detected"))
        if truthy(data.get("sos")):
            events.append(("SOS", "SOS button activated"))
    elif room == "ROOM_C":
        if truthy(data.get("earthquake")):
            events.append(("EARTHQUAKE", "Earthquake detected"))
    elif room == "ROOM_D":
        if truthy(data.get("entry_sensor_fault")) or truthy(data.get("exit_sensor_fault")):
            events.append(("SENSOR_FAULT", "Occupancy sensor fault"))
    return events

def get_emergency_message(data):
    room = data.get("room") or data.get("board", "UNKNOWN")
    priority = get_priority(data)
    if priority == "CRITICAL":
        for event, message in get_event_types(data):
            return f"{message.upper()} — {room}"
        return f"URGENT: Emergency detected in {room}"
    if priority == "WARNING":
        if truthy(data.get("sensor_fault")):
            return f"Sensor fault reported — {room}"
        if truthy(data.get("entry_sensor_fault")) or truthy(data.get("exit_sensor_fault")):
            return f"Occupancy sensor fault — {room}"
        if number(data.get("smoke")) >= 500:
            return f"Elevated smoke level — {room}"
        if number(data.get("temp", data.get("temperature"))) >= 35:
            return f"Elevated temperature — {room}"
        return f"Warning condition — {room}"
    return f"{room}: All monitored conditions normal"
