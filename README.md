# CryptoMath Educator

Учебное настольное приложение на **C++17, Qt 6 Widgets и PostgreSQL** для изучения математических основ криптографии.

## Что умеет приложение

- Регистрация первого студента, вход по логину и паролю; отдельный единственный аккаунт преподавателя с одноразовым кодом настройки.
- Пароли хранятся как PBKDF2-HMAC-SHA-256: 16 байт случайной соли, 210 000 итераций, сравнивание хешей за постоянное время.
- Пять встроенных лекций в Markdown (в qt-ресурсах), импорт и экспорт `.md` для преподавателя.
- Тренажёр с пятью типами заданий: алгоритм Евклида, обратный элемент, быстрое возведение в степень, функция Эйлера и цепная дробь; ручной ввод и генерация по уровням 1–5, проверка ответа.
- Десять встроенных самопроверок и создание собственных тестов: ручные и случайные задания, до 20 вариантов, равномерное распределение вариантов между студентами, публикация, сдача и подробные результаты.
- Светло-зелёная тема интерфейса; математическое ядро тестируется без Qt.

## Языки и стыки между ними

В проекте несколько языков, и каждый отвечает за свой слой. Границы намеренно помечены комментариями в коде (`Граница ...`).

```text
[POSIX sh]  run.sh ──[YAML]──▶ docker-compose.yml ──[sh]──▶ init-db.sh
                                                              │
                                                              ▼ psql / SQL
[C++17]  src/cryptomath.cpp, src/exercise.cpp   (чистая математика, без Qt)
             ▲ вызовы solve()/validate()/check()
[C++17 + Qt6 Widgets]  src/main.cpp, authdialog.cpp, pages/*.cpp
             │ QSqlQuery / QPSQL (плагин QtSql)
             ▼
[C]      libpq ──▶ [PostgreSQL] ◀── SQL: database/schema.sql
             ▲
             │ PGPASSFILE (.ini + pgpass из connectionsettings.cpp)

[CMake]  CMakeLists.txt ──AUTORCC──▶ [XML] resources/resources.qrc
             │                          └──▶ [Markdown] resources/lectures/*.md
             ▼                                   │ QFile(":/lectures/algebra.md")
       исполняемый файл ─────────────────────────┘ → lesson.content_md → QTextBrowser
```

| Граница | Где в коде | Как связаны |
| --- | --- | --- |
| C++ ядро → C++/Qt GUI | `include/exercise.h`, `src/exercise.cpp`, `src/pages/practicepage.cpp` | `ExerciseRegistry` отдаёт `ExerciseStrategy` (чистый C++17); Qt-форма строит поля по `fields()` и передаёт ответ в `check()` |
| C++/Qt → SQL | `src/database.cpp`, `src/assessmentrepository.cpp`, `src/authservice.cpp`, `src/lessonrepository.cpp` | `QSqlDatabase::addDatabase("QPSQL")` → Qt-драйвер QPSQL → C-библиотека libpq → сервер PostgreSQL; таблицы заданы в `database/schema.sql` |
| C++ `std::map` → Qt JSON → SQL `JSONB` | `src/assessmentrepository.cpp` (`dataToJson`, `questionsToJson`, `readStoredQuestions`) | Условие задания хранится как `std::map<std::string,std::string>` (ExerciseData), сериализуется в `QJsonArray` и кладётся в колонку `assessment_variant.questions` типа `JSONB` |
| CMake → QRC → Markdown | `CMakeLists.txt`, `resources/resources.qrc`, `src/lessonrepository.cpp` | `CMAKE_AUTORCC` компилирует `.qrc` в бинарные ресурсы; `QFile(":/lectures/...")` читает их напрямую и загружает в `lesson` |
| C++/Qt → libpq (файл паролей) | `src/connectionsettings.cpp`, `src/main.cpp` | `ConnectionSettingsStore` пишет `pgpass` в формате `host:port:db:user:password` и выставляет `PGPASSFILE`; libpq читает его при подключении QPSQL |
| sh → YAML → SQL | `run.sh`, `docker-compose.yml`, `init-db.sh`, `database/schema.sql` | `run.sh` запускает `docker compose`, контейнер выполняет `init-db.sh`, тот применяет `schema.sql` и создаёт роль `cryptomath_app` |

Пример полного пути одного действия (студент сдаёт тест):

