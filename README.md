# SmartShield – Intelligent Emergency Monitoring System

## Project Overview
SmartShield is an IoT-based emergency monitoring system designed to detect fire, flood, earthquake-related activity and SOS emergencies. It also provides people monitoring and a central web dashboard.

## System Architecture
The system uses Arduino Uno and Arduino Nano 33 IoT devices to collect sensor data. A Raspberry Pi 4 acts as the central monitoring unit and runs a Python Flask backend.

## Main Features
- Fire and smoke detection
- Flood and water-level monitoring
- SOS emergency alert
- Earthquake and vibration monitoring
- People entry and exit monitoring
- Live web-based monitoring dashboard
- Incident logging and history
- Device health monitoring
- Email notifications for relevant emergencies and faults

## Technologies Used
- Arduino Uno
- Arduino Nano 33 IoT
- Raspberry Pi 4
- Python and Flask
- SQLite
- HTML, CSS and JavaScript
- Serial and Wi-Fi UDP communication

## Project Structure
- `app.py` – Flask application
- `sensors.py` – Sensor data reception
- `alerts.py` – Alert processing
- `database.py` – Database operations
- `email_alerts.py` – Email notifications
- `gpio_indicator.py` – GPIO safety indicators
- `alert_panel.py` – Alert panel
- `config.py` – System configuration
- `templates/dashboard.html` – Web dashboard
- `requirements.txt` – Python dependencies

## Installation
1. Install Python 3.
2. Install dependencies:

   `pip install -r requirements.txt`

3. Configure the required hardware settings and environment variables.
4. Run the application:

   `python app.py`

## Note
Hardware-specific settings, serial ports, network configuration and email credentials must be configured for the target device before running the system.

This repository contains the Raspberry Pi backend and dashboard source code. Arduino sketches and circuit diagrams will be added separately.
