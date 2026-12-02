import os
BASE_DIR = os.path.dirname(os.path.abspath(__file__))
DATABASE_PATH = os.path.join(BASE_DIR, "emergency.db")
SERIAL_PORTS = {"ROOM_A": "/dev/ttyACM0", "ROOM_B": "/dev/ttyUSB0"}
SERIAL_BAUD = 115200
UDP_HOST = "0.0.0.0"
UDP_PORT = 5005
WEB_HOST = "0.0.0.0"
WEB_PORT = 5000
LOG_DIR = os.path.join(BASE_DIR, "logs")
