#!/bin/sh

set -eu

APP=${1:-./temperature_monitor}
CONFIG=${2:-config/app.conf}
SENSOR_FILE=/tmp/temperature
LOG_FILE=/tmp/temperature_monitor.log

rm -f "$LOG_FILE"
printf '28000\n' > "$SENSOR_FILE"

# 后台模拟传感器，每 450ms 更新一次温度。
(
    for value in 31500 39800 40500 42000 39000 43000 35000; do
        sleep 0.45
        printf '%s\n' "$value" > "$SENSOR_FILE"
    done
) &
SIMULATOR_PID=$!

cleanup()
{
    kill "$SIMULATOR_PID" 2>/dev/null || true
    wait "$SIMULATOR_PID" 2>/dev/null || true
}

trap cleanup EXIT INT TERM

"$APP" -c "$CONFIG"

echo
echo "--- log file: $LOG_FILE ---"
cat "$LOG_FILE"

