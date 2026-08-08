#!/usr/bin/env bash

set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ENVIRONMENT="pusheen"
FIRMWARE="${PROJECT_ROOT}/.pio/build/${ENVIRONMENT}/firmware.bin"
REMOTE_HOST="eggpi"
REMOTE_FIRMWARE="/home/pi/ADSB-Cat.bin"
REMOTE_ESPTOOL="/home/pi/.venvs/adsb-cat/bin/esptool.py"
REMOTE_PYTHON="/home/pi/.venvs/adsb-cat/bin/python"
SERIAL_PORT="/dev/serial/by-id/usb-FTDI_FT232R_USB_UART_A5069RR4-if00-port0"
EXPECTED_MAC="8c:aa:b5:56:ec:e4"

find_pio() {
  if [[ -x "${HOME}/.platformio/penv/bin/pio" ]]; then
    printf '%s\n' "${HOME}/.platformio/penv/bin/pio"
  elif [[ -x "${HOME}/.local/bin/pio" ]]; then
    printf '%s\n' "${HOME}/.local/bin/pio"
  else
    printf 'PlatformIO was not found.\n' >&2
    return 1
  fi
}

build() {
  local pio
  pio="$(find_pio)"
  "${pio}" run --project-dir "${PROJECT_ROOT}" -e "${ENVIRONMENT}"
  shasum -a 256 "${FIRMWARE}"
}

stage() {
  local local_hash remote_hash
  build
  local_hash="$(shasum -a 256 "${FIRMWARE}" | awk '{print $1}')"
  scp "${FIRMWARE}" "${REMOTE_HOST}:${REMOTE_FIRMWARE}"
  remote_hash="$(ssh "${REMOTE_HOST}" "sha256sum '${REMOTE_FIRMWARE}'" | awk '{print $1}')"

  if [[ "${local_hash}" != "${remote_hash}" ]]; then
    printf 'Checksum mismatch after staging firmware.\n' >&2
    return 1
  fi

  printf 'Staged %s on %s (%s).\n' "${REMOTE_FIRMWARE}" "${REMOTE_HOST}" "${local_hash}"
}

flash() {
  local confirmation chip_info
  stage

  if ssh "${REMOTE_HOST}" "fuser '${SERIAL_PORT}' >/dev/null 2>&1"; then
    printf 'Refusing to flash: the serial port is currently in use.\n' >&2
    return 1
  fi

  printf 'This will replace the firmware currently running on the Pusheen lamp.\n'
  printf 'Type FLASH ADSB-CAT to continue: '
  read -r confirmation
  if [[ "${confirmation}" != "FLASH ADSB-CAT" ]]; then
    printf 'Flash cancelled.\n'
    return 1
  fi

  chip_info="$(ssh "${REMOTE_HOST}" "'${REMOTE_ESPTOOL}' --chip esp8266 --port '${SERIAL_PORT}' chip_id")"
  printf '%s\n' "${chip_info}"
  if [[ "${chip_info}" != *"MAC: ${EXPECTED_MAC}"* ]]; then
    printf 'Refusing to flash: expected ESP8266 MAC %s.\n' "${EXPECTED_MAC}" >&2
    return 1
  fi

  ssh "${REMOTE_HOST}" \
    "'${REMOTE_ESPTOOL}' --chip esp8266 --port '${SERIAL_PORT}' --baud 460800 write_flash --flash_mode dio --flash_freq 40m --flash_size 4MB 0x0 '${REMOTE_FIRMWARE}'"
}

monitor() {
  printf 'Opening the remote serial monitor. Press Control-] to exit.\n'
  ssh -t "${REMOTE_HOST}" \
    "'${REMOTE_PYTHON}' -m serial.tools.miniterm '${SERIAL_PORT}' 115200 --rts 0 --dtr 0 -e"
}

usage() {
  printf 'Usage: %s {build|stage|flash|monitor}\n' "${0##*/}"
}

case "${1:-}" in
  build)
    build
    ;;
  stage)
    stage
    ;;
  flash)
    flash
    ;;
  monitor)
    monitor
    ;;
  *)
    usage >&2
    exit 2
    ;;
esac
