#!/bin/sh

SHARED_DIR="/shared"
LOCKFILE="$SHARED_DIR/.lock"

CONTAINER_ID=$(hostname)

FILE_COUNTER=0

exec 9>"$LOCKFILE"

while true; do
    CREATED_FILE=""
    flock -x 9

    i=1
    while true; do
        CANDIDATE=$(printf "%03d" "$i")
        FILE_PATH="$SHARED_DIR/$CANDIDATE"

        if [ ! -e "$FILE_PATH" ]; then
            FILE_COUNTER=$((FILE_COUNTER + 1))
            echo "${CONTAINER_ID}:${FILE_COUNTER}" > "$FILE_PATH"
            CREATED_FILE="$CANDIDATE"
            break
        fi
        i=$((i + 1))
    done

    flock -u 9

    if [ -n "$CREATED_FILE" ]; then
        sleep 1
        rm -f "$SHARED_DIR/$CREATED_FILE"
        sleep 1
    fi
done