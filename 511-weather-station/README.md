# 5.1.1 · Портативная метеостанция

Raspberry Pi Pico опрашивает BME280 раз в секунду и показывает на ILI9341
температуру в °C, давление в мм рт. ст. и влажность в %RH. Экран и команда
`measure` используют одну выборку. При ошибке датчика экран показывает прочерки,
`measure` отвечает `ERR_SENSOR`. На следующем опросе прошивка заново
инициализирует датчик. Экран также показывает график температуры и влажности,
подпись `CatMadeOfBread` и название курса.

- BME280 — I²C0, адрес `0x76`, SDA GP8, SCL GP9.
- ILI9341 — SPI0, [распиновка проекта 4.3](../431-display/README.md).
- Оба модуля питаются от 3V3(OUT) и общей земли Pico. Pico получает питание
  по USB от компьютера или внешнего аккумулятора.

## Сборка

Из корня репозитория:

```bash
cmake -S 511-weather-station -B 511-weather-station/build \
  -DPICO_SDK_PATH=/home/bacs/Repositories/pico/pico-sdk
cmake --build 511-weather-station/build
```

Прошивка находится в `511-weather-station/build/511_weather_station.uf2`.
Копирование UF2 на накопитель `RPI-RP2` в режиме BOOTSEL заменяет
установленную прошивку.

## Проверка

```bash
python3 511-weather-station/scripts/check-5-1-1.py --port /dev/ttyACM0
```

Скрипту нужен `pyserial`. Он проверяет `version`, `help`, `measure`,
обработку лишнего аргумента и `time_set`. Результат проверки на Pico сохранён
в [журнале USB](scripts/device-5-1-1.log). Проверочный скрипт устанавливает
пример времени из задания. После проверки часы можно выставить командой
`time_set YYYY-MM-DD HH:MM:SS`. Время хранится до сброса или отключения питания.

[Условие задания](https://es.ant-lab.ru/book/practice-5-1-1/) ·
[Приложение с исходниками](https://es.ant-lab.ru/book/appendix-5-1/)
