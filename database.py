import sqlite3
import json
from config import DATABASE_PATH

def get_db():
    conn = sqlite3.connect(DATABASE_PATH, timeout=15, check_same_thread=False)
    conn.execute("PRAGMA busy_timeout=15000")
    conn.row_factory = sqlite3.Row
    return conn


def init_db():
    conn = get_db()
    conn.execute("PRAGMA journal_mode=WAL")
    conn.executescript("""
        CREATE TABLE IF NOT EXISTS sensor_data (
            id INTEGER PRIMARY KEY AUTOINCREMENT, room TEXT NOT NULL,
            timestamp DATETIME DEFAULT CURRENT_TIMESTAMP, temperature REAL,
            smoke REAL, fire INTEGER, water REAL, vibration REAL,
            people_inside INTEGER, sos INTEGER DEFAULT 0, status TEXT, raw_data TEXT
        );
        CREATE TABLE IF NOT EXISTS incidents (
            id INTEGER PRIMARY KEY AUTOINCREMENT, room TEXT NOT NULL,
            incident_type TEXT NOT NULL, priority TEXT NOT NULL, message TEXT,
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP, resolved INTEGER DEFAULT 0,
            resolved_at DATETIME
        );
        CREATE TABLE IF NOT EXISTS system_logs (
            id INTEGER PRIMARY KEY AUTOINCREMENT, level TEXT, message TEXT,
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP
        );
        CREATE TABLE IF NOT EXISTS maintenance_records (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            incident_id INTEGER UNIQUE,
            room TEXT NOT NULL,
            fault_type TEXT NOT NULL,
            priority TEXT DEFAULT 'WARNING',
            technician TEXT DEFAULT '',
            status TEXT DEFAULT 'Pending',
            notes TEXT DEFAULT '',
            resolution TEXT DEFAULT '',
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
            updated_at DATETIME DEFAULT CURRENT_TIMESTAMP,
            resolved_at DATETIME
        );
    """)
    conn.commit()
    conn.close()

def _bool(value):
    if isinstance(value, str):
        return value.strip().lower() in {"1", "true", "yes", "on", "detected", "active", "alarm"}
    return bool(value)

def save_sensor_data(data):
    room = data.get("room") or data.get("board")
    temperature = data.get("temp", data.get("temperature"))
    smoke = data.get("smoke")
    fire = data.get("flame", data.get("fire"))
    conn = get_db()
    conn.execute("""
        INSERT INTO sensor_data
        (room, temperature, smoke, fire, water, vibration, people_inside, sos, status, raw_data)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
    """, (room, temperature, smoke, int(_bool(fire)), data.get("water"),
          data.get("vibration"), data.get("people_inside"), int(_bool(data.get("sos"))),
          data.get("status"), json.dumps(data)))
    conn.commit()
    conn.close()

def get_latest_data():
    conn = get_db()
    rows = conn.execute("""
        SELECT * FROM sensor_data WHERE id IN
        (SELECT MAX(id) FROM sensor_data GROUP BY room) ORDER BY room
    """).fetchall()
    output = []
    for row in rows:
        item = dict(row)
        try:
            raw = json.loads(item.get("raw_data") or "{}")
            if isinstance(raw, dict):
                item.update(raw)
        except (TypeError, json.JSONDecodeError):
            pass
        item["room"] = row["room"]
        item["temperature"] = item.get("temperature", row["temperature"])
        item["smoke"] = item.get("smoke", row["smoke"])
        item["fire"] = item.get("fire", row["fire"])
        output.append(item)
    conn.close()
    return output

def get_recent_data(limit=50):
    conn = get_db()
    rows = conn.execute("""
        SELECT * FROM (
            SELECT *, ROW_NUMBER() OVER (PARTITION BY room ORDER BY id DESC) AS rn
            FROM sensor_data
        ) WHERE rn <= ?
        ORDER BY id DESC
    """, (limit,)).fetchall()
    result = [dict(row) for row in rows]
    conn.close()
    return result

def create_incident(room, incident_type, priority, message):
    conn = get_db()
    conn.execute("INSERT INTO incidents (room, incident_type, priority, message) VALUES (?, ?, ?, ?)",
                 (room, incident_type, priority, message))
    conn.commit()
    conn.close()

def get_incidents(limit=100):
    conn = get_db()
    rows = conn.execute("SELECT * FROM incidents ORDER BY id DESC LIMIT ?", (limit,)).fetchall()
    result = [dict(row) for row in rows]
    conn.close()
    return result

def resolve_incident(incident_id):
    conn = get_db()
    conn.execute("UPDATE incidents SET resolved=1, resolved_at=CURRENT_TIMESTAMP WHERE id=?", (incident_id,))
    conn.commit()
    conn.close()

def add_system_log(level, message):
    conn = get_db()
    conn.execute("INSERT INTO system_logs (level, message) VALUES (?, ?)", (level, message))
    conn.commit()
    conn.close()

def get_system_logs(limit=100):
    conn = get_db()
    rows = conn.execute("SELECT * FROM system_logs ORDER BY id DESC LIMIT ?", (limit,)).fetchall()
    result = [dict(row) for row in rows]
    conn.close()
    return result

def sync_maintenance_from_incidents():
    conn = get_db()
    conn.execute("""
        INSERT OR IGNORE INTO maintenance_records
        (incident_id, room, fault_type, priority)
        SELECT id, room, incident_type, priority FROM incidents
    """)
    conn.commit()
    conn.close()

def get_maintenance_records(limit=200):
    sync_maintenance_from_incidents()
    conn = get_db()
    rows = conn.execute("""
        SELECT m.*, i.message AS incident_message
        FROM maintenance_records m
        LEFT JOIN incidents i ON i.id=m.incident_id
        ORDER BY CASE m.status
            WHEN 'Pending' THEN 0 WHEN 'Assigned' THEN 1
            WHEN 'In Progress' THEN 2 ELSE 3 END, m.id DESC
        LIMIT ?
    """, (limit,)).fetchall()
    result = [dict(row) for row in rows]
    conn.close()
    return result

def update_maintenance(record_id, technician=None, status=None, notes=None, resolution=None):
    allowed = {"Pending", "Assigned", "In Progress", "Resolved"}
    if status is not None and status not in allowed:
        return False

    conn = get_db()
    row = conn.execute("SELECT * FROM maintenance_records WHERE id=?", (record_id,)).fetchone()
    if not row:
        conn.close()
        return False

    tech = row["technician"] if technician is None else technician.strip()
    new_status = row["status"] if status is None else status
    new_notes = row["notes"] if notes is None else notes.strip()
    new_resolution = row["resolution"] if resolution is None else resolution.strip()
    resolved_at = row["resolved_at"]

    if new_status == "Resolved":
        resolved_at = "CURRENT_TIMESTAMP"
    else:
        resolved_at = None

    conn.execute("""
        UPDATE maintenance_records
        SET technician=?, status=?, notes=?, resolution=?,
            updated_at=CURRENT_TIMESTAMP,
            resolved_at=CASE WHEN ?='Resolved' THEN CURRENT_TIMESTAMP ELSE NULL END
        WHERE id=?
    """, (tech, new_status, new_notes, new_resolution, new_status, record_id))
    conn.commit()
    conn.close()
    return True
