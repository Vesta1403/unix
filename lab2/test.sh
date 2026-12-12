#!/bin/sh
# test.sh — проверка конкурентного контейнера
# Запуск: ./test.sh [1|10|50|all]

set -u

IMAGE="concurrent-lab"
VOLUME="shared_vol"
BASE_NAME="lab"
DIR="/shared"

# --- Утилиты ---

log()  { printf '\n=== %s ===\n' "$*"; }
ok()   { printf '  [OK]   %s\n' "$*"; }
fail() { printf '  [FAIL] %s\n' "$*" >&2; FAILS=$((FAILS + 1)); }
info() { printf '  ...    %s\n' "$*"; }

FAILS=0

# Убрать все тестовые контейнеры
cleanup_containers() {
    ids=$(docker ps -aq --filter "name=^${BASE_NAME}" 2>/dev/null || true)
    [ -n "$ids" ] && docker rm -f $ids >/dev/null 2>&1 || true
}

# Очистить том (кроме .lock — его * не матчит)
cleanup_volume() {
    docker run --rm -v "$VOLUME:$DIR" alpine sh -c "rm -f $DIR/*" >/dev/null 2>&1 || true
}

# --- Проверки ---

check_image() {
    log "Проверка образа"
    if docker image inspect "$IMAGE" >/dev/null 2>&1; then
        ok "образ '$IMAGE' существует"
    else
        fail "образ '$IMAGE' не найден — выполни 'docker build -t $IMAGE .'"
        exit 1
    fi
}

check_volume() {
    log "Проверка тома"
    if ! docker volume inspect "$VOLUME" >/dev/null 2>&1; then
        info "том '$VOLUME' не найден, создаю"
        docker volume create "$VOLUME" >/dev/null
    fi
    ok "том '$VOLUME' готов"
}

