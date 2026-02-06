#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WiFiManager.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <EEPROM.h>
#include <FastLED.h>
#include <Bounce2.h>

// ========== КОНФИГУРАЦИЯ ==========
#define FASTLED_ESP8266_RAW_PIN_ORDER
#define FASTLED_ALLOW_INTERRUPTS 0

// Настройки по умолчанию
#define DEFAULT_DATA_PIN D4
#define DEFAULT_BUTTON_PIN D3
#define DEFAULT_BUTTON_MODE 1
#define DEFAULT_WIDTH 16
#define DEFAULT_HEIGHT 16
#define DEFAULT_MATRIX_TYPE 0
#define DEFAULT_BRIGHTNESS 100
#define DEFAULT_EFFECT 0
#define DEFAULT_SPEED 50
#define DEFAULT_SCALE 50

// MQTT по умолчанию
#define DEFAULT_MQTT_PORT 1883
#define DEFAULT_MQTT_ENABLED false
#define DEFAULT_MQTT_TOPIC "firelamp/matrix"

// Структура конфигурации
struct DeviceConfig {
  uint32_t magic;

  // Настройки пинов
  uint8_t dataPin;
  uint8_t buttonPin;
  uint8_t buttonMode;

  // Настройки матрицы
  uint8_t matrixWidth;
  uint8_t matrixHeight;
  uint8_t matrixType;

  // Настройки эффектов
  uint8_t currentEffect;
  uint8_t brightness;
  uint8_t speed;
  uint8_t scale;
  bool power;
  bool autoplay;
  uint16_t autoplayDelay;

  // Цветовые настройки
  uint8_t colorRed;
  uint8_t colorGreen;
  uint8_t colorBlue;
  uint8_t palette;

  // MQTT настройки
  bool mqttEnabled;
  char mqttServer[64];
  uint16_t mqttPort;
  char mqttUser[32];
  char mqttPassword[64];
  char mqttTopic[32];
  char mqttClientId[32];

  // Сетевые настройки
  char deviceName[32];
  char apPassword[32];
};

#define CONFIG_MAGIC 0xDEADBEEF
DeviceConfig config;

// Глобальные объекты
ESP8266WebServer server(80);
WiFiManager wifiManager;
WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

// LED матрица
#define MAX_LEDS 256
CRGB leds[MAX_LEDS];
uint16_t NUM_LEDS;

// Кнопка
Bounce2::Button button;
bool buttonPressed = false;
unsigned long buttonPressTime = 0;

// Текущее состояние
bool isPowerOn = true;
uint8_t currentEffect = 0;
uint8_t currentBrightness = 100;
unsigned long lastEffectUpdate = 0;
unsigned long lastAutoPlay = 0;
unsigned long lastMqttReconnect = 0;
unsigned long lastStatusPublish = 0;

// Список эффектов (86 эффектов)
const char* effectNames[] = {
  "Огонь", "Радуга", "Цветные переливы", "Безумие", "Облака", "Лава", "Плазма",
  "Радужная полоса", "Зебра", "Лес", "Океан", "Цвет", "Снег", "Матрица",
  "Светлячки", "Метель", "Звездопад", "Метеоритный дождь", "Геометрия",
  "Светомузыка", "Часы", "Градиент", "Спираль", "Волны", "Импульс", "Дыхание",
  "Конфетти", "Попкорн", "Салют", "Гирлянда", "Свечение", "Искры", "Молнии",
  "Пузыри", "Водопад", "Дым", "Туман", "Пляж", "Пустыня", "Джунгли",
  "Северное сияние", "Космос", "Галактика", "Планеты", "Комиксы", "Игровая",
  "Новогодняя", "Хэллоуин", "Рождество", "Патриотическая", "Ретро", "Неон",
  "Пастель", "Монохром", "Дуэт", "Триада", "Тетрада", "Акварель", "Масло",
  "Акрил", "Гуашь", "Темпера", "Уголь", "Мел", "Мрамор", "Гранит", "Кожа",
  "Металл", "Дерево", "Стекло", "Хрусталь", "Бриллианты", "Рубины", "Изумруды",
  "Сапфиры", "Аметисты", "Топазы", "Опалы", "Жемчуг", "Кораллы", "Янтарь",
  "Бирюза", "Малахит", "Лазурит", "Нефрит", "Оникс", "Обсидиан", "Кварц"
};

const uint8_t NUM_EFFECTS = sizeof(effectNames) / sizeof(effectNames[0]);

// Доступные пины на Wemos D1 Mini
struct PinInfo {
  const char* name;
  uint8_t pin;
  const char* description;
};

PinInfo availablePins[] = {
  {"D0", D0, "GPIO16, WAKE"},
  {"D1", D1, "GPIO5, SCL"},
  {"D2", D2, "GPIO4, SDA"},
  {"D3", D3, "GPIO0, Flash"},
  {"D4", D4, "GPIO2, TX1, LED_BUILTIN"},
  {"D5", D5, "GPIO14, SCK"},
  {"D6", D6, "GPIO12, MISO"},
  {"D7", D7, "GPIO13, MOSI"},
  {"D8", D8, "GPIO15, SS"},
  {"RX", RX, "GPIO3, RX0"},
  {"TX", TX, "GPIO1, TX0"}
};

const uint8_t NUM_PINS = sizeof(availablePins) / sizeof(availablePins[0]);

// Режимы кнопки
const char* buttonModes[] = {
  "Не используется",
  "Тактовая кнопка",
  "Сенсорная кнопка"
};

// Типы матрицы
const char* matrixTypes[] = {
  "Змейка (Snake)",
  "Зигзаг (Zigzag)",
  "Прямая (Straight)"
};

// ========== ФУНКЦИИ РАБОТЫ С EEPROM ==========
void loadConfig() {
  EEPROM.begin(sizeof(DeviceConfig));
  EEPROM.get(0, config);
  EEPROM.end();

  if (config.magic != CONFIG_MAGIC) {
    resetConfig();
  }

  NUM_LEDS = config.matrixWidth * config.matrixHeight;
  if (NUM_LEDS > MAX_LEDS) {
    config.matrixWidth = DEFAULT_WIDTH;
    config.matrixHeight = DEFAULT_HEIGHT;
    NUM_LEDS = DEFAULT_WIDTH * DEFAULT_HEIGHT;
    saveConfig();
  }
}

void saveConfig() {
  config.magic = CONFIG_MAGIC;
  EEPROM.begin(sizeof(DeviceConfig));
  EEPROM.put(0, config);
  EEPROM.commit();
  EEPROM.end();
}

