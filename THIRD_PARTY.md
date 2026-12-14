# Third-party components · Сторонние компоненты

[English](README.md) · [Русский](README.ru.md)

| Component / Компонент | Source revision / Ревизия | License / Лицензия |
| --- | --- | --- |
| [Steinberg VST3 pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/4f547e8e102b47de4a8b8aaf343c73b700786372) | `4f547e8e102b47de4a8b8aaf343c73b700786372` | [MIT](plugins/vendor/pluginterfaces/LICENSE.txt) |
| [CLAP 1.2.11](https://github.com/free-audio/clap/tree/e0657772aac32bb40ab383d9bc2e342ee77aab6a) | `e0657772aac32bb40ab383d9bc2e342ee77aab6a` | [MIT](plugins/vendor/clap/LICENSE) |

## English

[plugins/vendor](plugins/vendor) contains the subset of headers included directly or transitively by the plug-ins and test host. Retain the upstream copyright and license texts when updating the headers. The [archive script](plugins/archive.py) ships both notices with each distribution.

[NumPy](https://numpy.org/) is a build dependency for the model generator and acoustic checks. The macOS cross-build uses [Zig 0.14.1](https://pypi.org/project/ziglang/0.14.1/) and [apple-codesign 0.29.0](https://github.com/indygreg/apple-platform-rs/releases). The macOS archive includes the licenses for Zig, libc++, libc++abi and libunwind from the local toolchain. See the [build guide](docs/en/build.md) for paths.

## Русский

В [plugins/vendor](plugins/vendor) находятся заголовки, которые прямо или косвенно подключают плагины и тестовый хост. При обновлении заголовков сохраняйте исходные уведомления об авторских правах и тексты лицензий. [Сценарий упаковки](plugins/archive.py) добавляет обе лицензии в каждый дистрибутив.

[NumPy](https://numpy.org/) нужен при сборке для генерации модели и акустических проверок. Кросс-сборка macOS использует [Zig 0.14.1](https://pypi.org/project/ziglang/0.14.1/) и [apple-codesign 0.29.0](https://github.com/indygreg/apple-platform-rs/releases). В архив macOS входят лицензии Zig, libc++, libc++abi и libunwind из локального набора инструментов. Пути указаны в [руководстве по сборке](docs/ru/build.md).
