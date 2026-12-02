import os
import smtplib
import logging
from email.message import EmailMessage

logger = logging.getLogger("emergency_email")

SMTP_HOST = os.getenv("SMTP_HOST", "smtp-relay.brevo.com")
SMTP_PORT = int(os.getenv("SMTP_PORT", "587"))
SMTP_USER = os.getenv("SMTP_USER", "")
SMTP_PASSWORD = os.getenv("SMTP_PASSWORD", "")

RESCUE_EMAIL = os.getenv("RESCUE_EMAIL", "")
TECHNICIAN_EMAIL = os.getenv("TECHNICIAN_EMAIL", "")

def send_emergency_email(room, event, message, priority="CRITICAL"):
    event = str(event).upper()
    technical = "FAULT" in event or "TECHNICAL" in event

    recipient = TECHNICIAN_EMAIL if technical else RESCUE_EMAIL

    if not all([SMTP_USER, SMTP_PASSWORD, recipient]):
        logger.warning("Email skipped: SMTP or recipient configuration missing")
        return False

    msg = EmailMessage()
    msg["Subject"] = f"[{priority}] Emergency System - {room} - {event}"
    msg["From"] = os.getenv("SENDER_EMAIL", SMTP_USER)
    msg["To"] = recipient
    msg.set_content(
        f"""SMART EMERGENCY MONITORING SYSTEM

Priority: {priority}
Room: {room}
Event: {event}

Details:
{message}

Immediate attention may be required.
"""
    )

    try:
        with smtplib.SMTP(SMTP_HOST, SMTP_PORT, timeout=15) as server:
            server.starttls()
            server.login(SMTP_USER, SMTP_PASSWORD)
            server.send_message(msg)
        logger.info("Alert email sent to %s for %s", recipient, event)
        return True
    except Exception as exc:
        logger.error("Emergency email failed: %s", exc)
        return False
