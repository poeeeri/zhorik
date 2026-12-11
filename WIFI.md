# Жорик: Wi-Fi MVP

1. `ipconfig` — найди IPv4 Wi-Fi адаптера ноутбука.
2. Заполни `src/network_config.h`: SSID, пароль, IPv4. ESP32 использует 2.4 GHz.
3. `py -m pip install -r requirements.txt`
4. `py -m uvicorn server:app --host 0.0.0.0 --port 8000`
5. `pio run -e cyd_ili9341 -t upload --upload-port COM5` (замени порт).
6. `py send_wifi.py "Привет! Жорик подключился по Wi-Fi."`
7. Сервер должен вывести ESP32: OK N. Проверить http://127.0.0.1:8000/status.

Разреши Python в брандмауэре только для частной сети. Не открывай порт в интернет: MVP без TLS и аутентификации. Не публикуй network_config.h с паролем. USB сохраняется. Прошивка не собрана в этой среде.
