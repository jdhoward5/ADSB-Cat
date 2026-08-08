import json
import logging
import math
import serial
import time
from pathlib import Path
from typing import Protocol, cast

LOGGER = logging.getLogger(__name__)

AIRCRAFT_FILE = Path("/run/readsb/aircraft.json")

SERIAL_PORT = "/dev/serial/by-id/usb-FTDI_FT232R_USB_UART_A5069RR4-if00-port0"
BAUD = 115200
FRESH_AIRCRAFT_SECONDS = 5.0
MIN_RSSI_DBFS = -100.0
MAX_RSSI_DBFS = 0.0
MAX_DEVICE_RESPONSE_BYTES = 1024
COMMAND_INTERVAL_SECONDS = 1.0
RESPONSE_POLL_SECONDS = 0.05
DEVICE_BOOT_SECONDS = 2.0

_device_response_buffer = bytearray()

Aircraft = dict[str, object]

class SerialReader(Protocol):
    """The subset of a serial connection needed to read responses."""

    @property
    def in_waiting(self) -> int:
        ...

    def read(self, size: int = 1) -> bytes:
        ...

def load_aircraft(path: Path = AIRCRAFT_FILE) -> list[Aircraft]:
    """Load valid aircraft objects from one readsb JSON snapshot."""
    try:
        with path.open("r", encoding="utf-8") as aircraft_file:
            raw_snapshot = json.load(aircraft_file)
    except (OSError, json.JSONDecodeError) as e:
        LOGGER.warning("Could not load %s: %s", path, e)
        return []

    if not isinstance(raw_snapshot, dict):
        LOGGER.warning("Expected a JSON object in %s", path)
        return []

    snapshot = cast(dict[str, object], raw_snapshot)
    raw_aircraft = snapshot.get("aircraft")

    if not isinstance(raw_aircraft, list):
        LOGGER.warning("Expected an aircraft list in %s", path)
        return []

    aircraft_items = cast(list[object], raw_aircraft)

    return [
        cast(Aircraft, item)
        for item in aircraft_items
        if isinstance(item, dict)
    ]

def select_strongest_aircraft(aircraft: list[Aircraft]) -> Aircraft | None:
    """Return the fresh aircraft with the strongest valid RSSI"""

    strongest_aircraft: Aircraft | None = None
    strongest_rssi: float | None = None

    for candidate in aircraft:
        raw_seen = candidate.get("seen")
        raw_rssi = candidate.get("rssi")

        if (
            isinstance(raw_seen, bool)
            or not isinstance(raw_seen, (int, float))
        ):
            continue

        if (
            isinstance(raw_rssi, bool)
            or not isinstance(raw_rssi, (int, float))
        ):
            continue

        seen = float(raw_seen)
        rssi = float(raw_rssi)

        if not math.isfinite(seen) or not math.isfinite(rssi):
            continue

        if seen < 0.0 or seen >= FRESH_AIRCRAFT_SECONDS:
            continue

        if rssi < MIN_RSSI_DBFS or rssi > MAX_RSSI_DBFS:
            continue

        # dBFS values are negative. A value closer to 0 is stronger.
        if strongest_rssi is None or rssi > strongest_rssi:
            strongest_aircraft = candidate
            strongest_rssi = rssi

    return strongest_aircraft

def format_command(aircraft: Aircraft | None) -> str:
    """Format one complete command for the ADSB-Cat firmware"""

    if aircraft is None:
        return "IDLE\n"

    raw_rssi = aircraft.get("rssi")

    if (
        isinstance(raw_rssi, bool)
        or not isinstance(raw_rssi, (int, float))
    ):
        LOGGER.warning("Selected aircraft has no numeric RSSI")
        return "IDLE\n"

    rssi = float(raw_rssi)

    if (
        not math.isfinite(rssi)
        or rssi < MIN_RSSI_DBFS
        or rssi > MAX_RSSI_DBFS
    ):
        LOGGER.warning("Selected aircraft has invalid RSSI: %r", raw_rssi)
        return "IDLE\n"

    return f"RSSI,{rssi:.1f}\n"

def read_device_responses(serial_port: SerialReader) -> None:
    """Drain and log complete response lines without blocking"""

    waiting = serial_port.in_waiting

    if waiting > 0:
        received = serial_port.read(waiting)
        _device_response_buffer.extend(received)

    while True:
        newline_index = _device_response_buffer.find(b"\n")

        if newline_index < 0:
            break

        raw_line = bytes(_device_response_buffer[:newline_index])
        del _device_response_buffer[:newline_index + 1]

        # Accept either LF or CRLF line endings
        raw_line = raw_line.rstrip(b"\r")

        if not raw_line:
            continue

        line = raw_line.decode("utf-8", errors="replace")
        LOGGER.info("Device: %s", line)

    # Protect against a malfunctioning device sending endless data
    if len(_device_response_buffer) > MAX_DEVICE_RESPONSE_BYTES:
        LOGGER.warning(
            "Discarding %d bytes of unterminated device output",
            len(_device_response_buffer)
        )
        _device_response_buffer.clear()

def open_serial_port() -> serial.Serial:
    """Open the Pusheen UART without hardware flow control."""

    serial_port = serial.Serial()
    serial_port.port = SERIAL_PORT
    serial_port.baudrate = BAUD
    serial_port.timeout = 0
    serial_port.write_timeout = 1
    serial_port.rts = False
    serial_port.dtr = False
    serial_port.exclusive = True
    serial_port.open()

    return serial_port

def main() -> None:
    logging.basicConfig(
        level=logging.INFO,
        format="%(asctime)s %(levelname)s %(message)s",
    )

    try:
        with open_serial_port() as serial_port:
            LOGGER.info("Connected to %s at %d-baud", SERIAL_PORT, BAUD)

            time.sleep(DEVICE_BOOT_SECONDS)

            next_command_at = time.monotonic()

            while True:
                read_device_responses(serial_port)

                now = time.monotonic()

                if now >= next_command_at:
                    aircraft = load_aircraft()
                    strongest = select_strongest_aircraft(aircraft)
                    command = format_command(strongest)
                    encoded_command = command.encode("ascii")

                    bytes_written = serial_port.write(encoded_command)

                    if bytes_written != len(encoded_command):
                        LOGGER.warning(
                            "Only wrote %d of %d command bytes",
                            bytes_written,
                            len(encoded_command)
                        )

                    LOGGER.info("Sent: %s", command.rstrip())
                    next_command_at = now + COMMAND_INTERVAL_SECONDS

                time.sleep(RESPONSE_POLL_SECONDS)

    except KeyboardInterrupt:
        LOGGER.info("ADSB-Cat bridge stopped")

    except (serial.SerialException, OSError) as e:
        LOGGER.error("Serial connection failed: %s", e)
        raise SystemExit(1)

if __name__ == "__main__":
    main()