# Agildo Monitor 2.0 (C++20 / Qt6 / QML)

Monitor de hardware e gerenciador de processos nativo em **C++20 + Qt6/QML** com visual **Liquid Glass (macOS Tahoe)**, blur nativo no KDE Plasma / Hyprland e consumo mínimo de RAM e CPU.

## Recursos

- **100% nativo em C++20:** lê diretamente `/proc/stat`, `/proc/meminfo`, `/proc/net/dev`, `/proc/<pid>/{stat,statm,cmdline}`, `/sys/class/hwmon`, `/sys/class/drm` e `QStorageInfo` (zero `psutil`, zero `lspci` em loop).
- **GPU AMD / NVIDIA / Intel:** exibe uso %, temperatura Edge + **Hotspot (Junction)**, VRAM usada/total, **consumo em Watts**, **RPM da ventoinha** e **clock (MHz)** com sparkline em tempo real.
- **CPU global + por núcleo:** temperatura (`Tctl`/`Tdie`/`Package`), frequência média em MHz e barras individuais para todos os threads.
- **RAM + Swap e Disco + NVMe:** uso de RAM/Swap, partições `/` e `/home` e temperatura de SSDs NVMe.
- **Rede precisa:** taxa de download/upload normalizada por `dt` monotônico real (protegida contra reset de interface) + totais da sessão e gráficos duplos.
- **Gerenciador de Processos:** varredura assíncrona em background com ticks persistentes (CPU % real sem zerar), memória privada real (`statm`), busca ao vivo e encerramento seguro (`SIGTERM` gracioso ou `SIGKILL` forçado).
- **Modo Compacto (Overlay):** faixa enxuta CPU + GPU + RAM sem conflitos de altura mínima.
- **Instância única + checagem de atualizações assíncrona** via `QNetworkAccessManager` com timeout de 5 s.

## Compilação

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```
