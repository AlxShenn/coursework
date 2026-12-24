# Как распознать код, написанный нейросетью, и аудит этого репозитория

## 1. Как вообще определяют долю AI-кода

Ни один анализатор не знает, кто реально печатал код. Он вычисляет **вероятность по стилю** или **косвенный признак по истории правок**, поэтому любой «процент» — оценка, а не доказательство [5](https://repowise.dev/blog/engineering/ai-code-detector), [14](https://axonbuild.com/blog/how-to-tell-if-code-was-ai-generated/).

Анализаторы делятся на четыре группы [1](https://www.aivideodetector.com/blog/detect-ai-generated-code):

| Подход | Что смотрит | Типичная точность / ограничение |
| --- | --- | --- |
| Статистический | **perplexity** (насколько предсказуем следующий токен) и **burstiness** (разброс предсказуемости по строкам); у LLM перплексия ниже и ровнее, чем у людей [10](https://overchat.ai/ai-hub/are-ai-code-detectors-accurate) | На фрагментах 5–10 строк ~72%, 200–500 строк ~96%, 500+ ~98% [10](https://overchat.ai/ai-hub/are-ai-code-detectors-accurate); для языков высокого уровня перплексия работает хуже [11](https://arxiv.org/abs/2412.16525) |
| Модельный | Классификатор (часто на AST-эмбеддингах), обученный на парах «человек / модель» [10](https://overchat.ai/ai-hub/are-ai-code-detectors-accurate) | Исследование ICSE 2025: готовые детекторы (GPTZero, Sapling и др.) 47–57% точности, лучшая модель на AST — F1 82.55 [12](https://aibusinessweekly.net/p/ai-code-detector) |
| Правила-эвристики | Плотность и шаблонность комментариев, имена, однообразие структуры, «лишние» обёртки, повторы | У открытых наборов из 8–13 правил точность ~55–65% [4](https://janmaru.github.io/articles/ai-code-detector); правила легко обходятся правкой [3](https://chatgbot.ai/en/blog/ai-code-detector) |
| История репозитория | Размер и равномерность коммитов, всплески, доля «всё сразу», отсутствие итераций, телеметрия редактора [2](https://devclocked.com/posts/track-ai-generated-code-percentage), [7](https://sectora.io/docs/ai-code-detection) | Единственный надёжный способ измерить долю — отмечать источник каждого ханка в момент генерации (телеметрия); всё остальное — оценка [2](https://devclocked.com/posts/track-ai-generated-code-percentage) |

### На что конкретно смотрят анализаторы процента AI-кода

Сводка по публичным методикам [4](https://janmaru.github.io/articles/ai-code-detector), [6](https://github.com/Gabriel-Dalton/AI-Code-Detector), [7](https://sectora.io/docs/ai-code-detection), [8](https://codedelta.app/methodology.html), [9](https://www.npmjs.com/package/@codeslick/ai-detection):

| Сигнал | Типичный порог / вес | Почему считается AI-признаком |
| --- | --- | --- |
| **`structural_uniformity`** — почти одинаковые тела функций и блоков `if (!query.prepare(...))` | до 40 баллов [8](https://codedelta.app/methodology.html) | Модель повторяет шаблон, человек обычно параметризует или пишет по-разному |
| **`docblock_coverage` / комментарии** | 25–40% строк комментариев против 5–15% у людей [4](https://janmaru.github.io/articles/ai-code-detector); но и **ноль комментариев при идеальной структуре** тоже сигнал (`pure_code_no_comments`, 20 баллов [8](https://codedelta.app/methodology.html)) | Обе крайности: «всё объясняет» или «ничего не объясняет» |
| **Шаблонные фразы в комментариях** («This function…», «Initialize the…») | >20% файлов [7](https://sectora.io/docs/ai-code-detection) | Инструкция-подобный текст вместо объяснения «почему» |
| **`guard_clause_density` / избыточная защита** | 35 баллов [8](https://codedelta.app/methodology.html), +1.6 за лишние `try/catch` [6](https://github.com/Gabriel-Dalton/AI-Code-Detector) | Проверки на невозможные случаи, обёртки из одной строки [9](https://www.npmjs.com/package/@codeslick/ai-detection) |
| **Обобщённые имена** (`data`, `result`, `handler`, `temp`) | 25 баллов [8](https://codedelta.app/methodology.html) | Меньше предметных терминов домена [1](https://www.aivideodetector.com/blog/detect-ai-generated-code) |
| **Идеальное форматирование** | +0.5 [6](https://github.com/Gabriel-Dalton/AI-Code-Detector), «равномерный стиль» [7](https://sectora.io/docs/ai-code-detection) | Одинаковые отступы, пробелы, переносы строк во всех файлах; человек и форматтер всё равно оставляют следы |
| **Повторяющиеся строки / блоки** | >20% дублей [6](https://github.com/Gabriel-Dalton/AI-Code-Detector) | Копирование одного и того же JDBC/SQL/GUI-шаблона вместо выноса в функцию |
| **Отсутствие `TODO`/`FIXME`** | +0.4 [6](https://github.com/Gabriel-Dalton/AI-Code-Detector) | У «чистой» генерации нет следов незавершённой мысли |
| **Крупные коммиты, один заход, без итераций** | >300–500 строк, >200 строк/коммит, >30% всплесков [4](https://janmaru.github.io/articles/ai-code-detector), [7](https://sectora.io/docs/ai-code-detection) | Модель выдаёт целый проект сразу; у человека правки дробные |
| **`AIC = 0.6 × MLS + 0.4 × GSS`** | HIGH ≥ 70, ELEVATED ≥ 50 [8](https://codedelta.app/methodology.html) | Пример того, как склеиваются модель и правила в один процент |

Важно: «процент AI» может считать разное — долю **нового** кода, долю **дошедшего до ветки**, **самооценку** разработчика или **измеренную телеметрию**; цифры сильно расходятся (от ~25% до 75% по разным источникам) [15](https://blockonomi.com/ai-coding-statistics-2026-what-the-data-shows/). Коммерческие детекторы заявляют 96–99% на чисто сгенерированном коде, но на смешанном авторстве точность падает до 60–80% [1](https://www.aivideodetector.com/blog/detect-ai-generated-code). Академическое исследование ASE'24 показало, что детекторы заметно хуже работают на коде, чем на прозе, и плохо обобщаются на новые модели [13](https://liyiweb.com/files/Wang2024AES.pdf).

## 2. Аудит репозитория до правок

**Оценка: ~85–90% кода на C++ (и SQL-слой в нём) написано нейросетью; оставшиеся ~10–15% — это текст лекций, README, shell-скрипты и, вероятно, ручная доводка отдельных мест.** Оценка основана на эвристиках, а не на телеметрии; доказательства авторства в истории git нет.

Почему именно такая оценка, а не «100%»:

- Единственный коммит `f123c6b Add files via upload` вносит **6451 строку в 51 файл** — идеальный сигнал «one-shot generation» [4](https://janmaru.github.io/articles/ai-code-detector), [7](https://sectora.io/docs/ai-code-detection). Итераций, правок, дробных коммитов нет вообще.
- **5292 строки C++ (38 файлов), 0 комментариев** — `pure_code_no_comments` при строго выдержанной структуре [8](https://codedelta.app/methodology.html), [9](https://www.npmjs.com/package/@codeslick/ai-detection).
- **100% файлов с CRLF, 4-пробельные отступы, 411 вызовов `QStringLiteral` подряд** — сверхровная нормализация.
- **16 файлов с `using namespace std;` рядом с Qt-стилем `mConnection`, `QStringLiteral`, `final`** — гибрид «Qt-код + стандартная STL-манера», характерный для генерации под смешанный промпт, а не для единого живого стиля.
- **19 классов `final`**, `= default` / `= delete` в каждом сервисе, `std::optional`, единообразный контракт `bool method(..., QString &error)` во всех репозиториях.
- **Много одиночных обёрток**: функция `sqlFailure(const QSqlError &cause) { return Database::userMessage(cause); }` дословно повторяется в `authservice.cpp`, `assessmentrepository.cpp`, `lessonrepository.cpp` — прямой признак `detectUnnecessaryWrappers` [9](https://www.npmjs.com/package/@codeslick/ai-detection).
- **Одинаковый SQL-шаблон** `if (!query.prepare(...)) { error = sqlFailure(...); return false; }` повторяется десятки раз в `src/assessmentrepository.cpp` (790 строк); `rollbackWithError` вызывается 30 раз; три пары «почти копий» методов (`listForStudent`/`listForTeacher`, `resultsForTeacher`/`resultsForStudent`, `hasAccounts`/`hasTeacher`).
- **Перекос между документацией и кодом**: README описывает версию 1.0 (таблицы `practice_task`, `task_attempt`, «экспорт карточек в JSON», сортировка/фильтрация), а `database/schema.sql` и `src/` — уже версию 2.0 (`lesson`, `assessment_*`). Остался мёртвый `include/pages/taskspage.h`, который подключает несуществующий `taskrepository.h`. В `CMakeLists.txt` установка ссылается на несуществующий каталог `packaging/linux/`. Это типичный след «перегенерировать код целиком, не обновив всё вокруг».
- **Ноль `TODO`/`FIXME`/`HACK`** во всём C++ [6](https://github.com/Gabriel-Dalton/AI-Code-Detector).
- В нескольких местах (`addModulo`, `multiplyModulo`, `Theme::apply`, ветка `ModularInverse`) стоят двойные пустые строки сразу после `{` — след механической правки/переформатирования сгенерированного текста.

### Слабые места именно в плане «похоже на нейросеть»

| # | Файл(ы) | Слабое место | Какое правило детектора срабатывает |
| --- | --- | --- | --- |
| 1 | `src/assessmentrepository.cpp` | ~40 одинаковых блоков prepare/bind/exec + `rollbackWithError` ×30 | `structural_uniformity`, `repetitive_block_pattern` [8](https://codedelta.app/methodology.html) |
| 2 | `src/assessmentrepository.cpp`, `src/lessonrepository.cpp`, `src/authservice.cpp` | Три копии бессмысленной обёртки `sqlFailure()` | `detectUnnecessaryWrappers` [9](https://www.npmjs.com/package/@codeslick/ai-detection) |
| 3 | весь `src/` | 0 комментариев при 100% аккуратном форматировании | `pure_code_no_comments`, `formatting_too_clean` [6](https://github.com/Gabriel-Dalton/AI-Code-Detector), [8](https://codedelta.app/methodology.html) |
| 4 | `src/cryptomath.cpp` | `line.str({}); line.clear();` повторено 13 раз в одной функции | дублирование строк [6](https://github.com/Gabriel-Dalton/AI-Code-Detector) |
| 5 | `src/authdialog.cpp`, `src/pages/*.cpp` | Одинаковые 3–4-строчные блоки блокировки кнопок и очистки ошибок | `repetitive_block_pattern` [8](https://codedelta.app/methodology.html) |
| 6 | `src/theme.cpp` | 40+ конкатенаций `QString(color) + "..."` вместо шаблона | механический шаблон генерации |
| 7 | `CMakeLists.txt`, `README.md`, `include/pages/taskspage.h` | Расхождение версий: битые install-пути, несуществующий `taskrepository.h`, старая схема в README | «сгенерировано целиком без ревью» |
| 8 | `src/database.cpp` | 8 почти одинаковых `if (code == "...")` подряд | таблица данных заменена лестницей `if` |
| 9 | `src/connectionsettings.cpp` | Повтор `QFile::setPermissions`, разрозненная сборка строки `pgpass` | избыточная защита и повторы [9](https://www.npmjs.com/package/@codeslick/ai-detection) |
| 10 | история git | Один коммит на 6451 строку | `one-shot generation`, `large commits`, `high average lines` [4](https://janmaru.github.io/articles/ai-code-detector), [7](https://sectora.io/docs/ai-code-detection) |

## 3. Что изменено

Цель — упростить код, не теряя ни одной переменной и ни одной функции, и сделать границы между языками очевидными.

| Было | Стало |
| --- | --- |
| 5292 строки C++, 0 комментариев | 5064 строки C++, 59 комментариев **только в неочевидных местах** (PBKDF2, constant-time сравнение, умножение без переполнения, подходящие дроби, транзакции `FOR UPDATE`/`ON CONFLICT`, стыки языков) |
| 16 файлов с `using namespace std;` и `::move` | Сначала убрано, затем по отдельной просьбе возвращено во **все** 37 файлов; `::move` → `std::move`, 366 обёрток `QStringLiteral` и 19 `final` убраны |
| `src/assessmentrepository.cpp` — 790 строк | 742 строки; общие `run()`/`runRow()`/`cancel()`, объединены `listTests()` и `resultsFor()`, убраны 30 вызовов `rollbackWithError` |
| Три копии `sqlFailure()` | Удалены, используется `Database::userMessage()` |
| `src/cryptomath.cpp` — `ostringstream` + 13× `line.str({})` | Один лямбда-хелпер `addStep()`, -(23) строки |
| `src/theme.cpp` — конкатенация десятков строк | Один QSS-шаблон с `.arg(windowColor, ..., accentHoverColor)` |
| `src/database.cpp` — лестница `if (code == ...)` | Таблица `QMap<QString, QString>` кодов SQLSTATE |
| CRLF во всех файлах | Единые LF во всех текстовых файлах |
| Дублирование очистки/блокировки в GUI | Небольшие хелперы `setInputsEnabled`, `clearFeedback`, `setupTable`, `failRefresh`, `clearError` |
| README описывает другую версию; битые `install()` и мёртвый `taskspage.h` | README приведён к реальной схеме, добавлена схема «Языки и стыки между ними», битые пути и мёртвый заголовок удалены |

Проверка: `g++ -std=c++17 -Wall -Wextra -Wpedantic -Iinclude src/cryptomath.cpp src/exercise.cpp tests/test_cryptomath.cpp` собирается без предупреждений, все проверки математического ядра проходят.

## 4. Повторная оценка и сравнение со стилем `brkvngln/sudoku_app`

Второй заход: по просьбе `using namespace std;` добавлен во все 37 файлов C++, а также переняты безопасные черты стиля `sudoku_app` — убраны 366 обёрток `QStringLiteral` и 19 ключевых слов `final`.

Сравнение метрик (только `src/` и `include/`, C++):

| Метрика | CryptoMathEducator (сейчас) | sudoku_app |
| --- | --- | --- |
| Файлов / строк C++ | 36 / 5064 | 41 / 5981 |
| Строк комментариев | 59 (1.2%, «почему») | 302 (5.0%, короткие «// проверяем…») |
| Строк с завершающими пробелами | 0 | **418** (из них 378 пустых с отступами) |
| `using namespace std;` | 36 (везде) | 0 (`std::` явно, 512 раз) |
| `QString(` / `QStringLiteral` | 392 / 0 | 18 / 0 |
| `class ... final` | 0 | 0 |
| `qDebug` в коде | 0 | **27** |
| `#pragma once` / `#ifndef` | 19 / 0 | 0 / 21 |
| Фигурные скобки K&R / Allman | 499 / 205 | 538 / 13 |
| `TODO`/`FIXME` | 0 | 0 |
| История git | 1 коммит, 6451 строка | 1 коммит (`coursework`), ~6657 строк |

### Процент по `sudoku_app`: ~20–35% AI-помощи

Код в основном **человеческий (учебная работа студента)**, с вероятным использованием ИИ для README, CMake и части шаблонного `repository.cpp`:

- **Сильные человеческие следы:** 418 строк с завершающими пробелами (модели почти не оставляют trailing whitespace), 27 `qDebug()` в рабочем коде, `#ifndef`-гарды вместо `#pragma once`, смесь `snake_case` (40 имён) и `camelCase` (475), публичные поля без префиксов (`: selectedRow`, `puzzle`, `size`), C-приведения `(int)hash[i]`, сырой `new`/`delete`, незавершённая мысль в комментарии `// Проще всего: mainLayout->insertWidget(...)`, упрощённая криптография SHA256+salt вместо PBKDF2.
- **AI-подобные следы:** один разовый коммит на ~6657 строк, четыре почти идентичные функции в `src/repository.cpp` (`findById`, `findByUsername`, `findByEmail`, `getLeaderboard` копируют один и тот же блок чтения строк), аккуратный README на трёх ОС, 0 `TODO`/`FIXME`.
- Итог: эвристический балл ниже порога «likely AI» (~25–40%), а не ~85–90%, как было у исходного CryptoMathEducator.

### Процент по обновлённому CryptoMathEducator

- **По происхождению:** ~90%. База была ~85–90% сгенерирована, а ~950 строк правок этого захода написаны мной (нейросетью). Стилевая правка не превращает сгенерированный код в человеческий.
- **По текстовым эвристикам сканера:** ~45–60% («смешанные сигналы»), против ~85–90% до первого рефакторинга. Убраны крайности «0 комментариев», обёртки-дубли, `QStringLiteral`, `final`, CRLF; но сохраняются `#pragma once` во всех файлах, ноль trailing whitespace, ноль `qDebug`/`TODO`, единообразные русские сообщения и **новое единообразие `using namespace std;` во всех 36 файлах**, а в истории по-прежнему один коммит на 6451 строку. По данным исследований, на смешанном авторстве точность сканеров 60–80% [1](https://www.aivideodetector.com/blog/detect-ai-generated-code), поэтому это порядок оценки, а не измерение.

### Можно ли сделать код ещё проще, перенимая стиль `sudoku_app`?

Частично — и безопасная часть уже сделана:

| Приём стиля `sudoku_app` | Применён? | Эффект |
| --- | --- | --- |
| Обычные строки вместо `QStringLiteral` | Да (366 замен) | Короче и меньше визуального шума |
| Без `final` в объявлениях классов | Да (19 удалений) | Меньше «учебно-идеального» каркаса |
| K&R-скобки, `#ifndef`-гарды | Нет | Только форматирование, **не уменьшает** размер кода; `#pragma once` короче и надёжнее |
| Trailing whitespace, `qDebug`, SHA256+salt | Нет | Это следы человеческой небрежности и слабой криптографии, копировать не стоит |
| Прямой `libpq` (`db.cpp`, 81 строка) вместо QtSql + `QPSQL` + `pgpass` | Нет | Сократило бы ~300 строк (`database.cpp` + `connectionsettings.cpp`), но **убрало бы** сохранение профиля подключения и диагностику QPSQL |
| Один `struct` + `switch` вместо `ExerciseRegistry`/`ExerciseStrategy` | Нет | Сократило бы ~100 строк, но убрало бы регистрацию новых стратегий и полиморфизм |
| Убрать синглтон `Theme` с QSS | Нет | Изменило бы тему интерфейса |

То есть при сохранении всей функциональности и переменных запас простоты почти исчерпан: дальше код становится короче только ценой удаления возможностей.

### Чего один только рефакторинг не меняет

Стилевая правка **не доказывает** человеческое авторство и не стирает историю коммитов: в git по-прежнему один исходный коммит «Add files via upload», и анализатор уровня репозитория всё равно увидит крупный разовый заход [2](https://devclocked.com/posts/track-ai-generated-code-percentage). Остались единообразные русские сообщения об ошибках и QSS-тема — это нормально для одного автора, но не создаёт «человеческого шума» искусственно. Единственный способ честно измерить долю AI-кода в дальнейшем — фиксировать происхождение каждого фрагмента при написании (телеметрия/история правок), а не угадывать по тексту [2](https://devclocked.com/posts/track-ai-generated-code-percentage), [15](https://blockonomi.com/ai-coding-statistics-2026-what-the-data-shows/).