void resetConfig() {
  memset(&config, 0, sizeof(DeviceConfig));

  // Пины по умолчанию
  config.dataPin = DEFAULT_DATA_PIN;
  config.buttonPin = DEFAULT_BUTTON_PIN;
  config.buttonMode = DEFAULT_BUTTON_MODE;

  // Матрица по умолчанию
  config.matrixWidth = DEFAULT_WIDTH;
  config.matrixHeight = DEFAULT_HEIGHT;
  config.matrixType = DEFAULT_MATRIX_TYPE;

  // Эффекты по умолчанию
  config.currentEffect = DEFAULT_EFFECT;
  config.brightness = DEFAULT_BRIGHTNESS;
  config.speed = DEFAULT_SPEED;
  config.scale = DEFAULT_SCALE;
  config.power = true;
  config.autoplay = false;
  config.autoplayDelay = 10;

  // Цвет по умолчанию (красный)
  config.colorRed = 255;
  config.colorGreen = 0;
  config.colorBlue = 0;
  config.palette = 0;

  // MQTT по умолчанию
  config.mqttEnabled = DEFAULT_MQTT_ENABLED;
  strcpy(config.mqttServer, "");
  config.mqttPort = DEFAULT_MQTT_PORT;
  strcpy(config.mqttUser, "");
  strcpy(config.mqttPassword, "");
  strcpy(config.mqttTopic, DEFAULT_MQTT_TOPIC);
  strcpy(config.mqttClientId, "firelamp-matrix");

  // Имя устройства
  strcpy(config.deviceName, "FireLamp-Matrix");
  strcpy(config.apPassword, "");

  config.magic = CONFIG_MAGIC;
  saveConfig();
}

// ========== ИНИЦИАЛИЗАЦИЯ ==========
void setup() {
  Serial.begin(115200);
  Serial.println("\nFireLamp Matrix Controller v2.1");

  // Загрузка конфигурации
  loadConfig();

  // Настройка WiFiManager с кастомными параметрами
  WiFiManagerParameter custom_device_name("name", "Имя устройства", config.deviceName, 32);
  WiFiManagerParameter custom_ap_password("password", "Пароль точки доступа", config.apPassword, 32);

  wifiManager.addParameter(&custom_device_name);
  wifiManager.addParameter(&custom_ap_password);

  wifiManager.setConfigPortalTimeout(180);
  wifiManager.setAPCallback([](WiFiManager* mgr) {
    Serial.println("Подключитесь к точке доступа для настройки");
    Serial.print("SSID: ");
    Serial.println(mgr->getConfigPortalSSID());
    Serial.print("IP: ");
    Serial.println(WiFi.softAPIP());
  });

  // Запуск WiFiManager
  if (!wifiManager.autoConnect(config.deviceName, config.apPassword)) {
    Serial.println("Не удалось подключиться, перезагрузка...");
    delay(3000);
    ESP.restart();
  }

  // Сохранение настроек из WiFiManager
  strcpy(config.deviceName, custom_device_name.getValue());
  strcpy(config.apPassword, custom_ap_password.getValue());
  saveConfig();

  // Инициализация LED матрицы
  initLEDMatrix();

  // Инициализация кнопки
  initButton();

  // Инициализация MQTT
  initMQTT();

  // Настройка веб-сервера
  setupWebServer();

  // Вывод информации
  Serial.println("\nУстройство успешно запущено!");
  Serial.print("IP адрес: ");
  Serial.println(WiFi.localIP());
  Serial.print("Пин данных: ");
  Serial.println(getPinName(config.dataPin));
  Serial.print("Пин кнопки: ");
  Serial.println(getPinName(config.buttonPin));

  if (config.mqttEnabled) {
    Serial.print("MQTT: ");
    Serial.print(config.mqttServer);
    Serial.print(":");
    Serial.println(config.mqttPort);
  }
}

void initLEDMatrix() {
  FastLED.clear();
  FastLED.addLeds<WS2812B, -1, GRB>(leds, NUM_LEDS).setCorrection(TypicalLEDStrip);

  // Установка пина данных
  if (config.dataPin == D4) {
    FastLED.setPin(config.dataPin);
  } else {
    // Для других пинов используем Software SPI
    FastLED.addLeds<WS2812B, D4, GRB>(leds, NUM_LEDS);
    FastLED.setPin(config.dataPin);
  }

  FastLED.setBrightness(config.brightness);
  currentBrightness = config.brightness;
  currentEffect = config.currentEffect;

  FastLED.clear();
  FastLED.show();
}

void initButton() {
  if (config.buttonMode == 0) return;

  button.attach(config.buttonPin, INPUT_PULLUP);
  button.interval(25);

  if (config.buttonMode == 1) {
    button.setPressedState(LOW);
  } else if (config.buttonMode == 2) {
    button.setPressedState(LOW);
    // Для сенсорной кнопки можно настроить чувствительность
    button.interval(50);
  }
}

void initMQTT() {
  if (config.mqttEnabled && strlen(config.mqttServer) > 0) {
    mqttClient.setServer(config.mqttServer, config.mqttPort);
    mqttClient.setCallback(mqttCallback);
    mqttClient.setBufferSize(1024);
    connectToMQTT();
  }
}

