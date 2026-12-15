**Resonant Grand {version}** · [Source / Исходный код {short}]({repo}/tree/{sha}) · [SHA-256]({repo}/releases/download/{tag}/SHA256SUMS.txt)

| Download / Загрузить | System / Система | Included / В комплекте |
| --- | --- | --- |
| [Windows x64]({repo}/releases/download/{tag}/Resonant-Grand-{series}-Windows.zip) | Windows x64 · AVX2 + FMA | Studio EXE · VST3 · CLAP |
| [macOS Universal 2]({repo}/releases/download/{tag}/Resonant-Grand-{series}-macOS.zip) | macOS 13+ · Apple Silicon / Intel x86-64-v3 | App · Audio Unit · VST3 · CLAP |

**Étude · 0:22** &nbsp; [▶ Concert]({repo}/raw/{sha}/docs/media/concert.mp3) · [▶ Velvet]({repo}/raw/{sha}/docs/media/velvet.mp3) · [▶ Gallery]({repo}/raw/{sha}/docs/media/gallery.mp3) &nbsp; · &nbsp; Stereo MP3 · 320 kb/s

### What’s new in {version}

Thanks to everyone who reported high CPU usage, especially on macOS. This update should make live playing easier on the CPU.

- The engine calculates string vibrations and their interaction with the soundboard more efficiently, with dedicated optimizations for Apple Silicon and Windows x64.
- The macOS plug-in editor skips redraws when nothing visible has changed.
- Repeated MIDI resets and pedal-up messages no longer wake the full simulation while the piano is at rest. Notes and resonant tails still decay naturally.

All 18 presets and quality settings are unchanged. In Windows regression tests, the stereo output matched the reference build bit for bit across all 18 presets. I haven’t yet measured the impact in Ableton Live on Mac.

**Looking ahead to v13** · I’m revising the maths behind the simulation to cut CPU use to a fraction of today’s level. The piano’s tone and response may change slightly.

[Compare presets]({repo}/blob/{sha}/README.md) on the same étude or [listen to 18 pieces](https://cyrcule.github.io/ResonantGand/) in different styles.

#### Installation

Download the ZIP for your system and extract it. Open **Resonant Grand** to play, or follow `README.txt` to install one plug-in format for your DAW. `Workshop.txt` covers the response curves and hammer settings. On macOS, the bundles are signed ad hoc and have no Apple notarization. Gatekeeper or your host may prevent loading.

[Windows installation]({repo}/blob/{sha}/plugins/Windows.txt) · [macOS installation]({repo}/blob/{sha}/plugins/macOS.txt) · [Physical model]({repo}/blob/{sha}/docs/en/physics.md) · [Studio guide]({repo}/blob/{sha}/docs/en/studio.md)

### Что нового в {version}

Спасибо всем, кто сообщил о высокой нагрузке на процессор, особенно в macOS. Это обновление должно снизить нагрузку во время живой игры.

- Ускорен расчёт колебаний струн и их взаимодействия с декой. Для Apple Silicon и Windows x64 добавлены отдельные оптимизации.
- В macOS окно плагина больше не перерисовывается, когда на экране ничего не меняется.
- Когда рояль полностью в покое, повторные команды сброса MIDI и отпускания педали больше не запускают расчёт всей модели. Затухание нот и остаточный резонанс сохранены.

Все 18 пресетов и настройки качества остались прежними. В тестах на Windows стереосигнал на каждом пресете побитово совпал с контрольной сборкой. В Ableton Live на Mac я пока не измерял разницу.

**В разработке v13** · Я немного меняю математику симуляции, чтобы снизить нагрузку на процессор в несколько раз. Из-за этого тембр и отклик рояля могут слегка измениться.

[Сравните пресеты]({repo}/blob/{sha}/README.ru.md) на одном этюде или [послушайте 18 пьес](https://cyrcule.github.io/ResonantGand/) в разных стилях.

#### Установка

Скачайте ZIP для своей системы и распакуйте его. Для игры запустите **Resonant Grand**. Для установки плагина выберите формат вашей DAW и следуйте инструкции в `README.txt`. В `Workshop.txt` описаны кривые отклика и настройка молоточков. Пакеты macOS подписаны ad hoc без нотариализации Apple. Gatekeeper или хост могут заблокировать загрузку.

[Установка на Windows]({repo}/blob/{sha}/plugins/Windows.txt) · [Установка на macOS]({repo}/blob/{sha}/plugins/macOS.txt) · [Физическая модель]({repo}/blob/{sha}/docs/ru/physics.md) · [Руководство Studio]({repo}/blob/{sha}/docs/ru/studio.md)

© Nefoxya 2026 {version} Public release
