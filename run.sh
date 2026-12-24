#!/bin/sh
# Граница sh → YAML → SQL: скрипт читает .env и запускает docker compose
# (docker-compose.yml), который монтирует database/schema.sql и init-db.sh в контейнер.
set -eu

rootDir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$rootDir"
envFile=${ENV_FILE:-$rootDir/.env}

if [ ! -f "$envFile" ]; then
    echo "Не найден $envFile. Скопируйте .env.example в .env и задайте секреты." >&2
    exit 1
fi

readEnvValue()
{
    awk -v key="$1" '
        index($0, "=") && substr($0, 1, index($0, "=") - 1) == key {
            value = substr($0, index($0, "=") + 1)
        }
        END {
            quote = sprintf("%c", 34)
            apostrophe = sprintf("%c", 39)
            first = substr(value, 1, 1)
            last = substr(value, length(value), 1)
            if ((first == quote && last == quote) || (first == apostrophe && last == apostrophe))
                value = substr(value, 2, length(value) - 2)
            printf "%s", value
        }
    ' "$envFile"
}

for variable in POSTGRES_OWNER_PASSWORD APP_DB_PASSWORD; do
    configuredValue=$(readEnvValue "$variable")
    case "$configuredValue" in
        replace-*)
            echo "Замените примерные значения секретов в .env." >&2
            exit 1 ;;
    esac
done

compose()
{
    docker compose --env-file "$envFile" "$@"
}

usage()
{
    echo "Использование: ./run.sh [up|down|logs|ps|backup|restore файл.dump новая_база]" >&2
}

case "${1:-up}" in
    up)
        compose up -d
        compose exec -T db sh -c '
            attempt=0
            until pg_isready -h 127.0.0.1 -U "$POSTGRES_USER" -d "$POSTGRES_DB" >/dev/null 2>&1; do
                attempt=$((attempt + 1))
                [ "$attempt" -lt 60 ] || exit 1
                sleep 1
            done
            exec /docker-entrypoint-initdb.d/00-init.sh
        '
        compose ps ;;
    down)
        compose down ;;
    logs)
        compose logs -f db ;;
    ps)
        compose ps ;;
    backup)
        umask 077
        backupDir=${BACKUP_DIR:-$HOME/CryptoMathEducator/backups}
        mkdir -p "$backupDir"
        temporaryBackup=$(mktemp "$backupDir/$(date +%Y%m%d-%H%M%S)-XXXXXX")
        trap 'rm -f "$temporaryBackup"' EXIT HUP INT TERM
        compose exec -T db sh -c \
            'pg_dump -Fc -U "$POSTGRES_USER" -d "$POSTGRES_DB"' \
            > "$temporaryBackup"
        compose exec -T db pg_restore --list - < "$temporaryBackup" >/dev/null
        backupPath="$temporaryBackup.dump"
        mv "$temporaryBackup" "$backupPath"
        trap - EXIT HUP INT TERM
        echo "Резервная копия создана: $backupPath" ;;
    restore)
        if [ "$#" -ne 3 ]; then
            usage
            exit 1
        fi
        backupFile=$2
        newDatabase=$3
        if [ ! -r "$backupFile" ]; then
            echo "Не удаётся прочитать файл резервной копии." >&2
            exit 1
        fi
        case "$newDatabase" in
            [A-Za-z_]* ) ;;
            * ) echo "Имя базы должно начинаться с латинской буквы или _." >&2; exit 1 ;;
        esac
        case "$newDatabase" in
            *[!A-Za-z0-9_]* ) echo "В имени базы разрешены только латинские буквы, цифры и _." >&2; exit 1 ;;
        esac
        configuredDatabase=${POSTGRES_DB:-$(readEnvValue POSTGRES_DB)}
        configuredDatabase=${configuredDatabase:-cryptomath_educator}
        if [ "${#newDatabase}" -gt 63 ] || [ "$newDatabase" = "$configuredDatabase" ]; then
            echo "Укажите новое имя базы длиной не более 63 символов." >&2
            exit 1
        fi
        compose exec -T db pg_restore --list - < "$backupFile" >/dev/null
        existingDatabase=$(compose exec -T db psql -At -U cryptomath_owner -d "$configuredDatabase" \
            -c "SELECT 1 FROM pg_database WHERE datname = '$newDatabase'")
        if [ "$existingDatabase" = "1" ]; then
            echo "База с таким именем уже существует; восстановление остановлено." >&2
            exit 1
        fi
        compose exec -T db createdb -U cryptomath_owner --encoding=UTF8 \
            --template=template0 "$newDatabase"
        compose exec -T db pg_restore --single-transaction --no-owner --no-acl \
            -U cryptomath_owner -d "$newDatabase" - < "$backupFile"
        compose exec -T db psql --set=ON_ERROR_STOP=1 -U cryptomath_owner \
            -d "$newDatabase" -f /db/schema.sql
        compose exec -T db psql --set=ON_ERROR_STOP=1 -U cryptomath_owner \
            -d "$newDatabase" <<SQL
GRANT CONNECT ON DATABASE "$newDatabase" TO cryptomath_app;
GRANT USAGE ON SCHEMA public TO cryptomath_app;
GRANT SELECT, INSERT, UPDATE, DELETE ON ALL TABLES IN SCHEMA public TO cryptomath_app;
GRANT USAGE, SELECT ON ALL SEQUENCES IN SCHEMA public TO cryptomath_app;
ALTER DEFAULT PRIVILEGES FOR ROLE cryptomath_owner IN SCHEMA public
    GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO cryptomath_app;
ALTER DEFAULT PRIVILEGES FOR ROLE cryptomath_owner IN SCHEMA public
    GRANT USAGE, SELECT ON SEQUENCES TO cryptomath_app;
SQL
        echo "Данные восстановлены в новую базу: $newDatabase"
        echo "Чтобы переключить приложение, задайте POSTGRES_DB=$newDatabase в .env и запустите ./run.sh up." ;;
    *)
        usage
        exit 1 ;;
esac
