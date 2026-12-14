<p align="center">
  <img src="docs/media/logo.png" width="72" alt="">
</p>
<h1 align="center">Resonant Grand</h1>
<p align="center">
  <strong>Концертный рояль с физическим моделированием для живой игры и записи.</strong><br>
  Windows и macOS  ·  Отдельное приложение  ·  VST3  ·  CLAP  ·  Audio Unit
</p>
<p align="center">
  <a href="https://cyrcule.github.io/ResonantGand/">Демоплеер</a> &nbsp; / &nbsp;
  <a href="#скачать">Скачать</a> &nbsp; / &nbsp;
  <a href="#мастерская">Мастерская</a> &nbsp; / &nbsp;
  <a href="docs/ru/physics.md">Как устроен рояль</a> &nbsp; / &nbsp;
  <a href="README.md" lang="en">English</a>
</p>

## Послушать

[Послушайте 18 оригинальных пьес](https://cyrcule.github.io/ResonantGand/) или [сравните все 18 пресетов](https://cyrcule.github.io/ResonantGand/#compare/concert) на одной фразе. Во время игры подсвечиваются клавиши и педали. Для каждой пьесы можно скачать MP3 и MIDI, а в **Preset details** посмотреть настройки и скачать пресеты для Studio.

**Один этюд в трёх пресетах.** Начните с тихих первых тактов. К **0:08** вперёд выходит бас, а правая рука берёт ноту на октаву выше. На **0:16** вслушайтесь в три последние ноты и в то, как они затихают после отпускания педали.

| [![Concert · Послушать этюд](docs/media/concert.svg)](docs/media/concert.mp3?raw=true) | [![Velvet · Послушать этюд](docs/media/velvet.svg)](docs/media/velvet.mp3?raw=true) | [![Gallery · Послушать этюд](docs/media/gallery.svg)](docs/media/gallery.mp3?raw=true) |
| :--- | :--- | :--- |
| [**Concert**](docs/media/concert.mp3?raw=true) · Открытая крышка, яркая атака и певучий верх с долгим послезвучием. | [**Velvet**](docs/media/velvet.mp3?raw=true) · Мягкая атака и тёплый низ. В миксе отчётливее слышен микрофон под декой. | [**Gallery**](docs/media/gallery.mp3?raw=true) · Место в зрительном зале. Доля дальней пары микрофонов поднята до 72%. |

Нажмите на карточку, чтобы открыть стерео MP3. Чтобы менять пресеты прямо во время игры, [скачайте исходники](https://github.com/cyrcule/ResonantGand/archive/refs/heads/main.zip), распакуйте ZIP и откройте [docs/listen.html](docs/listen.html) в браузере.

<details>
<summary>Как записаны примеры</summary>

Во всех трёх записях совпадают [84 ноты и движения педалей](app/score.cpp). Меняются только [заводские настройки рояля](include/grand/presets.hpp). HD-модель рассчитала каждую партию в стерео 96 кГц, 24 бита, с лимитом 256 мод в каждой плоскости колебаний струны. Громкость каждой записи выровнена до −18 LUFS постоянным усилением. Для публикации использован MP3 48 кГц, 320 кбит/с. Внешней эквализации, компрессии и реверберации нет.

Чтобы получить исходные WAV, подготовьте окружение по [инструкции](docs/ru/build.md) и запустите эти команды в PowerShell.

```powershell
.\build.ps1 -Detailed
foreach ($preset in 'concert', 'velvet', 'gallery') {
    .\build-hd\piano.exe demo "$preset.wav" --preset $preset --rate 96000 --partials 256 --gain 0.1 --threads 3 --tail 3.5
}
```

</details>

[![Этюд звучит в Windows Studio. Выбран Concert и открыта панель акустики](docs/media/studio-ru.png)](docs/ru/studio.md)

## Скачать

Скачайте и распакуйте ZIP для своей системы. Рояль работает на центральном процессоре. Все коэффициенты модели уже внутри, поэтому можно играть без библиотеки сэмплов и доступа в интернет.

| Загрузка | Внутри архива | Первый запуск |
| --- | --- | --- |
| [**↓ Windows x64**](https://github.com/cyrcule/ResonantGand/releases/latest/download/Resonant-Grand-v12-Windows.zip) · AVX2 + FMA | Studio, VST3, CLAP | Запустите `Resonant Grand.exe` и нажмите **Enter**. |
| [**↓ macOS 13+**](https://github.com/cyrcule/ResonantGand/releases/latest/download/Resonant-Grand-v12-macOS.zip) · Apple Silicon или Intel x86-64-v3 | Приложение, Audio Unit, VST3, CLAP | Откройте `Resonant Grand.app` и нажмите **Играть**. |

[Описание релиза](https://github.com/cyrcule/ResonantGand/releases/latest) · [SHA-256](https://github.com/cyrcule/ResonantGand/releases/latest/download/SHA256SUMS.txt) · [Установка на Windows](plugins/Windows.txt) · [Установка на macOS](plugins/macOS.txt)

После установки плагина добавьте в DAW **Nefoxya / Resonant Grand** на инструментальную дорожку. Пакеты macOS подписаны ad hoc без нотариализации Apple. Gatekeeper или хост могут заблокировать загрузку.

## Мастерская

**За основу можно взять любой из 18 пресетов.** Настройте рояль под свою руку с помощью шести кривых по семь точек и двенадцати регуляторов механики. От свойств войлока зависит, как молоточек сжимается при ударе. От работы демпферов зависит, сколько времени струны продолжают колебаться, когда вы уже отпустили клавишу.

| [![Настройка S-кривой силы нажатия](docs/media/velocity-ru.png)](docs/media/velocity-ru.png) | [![Настройка молоточков и показания для последнего удара](docs/media/hammers-ru.png)](docs/media/hammers-ru.png) |
| --- | --- |
| **Подберите туше.** Измените отклик клавиатуры и полупедали. Задайте микрострой, разброс унисона, жёсткость войлока и затухание по регистрам. | **Настройте молоточки.** Меняйте массу, радиус головки и точку удара. Для сыгранной ноты видны пиковая сила, время контакта и сжатие войлока. |

**Попробуйте в [Windows Studio](docs/ru/studio.md).** Перетащите в окно [voicing.mid](examples/voicing.mid). Нажмите **A → B**, перейдите в B клавишей **Tab** и выберите **Мастерская → Молоточки → Бархат**. Проиграйте фразу ещё раз и вернитесь к A. Оставьте микрофоны на месте и сравните самое начало каждой ноты.

[Справочник по Мастерской](plugins/Workshop.txt) · [Что происходит в момент удара](docs/ru/physics.md)

## От первой ноты до готовой записи

[![Встроенный этюд в пианоролле Windows Studio](docs/media/roll-ru.png)](docs/ru/studio.md)

- **Сыграйте и запишите.** Подключите MIDI-клавиатуру или играйте с клавиатуры компьютера. Записывайте ноты и движения всех трёх педалей. В Studio выделите отрывок на шкале времени с зажатым **Shift**, чтобы разучить сложное место.
- **Выберите место в зале.** Смешайте ближнюю и дальнюю стереопары с микрофоном под декой. На одной и той же партии настройте отражения и время затухания в зале.
- **Сохраните результат.** Оставьте исполнение в MIDI или экспортируйте стерео WAV до 192 кГц, 24 бита. В Studio можно задать запас времени, чтобы последний аккорд успел отзвучать.

## Как устроен рояль

Ударьте по клавише дважды. При втором ударе молоточек встретит уже колеблющиеся струны. Удерживайте правую педаль, и через мостик и деку часть энергии перейдёт к другим струнам. В расчёте участвуют и медная обмотка басовых струн, и изгиб стержня молоточка, и воздух под крышкой.

В [описании физической модели](docs/ru/physics.md) разобран весь путь звука от нелинейного контакта войлока со струной до виртуальных микрофонов. Там же приведены источники данных и ограничения модели.

<details>
<summary>Сборка Studio и рендер своего MIDI-файла</summary>

Для Windows нужны CMake 3.20+, Ninja, MinGW-w64 с `g++` и `windres`, Python 3 с [NumPy](requirements.txt). Соберите и запустите Studio в PowerShell из корня репозитория.

```powershell
.\build.ps1 -Studio
& '.\Resonant Grand.exe'
```

В консольном рендерере можно записать пример и проверить параметры удара по ноте до первой октавы.

```powershell
.\build.ps1
.\build\piano.exe presets
.\build\piano.exe render examples\touch.mid touch.wav --preset concert --peak-db -1.5
.\build\piano.exe inspect 60 92
```

После консольной сборки `play.cmd` запускает игру через MIDI. Все варианты сборки и GitHub Actions описаны в [руководстве по сборке, тестам и релизам](docs/ru/build.md).

[Интерфейс C++](include/grand) · [Генератор модели](model) · [Движок](src) · [Studio и MIDI](app) · [Плагины](plugins) · [Тесты](tests)

</details>

---

[Руководство Studio](docs/ru/studio.md) · [Сборка и релизы](docs/ru/build.md) · [Сторонние компоненты](THIRD_PARTY.md) · [English](README.md)

© Nefoxya 2026 v12 Public release
