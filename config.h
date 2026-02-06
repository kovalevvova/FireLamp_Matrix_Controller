#ifndef CONFIG_H
#define CONFIG_H

// Версия прошивки
#define FIRMWARE_VERSION "2.1.0"

// Настройки по умолчанию
#define DEFAULT_DATA_PIN D4
#define DEFAULT_BUTTON_PIN D3
#define DEFAULT_BUTTON_MODE 1
#define DEFAULT_MATRIX_WIDTH 16
#define DEFAULT_MATRIX_HEIGHT 16
#define DEFAULT_MATRIX_TYPE 0
#define DEFAULT_BRIGHTNESS 100
#define DEFAULT_EFFECT 0
#define DEFAULT_SPEED 50
#define DEFAULT_SCALE 50
#define DEFAULT_AUTOPLAY_DELAY 10

// MQTT по умолчанию
#define DEFAULT_MQTT_ENABLED false
#define DEFAULT_MQTT_PORT 1883
#define DEFAULT_MQTT_TOPIC "firelamp/matrix"
#define DEFAULT_MQTT_CLIENT_ID "firelamp-matrix"

// Сетевые настройки
#define DEFAULT_DEVICE_NAME "FireLamp-Matrix"
#define DEFAULT_AP_PASSWORD ""

// Таймауты
#define MQTT_RECONNECT_DELAY 5000
#define STATUS_PUBLISH_INTERVAL 60000
#define AUTOPLAY_CHECK_INTERVAL 1000

// Лимиты
#define MAX_MATRIX_WIDTH 32
#define MAX_MATRIX_HEIGHT 32
#define MAX_LEDS 256
#define MAX_EFFECTS 86

// Протоколы
#define UDP_PORT 8888
#define TCP_PORT 80
#define MQTT_KEEPALIVE 60
#define MQTT_QOS 0
#define MQTT_RETAIN true

#endif