1. `AssessmentPage::startSelectedTest()` (`src/pages/assessmentpage.cpp`) — C++/Qt: читает выбранную строку таблицы.
2. `AssessmentRepository::start()` (`src/assessmentrepository.cpp`) — C++/Qt: через `QSqlQuery` выполняет `SELECT ... FOR UPDATE OF a` и подбирает вариант.
3. QPSQL → libpq → PostgreSQL выполняет SQL из `database/schema.sql`: строки из `test_assignment`, `assessment_variant`, `assessment_attempt`, `assessment_answer`.
4. Ответы проверяются чистым C++-ядром `ExerciseStrategy::check()`, а результат снова записывается в PostgreSQL и показывается в Qt-диалоге.

## Структура

```text
CMakeLists.txt       сборка приложения и тестов
include/             заголовки ядра, сервисов и страниц GUI
src/                 Qt-приложение, работа с БД и математическое ядро
src/pages/           обзор, лекции, практика, тестирование
resources/           Qt-ресурсы и пять глав теории в Markdown
database/schema.sql  схема PostgreSQL
tests/               проверки математического ядра
init-db.sh, run.sh, docker-compose.yml  запуск и инициализация БД
```

## Сборка

Нужны CMake 3.21+, компилятор C++17, Qt 6.6 или новее с модулями `Core`, `Widgets`, `Sql`, Qt-драйвер PostgreSQL `QPSQL` и клиентская библиотека `libpq`. Драйвер и библиотеки должны соответствовать версии и разрядности активного Qt Kit.

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH="/путь/к/Qt/6.6"
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

Математическое ядро можно проверить и без Qt:

```sh
g++ -std=c++17 -Iinclude src/cryptomath.cpp src/exercise.cpp tests/test_cryptomath.cpp -o /tmp/cryptomath_tests
/tmp/cryptomath_tests
```

Исполняемый файл создаётся в `build/` (на Windows многоконфигурационный генератор может поместить его в `build/Release/`). Проект можно открыть в Qt Creator через `CMakeLists.txt`.

## Настройка PostgreSQL

Создайте отдельную роль для приложения и базу с кодировкой UTF-8. Например, выполните команды от администратора PostgreSQL; задайте собственный пароль вместо примера:

```sql
CREATE ROLE cryptomath_app LOGIN PASSWORD 'replace-with-a-strong-password';
CREATE DATABASE cryptomath_educator OWNER cryptomath_app ENCODING 'UTF8';
```

`CREATE DATABASE` выполняйте отдельной командой вне транзакции. Затем подключитесь к базе `cryptomath_educator` как `cryptomath_app` и выполните `database/schema.sql`:

```sh
psql -U cryptomath_app -d cryptomath_educator -f database/schema.sql
```

Скрипт создаёт таблицы `app_user`, `lesson`, `assessment_test`, `assessment_variant`, `test_assignment`, `assessment_attempt`, `assessment_answer` и не очищает существующие данные. Повторный запуск безопасен (`IF NOT EXISTS`, `ON CONFLICT`).

Для запуска через Docker задайте секреты в `.env` (на основе переменных `POSTGRES_OWNER_PASSWORD`, `APP_DB_PASSWORD`, при необходимости `POSTGRES_DB`, `POSTGRES_HOST_PORT`) и выполните `./run.sh up`.

При запуске приложение читает переменные окружения:

| Переменная | Значение по умолчанию | Назначение |
| --- | --- | --- |
| `PGHOST` | `localhost` | адрес PostgreSQL |
| `PGPORT` | `5432` | TCP-порт |
| `PGDATABASE` | `cryptomath_educator` | имя базы |
| `PGUSER` | `cryptomath_app` | роль PostgreSQL |
| `PGPASSWORD` | не задана | необязательный пароль подключения |
| `CRYPTOMATH_ADMIN_SETUP_TOKEN` | не задан | одноразовый код для создания первого преподавателя |

Настройте эти переменные в окружении запуска Qt Creator. Для постоянного хранения пароля предпочтителен файл `pgpass` вне репозитория; не добавляйте пароль или локальные секреты в Git. Если Qt сообщает, что не может загрузить QPSQL, проверьте наличие плагина `qsqlpsql` в каталоге `plugins/sqldrivers` активного Qt Kit и доступность совместимого `libpq` в `PATH` (`QT_DEBUG_PLUGINS=1` для диагностики).

## Ограничения учебного варианта

Входные операнды ограничены диапазоном `0…1 000 000 000`. Для алгоритма Евклида нулевые одновременно A и B недопустимы; для обратного элемента требуется `НОД(A,N)=1`; для модульных операций и функции Эйлера `N ≥ 2`. Умножение по модулю реализовано без `__int128`, чтобы решение оставалось переносимым.

## Анализ происхождения кода

Методика проверки, оценка доли сгенерированного кода и список устранённых «маркеров» описаны в [docs/ai-detection-audit.md](docs/ai-detection-audit.md).