# Проверка: запустить N контейнеров, дать поработать, проверить инварианты
run_test() {
    n=$1
    log "Тест: $n контейнер(ов)"

    cleanup_containers
    cleanup_volume

    info "запускаю $n контейнер(ов)..."
    i=1
    while [ "$i" -le "$n" ]; do
        if ! docker run -d --name "${BASE_NAME}${i}" -v "$VOLUME:$DIR" "$IMAGE" >/dev/null; then
            fail "не удалось запустить ${BASE_NAME}${i}"
            cleanup_containers; return
        fi
        i=$((i + 1))
    done

    # Выбираем живой контейнер-читатель (быстро: docker exec вместо docker run)
    reader=$(docker ps --filter "name=^${BASE_NAME}" --format '{{.Names}}' | head -1)
    if [ -z "$reader" ]; then
        fail "нет запущенных контейнеров для чтения"
        cleanup_containers; cleanup_volume; return
    fi

    # 10 секунд сэмплирования — каждые 0.2 с снимаем состояние тома одним exec'ом
    info "наблюдаю 10 секунд (сэмплирование через $reader)..."
    samples="/tmp/lab_samples.$$"
    : > "$samples"
    end=$(( $(date +%s) + 10 ))
    while [ "$(date +%s)" -lt "$end" ]; do
        docker exec "$reader" sh -c '
            for f in /shared/*; do
                case "$f" in */.lock) continue;; esac
                [ -f "$f" ] || continue
                c=$(cat "$f" 2>/dev/null) || continue
                [ -n "$c" ] && printf "%s|%s\n" "$(basename "$f")" "$c"
            done
        ' >> "$samples" 2>/dev/null || true
        sleep 0.2 2>/dev/null || sleep 1
    done

    # 1. Все контейнеры живы
    running=$(docker ps --filter "name=^${BASE_NAME}" --format '{{.Names}}' | wc -l)
    if [ "$running" -eq "$n" ]; then
        ok "все $n контейнеров работают (Up)"
    else
        fail "работают только $running из $n"
        docker ps -a --filter "name=^${BASE_NAME}" --format '  {{.Names}}: {{.Status}}' >&2
    fi

    # 2. Были наблюдения
    if [ ! -s "$samples" ]; then
        fail "за 10 секунд не прочитано ни одного файла"
        rm -f "$samples"; cleanup_containers; cleanup_volume; return
    fi
    ok "собрано $(wc -l < "$samples") наблюдений"

    # 3. Формат ID:counter
    bad=$(awk -F'|' 'NF!=2 || $2 !~ /^[^:]+:[0-9]+$/' "$samples" | head -3)
    if [ -z "$bad" ]; then
        ok "все записи в формате ID:counter"
    else
        fail "некорректный формат (примеры):"; printf '%s\n' "$bad" | sed 's/^/         /' >&2
    fi

    # 4. Имена файлов — только цифры
    badnames=$(cut -d'|' -f1 "$samples" | sort -u | grep -vE '^[0-9]{3,}$' || true)
    if [ -z "$badnames" ]; then
        ok "все имена файлов числовые (NNN)"
    else
        fail "некорректные имена: $badnames"
    fi

    # 5. Монотонность counter для каждого ID (откат = баг: counter сбросился)
    rollbacks=$(awk -F'|' '
        {
            split($2, a, ":"); id = a[1]; ctr = a[2] + 0
            if ((id in last) && ctr < last[id]) print "  ID " id ": " last[id] " -> " ctr
            if (!(id in last) || ctr > last[id]) last[id] = ctr
        }
    ' "$samples" | sort -u | head -3)
    if [ -z "$rollbacks" ]; then
        ok "counter'ы для каждого ID монотонно растут"
    else
        fail "откаты counter (баг):"; printf '%s\n' "$rollbacks" >&2
    fi

    # 6. Уникальных ID = N
    ids=$(cut -d'|' -f2 "$samples" | cut -d: -f1 | sort -u | wc -l)
    if [ "$ids" -eq "$n" ]; then
        ok "уникальных ID: $ids (= числу контейнеров)"
    else
        fail "уникальных ID: $ids (ожидалось $n)"
    fi

        # 7. Один ID:counter — ровно одно имя файла (повторы наблюдений схлопываем)
    dups=$(sort -u "$samples" | awk -F'|' '
        {
            if ($2 in fname && fname[$2] != $1)
                print "  ID:counter " $2 " в файлах " fname[$2] " и " $1
            fname[$2] = $1
        }
    ' | head -3)
    if [ -z "$dups" ]; then
        ok "каждый ID:counter соответствует единственному файлу"
    else
        fail "один ID:counter в разных файлах (реальная гонка):"
        printf '%s\n' "$dups" >&2
    fi

    # 8. Посторонние файлы
    junk=$(docker run --rm -v "$VOLUME:$DIR" alpine sh -c \
        "ls -a $DIR | grep -v '^\\.\$' | grep -v '^\\.\\.\$' | grep -v '^\\.lock\$' | grep -vE '^[0-9]+\$'" 2>/dev/null || true)
    if [ -z "$junk" ]; then
        ok "нет посторонних файлов"
    else
        fail "посторонние файлы: $junk"
    fi

    # 9. Логи
    errs=$(docker logs "$reader" 2>&1 | grep -iE 'error|denied|cannot|permission' || true)
    if [ -z "$errs" ]; then
        ok "лог $reader без ошибок"
    else
        info "подозрительные строки в логе $reader:"; printf '%s\n' "$errs" | sed 's/^/         /'
    fi

    rm -f "$samples"
    cleanup_containers
    cleanup_volume
}



# --- main ---

MODE=${1:-all}

case "$MODE" in
    1)   check_image; check_volume; run_test 1 ;;
    10)  check_image; check_volume; run_test 10 ;;
    50)  check_image; check_volume; run_test 50 ;;
    all)
        check_image
        check_volume
        run_test 1
        run_test 10
        run_test 50
        ;;
    *)
        printf 'Использование: %s [1|10|50|all]\n' "$0" >&2
        exit 2
        ;;
esac

log "ИТОГО"
if [ "$FAILS" -eq 0 ]; then
    printf '  ВСЕ ПРОВЕРКИ ПРОЙДЕНЫ\n'
    exit 0
else
    printf '  ПРОВАЛОВ: %d\n' "$FAILS" >&2
    exit 1
fi