// ========== MQTT ФУНКЦИИ ==========
void connectToMQTT() {
  if (!config.mqttEnabled) return;

  Serial.print("Подключение к MQTT...");

  String clientId = String(config.mqttClientId) + "-" + String(ESP.getChipId(), HEX);

  bool connected = false;
  if (strlen(config.mqttUser) > 0) {
    connected = mqttClient.connect(
      clientId.c_str(),
      config.mqttUser,
      config.mqttPassword
    );
  } else {
    connected = mqttClient.connect(clientId.c_str());
  }

  if (connected) {
    Serial.println("подключено!");

    // Подписка на топики
    String commandTopic = String(config.mqttTopic) + "/command";
    mqttClient.subscribe(commandTopic.c_str());

    // Публикация статуса
    publishMQTTStatus();

    // Публикация конфигурации
    publishMQTTConfig();
  } else {
    Serial.print("ошибка, rc=");
    Serial.print(mqttClient.state());
    Serial.println(" повтор через 5 секунд");
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  char message[length + 1];
  memcpy(message, payload, length);
  message[length] = '\0';

  Serial.print("MQTT [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(message);

  // Парсинг JSON
  StaticJsonDocument<512> doc;
  DeserializationError error = deserializeJson(doc, message);

  if (error) {
    Serial.print("JSON ошибка: ");
    Serial.println(error.c_str());
    return;
  }

  bool changed = false;

  // Обработка команд
  if (doc.containsKey("effect")) {
    currentEffect = doc["effect"].as<uint8_t>() % NUM_EFFECTS;
    config.currentEffect = currentEffect;
    changed = true;
  }

  if (doc.containsKey("power")) {
    isPowerOn = doc["power"].as<bool>();
    if (!isPowerOn) {
      FastLED.clear();
      FastLED.show();
    }
    changed = true;
  }

  if (doc.containsKey("brightness")) {
    currentBrightness = doc["brightness"].as<uint8_t>();
    FastLED.setBrightness(currentBrightness);
    config.brightness = currentBrightness;
    changed = true;
  }

  if (doc.containsKey("speed")) {
    config.speed = doc["speed"].as<uint8_t>();
    changed = true;
  }

  if (doc.containsKey("scale")) {
    config.scale = doc["scale"].as<uint8_t>();
    changed = true;
  }

  if (doc.containsKey("autoplay")) {
    config.autoplay = doc["autoplay"].as<bool>();
    changed = true;
  }

  if (doc.containsKey("color")) {
    String colorStr = doc["color"].as<String>();
    if (colorStr.length() == 6) {
      uint32_t color = strtoul(colorStr.c_str(), NULL, 16);
      config.colorRed = (color >> 16) & 0xFF;
      config.colorGreen = (color >> 8) & 0xFF;
      config.colorBlue = color & 0xFF;
      changed = true;
    }
  }

  if (doc.containsKey("palette")) {
    config.palette = doc["palette"].as<uint8_t>() % 8;
    changed = true;
  }

  // Специальные команды
  if (doc.containsKey("command")) {
    String cmd = doc["command"].as<String>();
    if (cmd == "reboot") {
      ESP.restart();
    } else if (cmd == "reset") {
      resetConfig();
      ESP.restart();
    } else if (cmd == "status") {
      publishMQTTStatus();
    } else if (cmd == "config") {
      publishMQTTConfig();
    }
  }

  if (changed) {
    saveConfig();
    publishMQTTStatus();
  }
}

void publishMQTTStatus() {
  if (!config.mqttEnabled || !mqttClient.connected()) return;

  StaticJsonDocument<512> doc;
  doc["effect"] = currentEffect;
  doc["effect_name"] = effectNames[currentEffect];
  doc["brightness"] = currentBrightness;
  doc["speed"] = config.speed;
  doc["scale"] = config.scale;
  doc["power"] = isPowerOn;
  doc["autoplay"] = config.autoplay;
  doc["autoplay_delay"] = config.autoplayDelay;

  // Цвет в HEX
  char colorHex[7];
  sprintf(colorHex, "%02X%02X%02X",
          config.colorRed, config.colorGreen, config.colorBlue);
  doc["color"] = colorHex;

  doc["palette"] = config.palette;
  doc["matrix_width"] = config.matrixWidth;
  doc["matrix_height"] = config.matrixHeight;
  doc["total_leds"] = NUM_LEDS;
  doc["free_heap"] = ESP.getFreeHeap();
  doc["uptime"] = millis() / 1000;
  doc["ip"] = WiFi.localIP().toString();
  doc["rssi"] = WiFi.RSSI();

  String json;
  serializeJson(doc, json);

  String statusTopic = String(config.mqttTopic) + "/status";
  mqttClient.publish(statusTopic.c_str(), json.c_str(), true);
}

void publishMQTTConfig() {
  if (!config.mqttEnabled || !mqttClient.connected()) return;

  StaticJsonDocument<512> doc;
  doc["data_pin"] = config.dataPin;
  doc["button_pin"] = config.buttonPin;
  doc["button_mode"] = config.buttonMode;
  doc["matrix_type"] = config.matrixType;
  doc["mqtt_enabled"] = config.mqttEnabled;
  doc["mqtt_server"] = config.mqttServer;
  doc["mqtt_port"] = config.mqttPort;
  doc["mqtt_topic"] = config.mqttTopic;
  doc["device_name"] = config.deviceName;
  doc["version"] = "2.1.0";

  String json;
  serializeJson(doc, json);

  String configTopic = String(config.mqttTopic) + "/config";
  mqttClient.publish(configTopic.c_str(), json.c_str(), true);
}

// ========== ОСНОВНОЙ ЦИКЛ ==========
void loop() {
  server.handleClient();
  handleButton();

  if (isPowerOn) {
    updateEffects();
  }

  if (config.autoplay && isPowerOn) {
    handleAutoPlay();
  }

  // Обработка MQTT
  if (config.mqttEnabled) {
    if (!mqttClient.connected()) {
      unsigned long now = millis();
      if (now - lastMqttReconnect > 5000) {
        connectToMQTT();
        lastMqttReconnect = now;
      }
    } else {
      mqttClient.loop();

      // Периодическая публикация статуса
      unsigned long now = millis();
      if (now - lastStatusPublish > 60000) { // Каждую минуту
        publishMQTTStatus();
        lastStatusPublish = now;
      }
    }
  }
}

void handleButton() {
  if (config.buttonMode == 0) return;

  button.update();

  if (button.pressed()) {
    buttonPressed = true;
    buttonPressTime = millis();

    Serial.println("Кнопка нажата");

    if (config.buttonMode == 1) {
      currentEffect = (currentEffect + 1) % NUM_EFFECTS;
      config.currentEffect = currentEffect;
      saveConfig();
      publishMQTTStatus();
    } else if (config.buttonMode == 2) {
      isPowerOn = !isPowerOn;
      if (!isPowerOn) {
        FastLED.clear();
        FastLED.show();
      }
      publishMQTTStatus();
    }
  }

  if (button.released()) {
    buttonPressed = false;
    unsigned long pressDuration = millis() - buttonPressTime;

    if (config.buttonMode == 1 && pressDuration > 2000) {
      isPowerOn = !isPowerOn;
      if (!isPowerOn) {
        FastLED.clear();
        FastLED.show();
      }
      publishMQTTStatus();
    }
  }
}

void updateEffects() {
  unsigned long currentTime = millis();
  uint16_t delayTime = map(config.speed, 0, 100, 100, 10);

  if (currentTime - lastEffectUpdate >= delayTime) {
    runEffect(currentEffect);
    FastLED.show();
    lastEffectUpdate = currentTime;
  }
}

void handleAutoPlay() {
  unsigned long currentTime = millis();
  uint32_t delayTime = config.autoplayDelay * 1000;

  if (currentTime - lastAutoPlay >= delayTime) {
    currentEffect = (currentEffect + 1) % NUM_EFFECTS;
    config.currentEffect = currentEffect;
    saveConfig();
    publishMQTTStatus();
    lastAutoPlay = currentTime;
  }
}

// ========== ВЕБ-СЕРВЕР ==========
void setupWebServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/config", HTTP_GET, handleConfig);
  server.on("/saveconfig", HTTP_POST, handleSaveConfig);
  server.on("/control", HTTP_POST, handleControl);
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/mqtttest", HTTP_GET, handleMQTTTest);
  server.on("/reset", HTTP_POST, handleReset);
  server.on("/reboot", HTTP_POST, handleReboot);
  server.on("/testpin", HTTP_POST, handleTestPin);
  server.on("/testmatrix", HTTP_POST, handleTestMatrix);

  server.onNotFound([]() {
    server.send(404, "text/plain", "Not Found");
  });

  server.begin();
  Serial.println("HTTP сервер запущен на порту 80");
}

// ========== ОБРАБОТЧИКИ HTTP ==========
void handleRoot() {
  String html = getWebInterface();
  server.send(200, "text/html", html);
}

void handleConfig() {
  StaticJsonDocument<1024> doc;

  // Текущая конфигурация
  doc["dataPin"] = config.dataPin;
  doc["buttonPin"] = config.buttonPin;
  doc["buttonMode"] = config.buttonMode;
  doc["matrixWidth"] = config.matrixWidth;
  doc["matrixHeight"] = config.matrixHeight;
  doc["matrixType"] = config.matrixType;
  doc["currentEffect"] = config.currentEffect;
  doc["brightness"] = config.brightness;
  doc["speed"] = config.speed;
  doc["scale"] = config.scale;
  doc["power"] = config.power;
  doc["autoplay"] = config.autoplay;
  doc["autoplayDelay"] = config.autoplayDelay;
  doc["colorRed"] = config.colorRed;
  doc["colorGreen"] = config.colorGreen;
  doc["colorBlue"] = config.colorBlue;
  doc["palette"] = config.palette;
  doc["mqttEnabled"] = config.mqttEnabled;
  doc["mqttServer"] = config.mqttServer;
  doc["mqttPort"] = config.mqttPort;
  doc["mqttUser"] = config.mqttUser;
  doc["mqttPassword"] = config.mqttPassword;
  doc["mqttTopic"] = config.mqttTopic;
  doc["mqttClientId"] = config.mqttClientId;
  doc["deviceName"] = config.deviceName;
  doc["apPassword"] = config.apPassword;

  // Информация о системе
  doc["freeHeap"] = ESP.getFreeHeap();
  doc["chipId"] = ESP.getChipId();
  doc["sdkVersion"] = ESP.getSdkVersion();
  doc["coreVersion"] = ESP.getCoreVersion();
  doc["flashSize"] = ESP.getFlashChipSize();
  doc["flashSpeed"] = ESP.getFlashChipSpeed();
  doc["cpuFreq"] = ESP.getCpuFreqMHz();
  doc["resetReason"] = ESP.getResetReason();
  doc["uptime"] = millis() / 1000;
  doc["ip"] = WiFi.localIP().toString();
  doc["mac"] = WiFi.macAddress();
  doc["ssid"] = WiFi.SSID();
  doc["rssi"] = WiFi.RSSI();

  // Списки
  JsonArray pins = doc.createNestedArray("pins");
  for (int i = 0; i < NUM_PINS; i++) {
    JsonObject pin = pins.createNestedObject();
    pin["name"] = availablePins[i].name;
    pin["pin"] = availablePins[i].pin;
    pin["description"] = availablePins[i].description;
  }

  JsonArray effects = doc.createNestedArray("effects");
  for (int i = 0; i < NUM_EFFECTS; i++) {
    effects.add(effectNames[i]);
  }

  JsonArray buttonModesArr = doc.createNestedArray("buttonModes");
  for (int i = 0; i < 3; i++) {
    buttonModesArr.add(buttonModes[i]);
  }

  JsonArray matrixTypesArr = doc.createNestedArray("matrixTypes");
  for (int i = 0; i < 3; i++) {
    matrixTypesArr.add(matrixTypes[i]);
  }

  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleSaveConfig() {
  if (server.hasArg("plain")) {
    String body = server.arg("plain");
    StaticJsonDocument<1024> doc;
    DeserializationError error = deserializeJson(doc, body);

    if (!error) {
      bool changed = false;

      // Чтение всех полей
      if (doc.containsKey("dataPin")) {
        config.dataPin = doc["dataPin"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("buttonPin")) {
        config.buttonPin = doc["buttonPin"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("buttonMode")) {
        config.buttonMode = doc["buttonMode"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("matrixWidth")) {
        config.matrixWidth = doc["matrixWidth"].as<uint8_t>();
        NUM_LEDS = config.matrixWidth * config.matrixHeight;
        changed = true;
      }

      if (doc.containsKey("matrixHeight")) {
        config.matrixHeight = doc["matrixHeight"].as<uint8_t>();
        NUM_LEDS = config.matrixWidth * config.matrixHeight;
        changed = true;
      }

      if (doc.containsKey("matrixType")) {
        config.matrixType = doc["matrixType"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("brightness")) {
        config.brightness = doc["brightness"].as<uint8_t>();
        currentBrightness = config.brightness;
        FastLED.setBrightness(currentBrightness);
        changed = true;
      }

      if (doc.containsKey("speed")) {
        config.speed = doc["speed"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("scale")) {
        config.scale = doc["scale"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("autoplay")) {
        config.autoplay = doc["autoplay"].as<bool>();
        changed = true;
      }

      if (doc.containsKey("autoplayDelay")) {
        config.autoplayDelay = doc["autoplayDelay"].as<uint16_t>();
        changed = true;
      }

      if (doc.containsKey("colorRed")) {
        config.colorRed = doc["colorRed"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("colorGreen")) {
        config.colorGreen = doc["colorGreen"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("colorBlue")) {
        config.colorBlue = doc["colorBlue"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("palette")) {
        config.palette = doc["palette"].as<uint8_t>();
        changed = true;
      }

      // MQTT настройки
      if (doc.containsKey("mqttEnabled")) {
        config.mqttEnabled = doc["mqttEnabled"].as<bool>();
        changed = true;
      }

      if (doc.containsKey("mqttServer")) {
        strlcpy(config.mqttServer, doc["mqttServer"].as<const char*>(), sizeof(config.mqttServer));
        changed = true;
      }

      if (doc.containsKey("mqttPort")) {
        config.mqttPort = doc["mqttPort"].as<uint16_t>();
        changed = true;
      }

      if (doc.containsKey("mqttUser")) {
        strlcpy(config.mqttUser, doc["mqttUser"].as<const char*>(), sizeof(config.mqttUser));
        changed = true;
      }

      if (doc.containsKey("mqttPassword")) {
        strlcpy(config.mqttPassword, doc["mqttPassword"].as<const char*>(), sizeof(config.mqttPassword));
        changed = true;
      }

      if (doc.containsKey("mqttTopic")) {
        strlcpy(config.mqttTopic, doc["mqttTopic"].as<const char*>(), sizeof(config.mqttTopic));
        changed = true;
      }

      if (doc.containsKey("mqttClientId")) {
        strlcpy(config.mqttClientId, doc["mqttClientId"].as<const char*>(), sizeof(config.mqttClientId));
        changed = true;
      }

      if (doc.containsKey("deviceName")) {
        strlcpy(config.deviceName, doc["deviceName"].as<const char*>(), sizeof(config.deviceName));
        changed = true;
      }

      if (doc.containsKey("apPassword")) {
        strlcpy(config.apPassword, doc["apPassword"].as<const char*>(), sizeof(config.apPassword));
        changed = true;
      }

      if (changed) {
        saveConfig();

        // Переинициализация при необходимости
        if (doc.containsKey("dataPin") || doc.containsKey("matrixWidth") || doc.containsKey("matrixHeight")) {
          initLEDMatrix();
        }

        if (doc.containsKey("buttonPin") || doc.containsKey("buttonMode")) {
          initButton();
        }

        if (doc.containsKey("mqttEnabled") || doc.containsKey("mqttServer") || doc.containsKey("mqttPort")) {
          initMQTT();
        }

        StaticJsonDocument<256> response;
        response["success"] = true;
        response["message"] = "Настройки сохранены";

        String jsonResponse;
        serializeJson(response, jsonResponse);
        server.send(200, "application/json", jsonResponse);
      } else {
        server.send(200, "application/json", "{\"success\":true,\"message\":\"Нет изменений\"}");
      }
    } else {
      server.send(400, "application/json", "{\"success\":false,\"error\":\"Invalid JSON\"}");
    }
  } else {
    server.send(400, "application/json", "{\"success\":false,\"error\":\"No data\"}");
  }
}

void handleControl() {
  if (server.hasArg("plain")) {
    String body = server.arg("plain");
    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, body);

    if (!error) {
      bool changed = false;

      if (doc.containsKey("effect")) {
        currentEffect = doc["effect"].as<uint8_t>() % NUM_EFFECTS;
        config.currentEffect = currentEffect;
        changed = true;
      }

      if (doc.containsKey("power")) {
        isPowerOn = doc["power"].as<bool>();
        if (!isPowerOn) {
          FastLED.clear();
          FastLED.show();
        }
        changed = true;
      }

      if (doc.containsKey("brightness")) {
        currentBrightness = doc["brightness"].as<uint8_t>();
        FastLED.setBrightness(currentBrightness);
        config.brightness = currentBrightness;
        changed = true;
      }

      if (doc.containsKey("speed")) {
        config.speed = doc["speed"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("scale")) {
        config.scale = doc["scale"].as<uint8_t>();
        changed = true;
      }

      if (doc.containsKey("autoplay")) {
        config.autoplay = doc["autoplay"].as<bool>();
        changed = true;
      }

      if (doc.containsKey("color")) {
        String colorStr = doc["color"].as<String>();
        if (colorStr.length() == 6) {
          uint32_t color = strtoul(colorStr.c_str(), NULL, 16);
          config.colorRed = (color >> 16) & 0xFF;
          config.colorGreen = (color >> 8) & 0xFF;
          config.colorBlue = color & 0xFF;
          changed = true;
        }
      }

      if (doc.containsKey("palette")) {
        config.palette = doc["palette"].as<uint8_t>() % 8;
        changed = true;
      }

      // Тестовые команды
      if (doc.containsKey("test")) {
        String test = doc["test"].as<String>();
        if (test == "all") {
          testAllLEDs();
        } else if (test == "clear") {
          FastLED.clear();
          FastLED.show();
        } else if (test == "grid") {
          testGridPattern();
        } else if (test == "gradient") {
          testGradient();
        }
      }

      if (changed) {
        saveConfig();
        publishMQTTStatus();
      }

      server.send(200, "application/json", "{\"success\":true}");
    } else {
      server.send(400, "application/json", "{\"success\":false,\"error\":\"Invalid JSON\"}");
    }
  } else {
    server.send(400, "application/json", "{\"success\":false,\"error\":\"No data\"}");
  }
}

void handleStatus() {
  StaticJsonDocument<512> doc;

  doc["effect"] = currentEffect;
  doc["effect_name"] = effectNames[currentEffect];
  doc["brightness"] = currentBrightness;
  doc["speed"] = config.speed;
  doc["scale"] = config.scale;
  doc["power"] = isPowerOn;
  doc["autoplay"] = config.autoplay;
  doc["autoplay_delay"] = config.autoplayDelay;

  char colorHex[7];
  sprintf(colorHex, "%02X%02X%02X", config.colorRed, config.colorGreen, config.colorBlue);
  doc["color"] = colorHex;

  doc["palette"] = config.palette;
  doc["mqtt_connected"] = mqttClient.connected();
  doc["mqtt_enabled"] = config.mqttEnabled;
  doc["free_heap"] = ESP.getFreeHeap();
  doc["uptime"] = millis() / 1000;
  doc["ip"] = WiFi.localIP().toString();
  doc["rssi"] = WiFi.RSSI();
  doc["matrix_width"] = config.matrixWidth;
  doc["matrix_height"] = config.matrixHeight;
  doc["total_leds"] = NUM_LEDS;

  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleMQTTTest() {
  StaticJsonDocument<256> doc;

  if (config.mqttEnabled) {
    if (mqttClient.connected()) {
      doc["success"] = true;
      doc["message"] = "MQTT подключен успешно";
    } else {
      doc["success"] = false;
      doc["message"] = "MQTT не подключен, состояние: " + String(mqttClient.state());
    }
  } else {
    doc["success"] = false;
    doc["message"] = "MQTT отключен в настройках";
  }

  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleReset() {
  resetConfig();
  loadConfig();
  initLEDMatrix();
  initButton();
  initMQTT();

  server.send(200, "application/json", "{\"success\":true,\"message\":\"Настройки сброшены\"}");
}

void handleReboot() {
  server.send(200, "application/json", "{\"success\":true,\"message\":\"Перезагрузка...\"}");
  delay(1000);
  ESP.restart();
}

void handleTestPin() {
  if (server.hasArg("plain")) {
    String body = server.arg("plain");
    StaticJsonDocument<256> doc;
    DeserializationError error = deserializeJson(doc, body);

    if (!error && doc.containsKey("pin") && doc.containsKey("type")) {
      uint8_t pin = doc["pin"];
      String type = doc["type"].as<String>();

      StaticJsonDocument<256> response;

      // Проверка валидности пина
      bool validPin = false;
      for (int i = 0; i < NUM_PINS; i++) {
        if (availablePins[i].pin == pin) {
          validPin = true;
          break;
        }
      }

      if (!validPin) {
        response["success"] = false;
        response["message"] = "Неверный пин";
      } else {
        if (type == "data") {
          // Тест пина данных - быстрое мигание
          testDataPin(pin);
          response["success"] = true;
          response["message"] = "Тест пина данных завершен";
        } else if (type == "button") {
          // Тест пина кнопки
          testButtonPin(pin);
          response["success"] = true;
          response["message"] = "Тест пина кнопки завершен";
        } else {
          response["success"] = false;
          response["message"] = "Неизвестный тип теста";
        }
      }

      String json;
      serializeJson(response, json);
      server.send(200, "application/json", json);
    } else {
      server.send(400, "application/json", "{\"success\":false,\"error\":\"Invalid request\"}");
    }
  } else {
    server.send(400, "application/json", "{\"success\":false,\"error\":\"No data\"}");
  }
}

void handleTestMatrix() {
  testMatrixConfig();
  server.send(200, "application/json", "{\"success\":true,\"message\":\"Тест матрицы запущен\"}");
}

// ========== ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ ==========
String getPinName(uint8_t pin) {
  for (int i = 0; i < NUM_PINS; i++) {
    if (availablePins[i].pin == pin) {
      return String(availablePins[i].name);
    }
  }
  return String(pin);
}

uint16_t XY(uint8_t x, uint8_t y) {
  if (x >= config.matrixWidth) x = config.matrixWidth - 1;
  if (y >= config.matrixHeight) y = config.matrixHeight - 1;

  switch (config.matrixType) {
    case 0: // Змейка
      if (y % 2 == 0) {
        return y * config.matrixWidth + x;
      } else {
        return y * config.matrixWidth + (config.matrixWidth - 1 - x);
      }

    case 1: // Зигзаг
      return y * config.matrixWidth + x;

    case 2: // Прямая
      return y * config.matrixWidth + x;

    default:
      return y * config.matrixWidth + x;
  }
}

// ========== ТЕСТОВЫЕ ФУНКЦИИ ==========
void testDataPin(uint8_t pin) {
  // Сохраняем текущий пин
  uint8_t oldPin = config.dataPin;

  // Временно меняем на тестовый
  config.dataPin = pin;
  initLEDMatrix();

  // Тестовый эффект
  for (int i = 0; i < 3; i++) {
    fill_solid(leds, NUM_LEDS, CRGB::Red);
    FastLED.show();
    delay(300);

    fill_solid(leds, NUM_LEDS, CRGB::Green);
    FastLED.show();
    delay(300);

    fill_solid(leds, NUM_LEDS, CRGB::Blue);
    FastLED.show();
    delay(300);
  }

  FastLED.clear();
  FastLED.show();

  // Возвращаем оригинальный пин
  config.dataPin = oldPin;
  initLEDMatrix();
}

void testButtonPin(uint8_t pin) {
  pinMode(pin, INPUT_PULLUP);

  Serial.print("Тестирование пина ");
  Serial.println(pin);

  for (int i = 0; i < 10; i++) {
    int state = digitalRead(pin);
    Serial.print("Состояние: ");
    Serial.println(state);
    delay(200);
  }
}

void testAllLEDs() {
  // Последовательное включение всех светодиодов
  for (int i = 0; i < NUM_LEDS; i++) {
    FastLED.clear();
    leds[i] = CRGB::White;
    FastLED.show();
    delay(30);
  }

  FastLED.clear();
  FastLED.show();
}

void testGridPattern() {
  // Шахматный узор
  for (int y = 0; y < config.matrixHeight; y++) {
    for (int x = 0; x < config.matrixWidth; x++) {
      if ((x + y) % 2 == 0) {
        leds[XY(x, y)] = CRGB::Red;
      } else {
        leds[XY(x, y)] = CRGB::Blue;
      }
    }
  }
  FastLED.show();
  delay(2000);
  FastLED.clear();
  FastLED.show();
}

void testGradient() {
  // Градиент радуги
  for (int y = 0; y < config.matrixHeight; y++) {
    for (int x = 0; x < config.matrixWidth; x++) {
      uint8_t hue = map(x + y, 0, config.matrixWidth + config.matrixHeight, 0, 255);
      leds[XY(x, y)] = CHSV(hue, 255, 255);
    }
  }
  FastLED.show();
  delay(2000);
  FastLED.clear();
  FastLED.show();
}

void testMatrixConfig() {
  FastLED.clear();

  // Рисуем рамку
  for (int x = 0; x < config.matrixWidth; x++) {
    leds[XY(x, 0)] = CRGB::Red;
    leds[XY(x, config.matrixHeight - 1)] = CRGB::Red;
  }

  for (int y = 0; y < config.matrixHeight; y++) {
    leds[XY(0, y)] = CRGB::Green;
    leds[XY(config.matrixWidth - 1, y)] = CRGB::Green;
  }

  // Рисуем крестик
  int size = min(config.matrixWidth, config.matrixHeight);
  for (int i = 0; i < size; i++) {
    leds[XY(i, i)] = CRGB::Blue;
    leds[XY(config.matrixWidth - 1 - i, i)] = CRGB::Blue;
  }

  FastLED.show();
  delay(3000);
  FastLED.clear();
  FastLED.show();
}

// ========== ЭФФЕКТЫ (упрощенные реализации) ==========
void runEffect(uint8_t effectIndex) {
  // Базовая реализация некоторых эффектов
  switch (effectIndex % 20) {
    case 0: fireEffect(); break;
    case 1: rainbowEffect(); break;
    case 2: colorFlowEffect(); break;
    case 3: madnessEffect(); break;
    case 4: cloudsEffect(); break;
    case 5: lavaEffect(); break;
    case 6: plasmaEffect(); break;
    case 7: matrixEffect(); break;
    case 8: confettiEffect(); break;
    case 9: gradientEffect(); break;
    case 10: pulseEffect(); break;
    case 11: solidColorEffect(); break;
    case 12: snowEffect(); break;
    case 13: firefliesEffect(); break;
    case 14: starfallEffect(); break;
    case 15: wavesEffect(); break;
    case 16: spiralEffect(); break;
    case 17: geometryEffect(); break;
    case 18: lightMusicEffect(); break;
    case 19: clockEffect(); break;
    default: solidColorEffect(); break;
  }
}

void fireEffect() {
  static byte heat[MAX_LEDS];
  static uint32_t lastFireUpdate = 0;

  if (millis() - lastFireUpdate > 50) {
    // Охлаждение
    for (int i = 0; i < NUM_LEDS; i++) {
      heat[i] = qsub8(heat[i], random8(0, 3));
    }

    // Распространение тепла
    for (int i = NUM_LEDS - 1; i >= 2; i--) {
      heat[i] = (heat[i - 1] + heat[i - 2] + heat[i - 2]) / 3;
    }

    // Искры
    if (random8() < config.speed / 2) {
      int y = random8(config.matrixHeight / 2);
      heat[XY(random8(config.matrixWidth), y)] = random8(160, 255);
    }

    lastFireUpdate = millis();
  }

  // Отображение
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = HeatColor(heat[i]);
  }
}

void rainbowEffect() {
  static uint8_t hue = 0;
  hue += config.speed / 20;

  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CHSV((i * 10 + hue) % 255, 255, 255);
  }
}

void colorFlowEffect() {
  static uint8_t offset = 0;
  offset += config.speed / 30;

  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CHSV((i * 5 + offset) % 255, 255, 255);
  }
}

void madnessEffect() {
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CHSV(random8(), 255, 255);
  }
}

void cloudsEffect() {
  static uint8_t hue = 0;
  hue += config.speed / 40;

  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CHSV(hue + random8(32), random8(128, 255), random8(150, 255));
  }
}

void lavaEffect() {
  static byte lava[MAX_LEDS];

  for (int i = 0; i < NUM_LEDS; i++) {
    lava[i] = beatsin8(config.speed + i % 7, 32, 255);
    leds[i] = HeatColor(lava[i]);
  }
}

void plasmaEffect() {
  static uint16_t phase = 0;
  phase += config.speed / 10;

  for (int y = 0; y < config.matrixHeight; y++) {
    for (int x = 0; x < config.matrixWidth; x++) {
      uint8_t value = sin8(x * 23 + phase) + sin8(y * 27 + phase * 2);
      leds[XY(x, y)] = CHSV(value, 255, 255);
    }
  }
}

void matrixEffect() {
  static uint32_t lastMatrixUpdate = 0;

  if (millis() - lastMatrixUpdate > (100 - config.speed)) {
    // Сдвиг вниз
    for (int y = config.matrixHeight - 1; y > 0; y--) {
      for (int x = 0; x < config.matrixWidth; x++) {
        leds[XY(x, y)] = leds[XY(x, y - 1)];
      }
    }

    // Новые капли
    for (int x = 0; x < config.matrixWidth; x++) {
      if (random8() < 5) {
        leds[XY(x, 0)] = CRGB::Green;
      } else {
        leds[XY(x, 0)] = CRGB::Black;
      }
    }

    // Затухание
    fadeToBlackBy(leds, NUM_LEDS, 30);

    lastMatrixUpdate = millis();
  }
}

void confettiEffect() {
  fadeToBlackBy(leds, NUM_LEDS, 10);

  if (random8() < config.speed / 2) {
    int pos = random16(NUM_LEDS);
    leds[pos] = CHSV(random8(), 255, 255);
  }
}

void gradientEffect() {
  for (int y = 0; y < config.matrixHeight; y++) {
    uint8_t hue = map(y, 0, config.matrixHeight, 0, 255);
    CRGB color = CHSV(hue, 255, 255);

    for (int x = 0; x < config.matrixWidth; x++) {
      leds[XY(x, y)] = color;
    }
  }
}

void pulseEffect() {
  static uint8_t pulse = 0;
  pulse = beatsin8(config.speed / 5, 50, 255);

  CRGB color(config.colorRed, config.colorGreen, config.colorBlue);
  color.nscale8(pulse);
  fill_solid(leds, NUM_LEDS, color);
}

void solidColorEffect() {
  CRGB color(config.colorRed, config.colorGreen, config.colorBlue);
  fill_solid(leds, NUM_LEDS, color);
}

void snowEffect() {
  fadeToBlackBy(leds, NUM_LEDS, 20);

  for (int i = 0; i < config.scale / 10; i++) {
    int pos = random16(NUM_LEDS);
    leds[pos] = CRGB::White;
  }
}

void firefliesEffect() {
  fadeToBlackBy(leds, NUM_LEDS, 10);

  for (int i = 0; i < config.scale / 5; i++) {
    int pos = random16(NUM_LEDS);
    leds[pos] = CHSV(random8(), 255, 255);
  }
}

void starfallEffect() {
  fadeToBlackBy(leds, NUM_LEDS, 30);

  static int starPos = 0;
  static uint8_t starHue = 0;

  starPos = (starPos + 1) % NUM_LEDS;
  if (starPos == 0) starHue = random8();

  for (int i = 0; i < config.scale / 10; i++) {
    int trail = starPos - i * config.matrixWidth;
    if (trail >= 0) {
      leds[trail] = CHSV(starHue, 255, 255 - i * 50);
    }
  }
}

void wavesEffect() {
  static uint8_t wave = 0;
  wave += config.speed / 20;

  for (int y = 0; y < config.matrixHeight; y++) {
    for (int x = 0; x < config.matrixWidth; x++) {
      uint8_t value = sin8(x * 10 + wave) + sin8(y * 10 + wave);
      leds[XY(x, y)] = CHSV(value, 255, 255);
    }
  }
}

void spiralEffect() {
  static uint8_t angle = 0;
  angle += config.speed / 10;

  FastLED.clear();

  for (float r = 0; r < 7; r += 0.5) {
    float a = angle * PI / 128 + r;
    int x = config.matrixWidth / 2 + cos(a) * r;
    int y = config.matrixHeight / 2 + sin(a) * r;

    if (x >= 0 && x < config.matrixWidth && y >= 0 && y < config.matrixHeight) {
      leds[XY(x, y)] = CHSV(angle + r * 20, 255, 255);
    }
  }
}

void geometryEffect() {
  static uint8_t hue = 0;

  for (int y = 0; y < config.matrixHeight; y++) {
    for (int x = 0; x < config.matrixWidth; x++) {
      uint8_t value = (x * y + millis() / (110 - config.speed)) % 255;
      leds[XY(x, y)] = CHSV(hue + value, 255, 255);
    }
  }

  hue += config.speed / 50;
}

void lightMusicEffect() {
  static uint8_t lastSound = 0;
  uint8_t soundLevel = map(config.scale, 0, 100, 0, config.matrixHeight);

  for (int x = 0; x < config.matrixWidth; x++) {
    uint8_t height = beatsin8(config.speed + x * 3, 0, soundLevel);
    for (int y = 0; y < config.matrixHeight; y++) {
      if (y < height) {
        leds[XY(x, y)] = CHSV(map(y, 0, config.matrixHeight, 0, 255), 255, 255);
      } else {
        leds[XY(x, y)] = CRGB::Black;
      }
    }
  }
}

void clockEffect() {
  uint32_t m = millis() / 1000;
  uint8_t sec = m % 60;
  uint8_t min = (m / 60) % 60;
  uint8_t hour = (m / 3600) % 12;

  FastLED.clear();

  // Циферблат
  for (int i = 0; i < 12; i++) {
    float angle = i * 30 * PI / 180;
    int x = config.matrixWidth / 2 + cos(angle) * 6;
    int y = config.matrixHeight / 2 + sin(angle) * 6;
    leds[XY(x, y)] = CRGB::Blue;
  }

  // Стрелки
  float hourAngle = hour * 30 * PI / 180;
  float minAngle = min * 6 * PI / 180;
  float secAngle = sec * 6 * PI / 180;

  // Рисуем стрелки линиями
  drawLine(config.matrixWidth / 2, config.matrixHeight / 2,
           config.matrixWidth / 2 + cos(hourAngle) * 4,
           config.matrixHeight / 2 + sin(hourAngle) * 4, CRGB::Red);

  drawLine(config.matrixWidth / 2, config.matrixHeight / 2,
           config.matrixWidth / 2 + cos(minAngle) * 6,
           config.matrixHeight / 2 + sin(minAngle) * 6, CRGB::Green);

  drawLine(config.matrixWidth / 2, config.matrixHeight / 2,
           config.matrixWidth / 2 + cos(secAngle) * 6,
           config.matrixHeight / 2 + sin(secAngle) * 6, CRGB::Yellow);
}

void drawLine(int x0, int y0, int x1, int y1, CRGB color) {
  int dx = abs(x1 - x0);
  int dy = abs(y1 - y0);
  int sx = (x0 < x1) ? 1 : -1;
  int sy = (y0 < y1) ? 1 : -1;
  int err = dx - dy;

  while (true) {
    if (x0 >= 0 && x0 < config.matrixWidth && y0 >= 0 && y0 < config.matrixHeight) {
      leds[XY(x0, y0)] = color;
    }

    if (x0 == x1 && y0 == y1) break;

    int e2 = 2 * err;
    if (e2 > -dy) {
      err -= dy;
      x0 += sx;
    }
    if (e2 < dx) {
      err += dx;
      y0 += sy;
    }
  }
}

// ========== ВЕБ-ИНТЕРФЕЙС (сокращенная версия) ==========
String getWebInterface() {
  // Генерируем HTML интерфейс
  // Полная версия HTML слишком большая для включения в код
  // Здесь представлена сокращенная версия

  String html = R"=====(
<!DOCTYPE html>
<html lang="ru">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>FireLamp Matrix Controller</title>
    <style>
        body { font-family: Arial, sans-serif; margin: 20px; }
        .container { max-width: 1200px; margin: 0 auto; }
        .tabs { display: flex; margin-bottom: 20px; }
        .tab { padding: 10px 20px; cursor: pointer; border: 1px solid #ccc; }
        .tab.active { background: #007bff; color: white; }
        .tab-content { display: none; padding: 20px; border: 1px solid #ccc; }
        .tab-content.active { display: block; }
        .control-group { margin-bottom: 15px; }
        label { display: block; margin-bottom: 5px; }
        input, select, button { width: 100%; padding: 8px; margin-bottom: 10px; }
        .status-bar { background: #f0f0f0; padding: 15px; margin-bottom: 20px; }
        .grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 20px; }
        @media (max-width: 768px) { .grid { grid-template-columns: 1fr; } }
    </style>
</head>
<body>
    <div class="container">
        <h1>FireLamp Matrix Controller</h1>

        <div class="status-bar">
            <div>IP: <span id="ip">...</span></div>
            <div>Эффект: <span id="effect-name">...</span></div>
            <div>Яркость: <span id="brightness">...</span>%</div>
            <div>MQTT: <span id="mqtt-status">Отключен</span></div>
        </div>

        <div class="tabs">
            <div class="tab active" onclick="showTab('effects')">Эффекты</div>
            <div class="tab" onclick="showTab('pins')">Пины</div>
            <div class="tab" onclick="showTab('matrix')">Матрица</div>
            <div class="tab" onclick="showTab('mqtt')">MQTT</div>
            <div class="tab" onclick="showTab('network')">Сеть</div>
        </div>

        <div id="tab-effects" class="tab-content active">
            <div class="grid">
                <div>
                    <h3>Основные настройки</h3>
                    <div class="control-group">
                        <label>Эффект:</label>
                        <select id="effect-select"></select>
                    </div>
                    <div class="control-group">
                        <label>Скорость: <span id="speed-value">50</span></label>
                        <input type="range" id="speed" min="1" max="100" value="50">
                    </div>
                    <button onclick="applySettings()">Применить</button>
                </div>
            </div>
        </div>

        <div id="tab-mqtt" class="tab-content">
            <div class="grid">
                <div>
                    <h3>Настройки MQTT</h3>
                    <div class="control-group">
                        <label><input type="checkbox" id="mqtt-enabled"> Включить MQTT</label>
                    </div>
                    <div class="control-group">
                        <label>Сервер:</label>
                        <input type="text" id="mqtt-server" placeholder="mqtt.server.com">
                    </div>
                    <div class="control-group">
                        <label>Порт:</label>
                        <input type="number" id="mqtt-port" value="1883">
                    </div>
                    <button onclick="saveMQTT()">Сохранить</button>
                    <button onclick="testMQTT()">Тест подключения</button>
                </div>
            </div>
        </div>
    </div>

    <script>
        function showTab(tabName) {
            document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
            document.querySelectorAll('.tab-content').forEach(c => c.classList.remove('active'));

            document.querySelector(`[onclick="showTab('${tabName}')"]`).classList.add('active');
            document.getElementById('tab-' + tabName).classList.add('active');

            if (tabName === 'mqtt') loadMQTTSettings();
        }

        async function loadMQTTSettings() {
            const response = await fetch('/config');
            const data = await response.json();

            document.getElementById('mqtt-enabled').checked = data.mqttEnabled;
            document.getElementById('mqtt-server').value = data.mqttServer;
            document.getElementById('mqtt-port').value = data.mqttPort;
        }

        async function saveMQTT() {
            const settings = {
                mqttEnabled: document.getElementById('mqtt-enabled').checked,
                mqttServer: document.getElementById('mqtt-server').value,
                mqttPort: parseInt(document.getElementById('mqtt-port').value)
            };

            await fetch('/saveconfig', {
                method: 'POST',
                headers: {'Content-Type': 'application/json'},
                body: JSON.stringify(settings)
            });

            alert('Настройки MQTT сохранены');
        }

        async function testMQTT() {
            const response = await fetch('/mqtttest');
            const data = await response.json();
            alert(data.message);
        }

        // Загрузка при старте
        window.onload = function() {
            loadStatus();
            setInterval(loadStatus, 5000);
        };

        async function loadStatus() {
            const response = await fetch('/status');
            const data = await response.json();

            document.getElementById('ip').textContent = data.ip;
            document.getElementById('effect-name').textContent = data.effect_name;
            document.getElementById('brightness').textContent = Math.round(data.brightness/255*100);
            document.getElementById('mqtt-status').textContent =
                data.mqtt_connected ? 'Подключен' : 'Отключен';
        }
    </script>
</body>
</html>
)=====";

  return html;
}