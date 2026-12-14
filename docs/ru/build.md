# Сборка, тесты и упаковка

[Resonant Grand](../../README.ru.md) · [English](../en/build.md) · **Русский**

## Инструменты

Выполняйте команды из корня репозитория. Для движка нужны компилятор C++20, CMake 3.20 или новее, Ninja и Python 3 с NumPy. Сборки для Windows используют MinGW-w64 с `g++` и `windres`. Выбранный CMake интерпретатор Python должен импортировать NumPy. Чтобы указать интерпретатор явно, добавьте `-DPython3_EXECUTABLE=<путь>` при конфигурации.

Если NumPy отсутствует, создайте локальное окружение через PowerShell.

```powershell
New-Item -ItemType Directory -Force .tmp, .cache | Out-Null
$env:TEMP = $env:TMP = $env:TMPDIR = "$PWD\.tmp"
$env:PIP_CACHE_DIR = "$PWD\.cache\pip"
python -B -m venv .venv
.\.venv\Scripts\Activate.ps1
python -B -m pip install -r requirements.txt
```

## Движок и Studio

```powershell
.\build.ps1
.\build.ps1 -Detailed
.\build.ps1 -Studio
```

Первые две команды собирают консольное приложение и запускают CTest в `build` и `build-hd` соответственно. Команда для Studio выбирает HD, запускает самопроверку приложения и копирует `Resonant Grand.exe` в корень проекта. Ключ `-Portable` отключает оптимизацию под текущий процессор, а `-SkipTests` пропускает проверки.

Для прямой сборки консольного приложения и тестов через CMake выполните

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

Цель `grand_model` запускает [solve.py](../../model/solve.py) с данными [scale.csv](../../model/scale.csv) и создаёт `generated/instrument.inc` в каталоге сборки. При конфигурации с `-DGRAND_DETAILED=ON` создаётся `generated/instrument_hd.inc`. Изменения генератора или мензуры запускают пересчёт. Готовому инструменту Python не требуется. Различия расчётов описаны в [физической модели](physics.md).

## Акустические проверки

```sh
python -B tests/check_cavity.py
python -B tests/mobility.py build/generated/instrument.inc
cmake --build build --target acoustics workshop_demo
```

Проверки на Python охватывают границу деки и воздуха и подвижность подставки. В каталоге сборки выполните `acoustics pedal.csv > notes.csv` для измерения отдельных ударов и работы демпферов. Там же запустите `workshop_demo`, чтобы получить `workshop_ABC.wav` с тремя профилями молоточка и общим усилением. В PowerShell добавьте `.\` перед именем локальной программы.

## Плагины Windows x64

```powershell
python -B plugins/build.py win studio
python -B tests/check_win64.py
& .\build-plugins\test.exe
```

Для сборки нужны MinGW-w64 с GCC 12+ и `objdump` из GNU Binutils. [Проверка Win64](../../tests/check_win64.py) ищет в Studio и обоих плагинах инструкции AVX, требующие выравнивания стека больше чем на 16 байт. При сборке ограничивается ширина копирования структур, а вычисления звукового движка сохраняют AVX2.

Для готовой сборки нужны AVX2 и FMA. VST3 и CLAP появятся в `release/v12/Windows`, приложение — в `build-plugins/studio`, графический ресурс для macOS — в `build-plugins/plate.png`. Чтобы проверить встраивание редактора, выполните `.\build-plugins\test.exe --gui` в интерактивном сеансе. См. [установку на Windows](../../plugins/Windows.txt).

Идентификаторы параметров плагинов 0–23 относятся к основным настройкам, 24–65 к кривым, 66–77 к физическим регуляторам. При изменении [таблицы параметров](../../plugins/common/engine.hpp) сохраняйте индексы. [Тестовый хост](../../plugins/win/test.cpp) проверяет запись и восстановление состояния, время MIDI-событий и стереовыход.

## Кросс-сборка macOS на Windows

Сначала соберите цель `win` для создания графического ресурса. Распакуйте [инструменты](../../THIRD_PARTY.md) по указанным путям. Рядом с `zig.exe` оставьте каталог `lib` и лицензию Zig.

```text
.cache/sdk/ziglang/zig.exe
.cache/sdk/apple-codesign-0.29.0-x86_64-pc-windows-msvc/rcodesign.exe
```

```powershell
python -B plugins/build.py mac
python -B -m plugins.package
python -B -m plugins.verify
```

Доступны цели `app`, `vst`, `clap` и `au`. Для сборки и упаковки одной цели добавьте её имя к первым двум командам. Проверка охватывает все четыре пакета. Упаковщик объединяет arm64 и x86_64 для macOS 13+ и подписывает пакеты подписью ad hoc. Проверка охватывает точки входа, ресурсы и хеши. Подпись Developer ID и нотариализация отсутствуют. Проверьте загрузку и звучание на Mac с помощью [руководства по установке](../../plugins/macOS.txt), `Check.command` и DAW.

## GitHub Actions

[Release Resonant Grand](../../.github/workflows/release.yml) запускается при пуше в `main`, при отправке тега версии вида `v12.0.0` и вручную на вкладке Actions. Для первого релиза достаточно отправить `main`. В репозитории должны быть включены GitHub Actions и разрешена запись содержимого через `GITHUB_TOKEN` для задачи публикации. Личный токен и сертификат Apple не требуются.

1. На Windows собираются Studio, VST3, CLAP и четыре пакета macOS. После проверок движка, акустики, Studio, плагинов и содержимого архивов два ZIP-файла и `SHA256SUMS.txt` сохраняются на 14 дней в артефакте `distributions`.
2. На macOS проверяются контрольные суммы, обе архитектуры, файлы свойств и подписи ad hoc распакованных пакетов. Игру через MIDI и воспроизведение на Mac нужно проверять отдельно.
3. Право записи есть только у задачи публикации. Она повторно сверяет оба ZIP-файла и создаёт релиз с [описанием на русском и английском](../../.github/release.md). Меняйте текст в этом шаблоне. Ссылки в нём ведут на конкретный тег и коммит с исходниками.

Первый релиз получает версию из `CMakeLists.txt`. Если в следующем коммите версия прежняя, сборка получает отдельный тег вида `v12.0.0-build.0123456789ab`. Опубликованные релизы сохраняются. Метку **Latest** получает текущая вершина `main`. Если за время сборки ветка ушла вперёд или сборку запустили вручную из другой ветки, останется только артефакт. При отправке тега версия должна совпасть с исходниками. Публикация тега для более раннего коммита сохраняет прежнюю метку **Latest**.

Чтобы проверить логику выпуска локально без публикации, выполните команды в корне проекта с Python 3.11 или новее. Для последней команды нужны архивы, которые создаёт `plugins.archive`.

```powershell
python -B .github/scripts/release.py check
python -B -m unittest discover -s .github/scripts -p "test_*.py"
python -B .github/scripts/release.py stage
```

## Архивы и содержимое репозитория

После сборки обеих платформ выполните `python -B -m plugins.archive`. Команда создаёт и проверяет два локальных ZIP-архива с двуязычными инструкциями и лицензиями, затем записывает `release/v12/SHA256SUMS.txt`.

Не включайте в Git сгенерированные таблицы, бинарные сборки, личные записи, рабочие рендеры, кеши и ключи подписи. Проверяйте [правила исключений](../../.gitignore) и выполняйте `git diff --cached --check` перед коммитом. Обновляйте обе языковые версии руководств вместе.
