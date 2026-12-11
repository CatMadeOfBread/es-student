# 4.3. Дисплей ILI9341 на Raspberry Pi Pico

Прошивка для TFT 240×320 по SPI. Реализованы диагностика шины и подсветки,
заливка экрана, точка, линия и прямоугольники, вывод растрового текста.
После включения дисплей показывает цветные полосы и заставку.

| Контакт TFT | Сигнал Pico | Физический пин Pico |
|---|---|---:|
| VCC | 3V3 OUT | 36 |
| GND | GND | 28 |
| CS | GP17 | 22 |
| RESET | GP21 | 27 |
| DC | GP20 | 26 |
| SDI (MOSI) | GP19 | 25 |
| SCK | GP18 | 24 |
| LED | GP22 | 29 |
| SDO (MISO) | GP16 | 21 |

Контакты тача и microSD не используются. На модуле с замкнутым J1 VCC
подключается к 3,3 В, не к 5 В.

## Сборка и прошивка

Из каталога 431-display:

    cmake -S . -B build
    cmake --build build

Подключите Pico в режиме BOOTSEL и скопируйте build/431_display.uf2
на диск RPI-RP2. После перезагрузки закройте другие программы,
которые используют USB-порт Pico.

## Проверки

    python3 scripts/check-4-3-1.py
    python3 scripts/check-4-3-2.py
    python3 scripts/check-4-3-3.py
    python3 scripts/check-4-3-4.py

Скриптам нужен pyserial. Журналы обмена сохранены в scripts/.
Серверные проверки описаны в .github/workflows в корне репозитория.
