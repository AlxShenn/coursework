#!/bin/sh
set -eu

: "${APP_DB_PASSWORD:?APP_DB_PASSWORD must be set in the Compose environment}"

psql --set=ON_ERROR_STOP=1 --username "$POSTGRES_USER" --dbname "$POSTGRES_DB" \
    --file=/db/schema.sql

# Граница sh → SQL: переменные окружения из docker-compose.yml передаются в psql
# через \getenv, а SELECT format(...)\gexec выполняет сгенерированный CREATE ROLE.
psql --set=ON_ERROR_STOP=1 --username "$POSTGRES_USER" --dbname "$POSTGRES_DB" <<'SQL'
\getenv appDbPassword APP_DB_PASSWORD
\getenv dbName POSTGRES_DB
SELECT format('CREATE ROLE cryptomath_app LOGIN PASSWORD %L', :'appDbPassword')
WHERE NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname = 'cryptomath_app')
\gexec
ALTER ROLE cryptomath_app WITH LOGIN PASSWORD :'appDbPassword';
GRANT CONNECT ON DATABASE :"dbName" TO cryptomath_app;
GRANT USAGE ON SCHEMA public TO cryptomath_app;
GRANT SELECT, INSERT, UPDATE, DELETE ON ALL TABLES IN SCHEMA public TO cryptomath_app;
GRANT USAGE, SELECT ON ALL SEQUENCES IN SCHEMA public TO cryptomath_app;
ALTER DEFAULT PRIVILEGES FOR ROLE cryptomath_owner IN SCHEMA public
    GRANT SELECT, INSERT, UPDATE, DELETE ON TABLES TO cryptomath_app;
ALTER DEFAULT PRIVILEGES FOR ROLE cryptomath_owner IN SCHEMA public
    GRANT USAGE, SELECT ON SEQUENCES TO cryptomath_app;
SQL
