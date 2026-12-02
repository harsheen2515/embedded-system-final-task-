from flask import Flask, jsonify, render_template, request
from flask_cors import CORS
from sensors import run_receiver, get_room_status
from database import (
    init_db, get_db, get_latest_data, get_recent_data, get_incidents,
    resolve_incident, add_system_log, create_incident, get_system_logs,
    get_maintenance_records, update_maintenance
)
from alerts import get_priority, get_emergency_message, get_event_types
from email_alerts import send_emergency_email

app = Flask(__name__)
CORS(app)

@app.route("/")
def home():
    return render_template("dashboard.html")

@app.route("/health")
def health():
    rooms = get_room_status()
    online = [room for room, data in rooms.items() if data["connection"] == "ONLINE"]
    unavailable = [room for room, data in rooms.items() if data["connection"] != "ONLINE"]
    return jsonify({
        "backend": "ONLINE",
        "system": "ONLINE" if not unavailable else "DEGRADED",
        "receiver": "RUNNING",
        "rooms_online": online,
        "rooms_unavailable": unavailable,
        "room_status": rooms
    })

@app.route("/api/live")
def live_data():
    rooms = get_latest_data()
    for room in rooms:
        room["priority"] = get_priority(room)
        room["emergency_message"] = get_emergency_message(room)
        events = get_event_types(room)
        for event_type, message in events:
            conn = get_db()
            existing = conn.execute("""SELECT id FROM incidents
                WHERE room=? AND incident_type=? AND resolved=0 LIMIT 1""",
                (room["room"], event_type)).fetchone()
            conn.close()
            if not existing:
                priority = "WARNING" if event_type == "SENSOR_FAULT" else "CRITICAL"
                details = f"{message} — {room['room']}"
                create_incident(
                    room["room"], event_type, priority, details
                )
                add_system_log(priority, details)
                send_emergency_email(room["room"], event_type, details, priority)
    return jsonify(rooms)

@app.route("/api/history")
def history_data():
    return jsonify(get_recent_data(100))

@app.route("/api/rooms/status")
def rooms_status():
    return jsonify(get_room_status())

@app.route("/api/incidents")
def incidents():
    return jsonify(get_incidents(100))

@app.route("/api/incidents/resolve/<int:incident_id>", methods=["POST"])
def resolve(incident_id):
    resolve_incident(incident_id)
    add_system_log("INFO", f"Incident {incident_id} marked as resolved")
    return jsonify({"success": True, "message": f"Incident {incident_id} resolved"})

@app.route("/api/logs")
def system_logs():
    return jsonify(get_system_logs(100))

# ============ MAINTENANCE CENTER ============

@app.route("/api/maintenance", methods=["GET"])
def maintenance_list():
    return jsonify(get_maintenance_records(200))

@app.route("/api/maintenance", methods=["POST"])
def maintenance_create():
    data = request.get_json(silent=True) or {}
    room = str(data.get("room", "")).strip()
    fault = str(data.get("fault_type", "")).strip()
    if not room or not fault:
        return jsonify({"success": False, "error": "Room and fault type are required"}), 400

    conn = get_db()
    cur = conn.execute("""
        INSERT INTO maintenance_records
        (room, fault_type, priority, technician, status, notes)
        VALUES (?, ?, ?, ?, 'Pending', ?)
    """, (
        room, fault, str(data.get("priority", "WARNING")).upper(),
        str(data.get("technician", "")).strip(),
        str(data.get("notes", "")).strip()
    ))
    record_id = cur.lastrowid
    conn.commit()
    conn.close()
    add_system_log("INFO", f"Maintenance ticket #{record_id} created for {room}")
    return jsonify({"success": True, "id": record_id}), 201

@app.route("/api/maintenance/<int:record_id>", methods=["POST"])
def maintenance_update(record_id):
    data = request.get_json(silent=True) or {}
    status = data.get("status")
    if status is not None and status not in {"Pending", "Assigned", "In Progress", "Resolved"}:
        return jsonify({"success": False, "error": "Invalid maintenance status"}), 400

    ok = update_maintenance(
        record_id,
        technician=data.get("technician"),
        status=status,
        notes=data.get("notes"),
        resolution=data.get("resolution")
    )
    if not ok:
        return jsonify({"success": False, "error": "Maintenance record not found"}), 404

    add_system_log("INFO", f"Maintenance ticket #{record_id} updated")
    return jsonify({"success": True, "message": "Maintenance updated"})

from gpio_indicator import gpio_monitor
import threading

if __name__ == "__main__":
    init_db()
    run_receiver()
    threading.Thread(target=gpio_monitor, daemon=True).start()
    print("Smart Emergency Monitoring Backend Started")
    app.run(host="0.0.0.0", port=5000, debug=False)
