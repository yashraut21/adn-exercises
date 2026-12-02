
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_BME280.h>
#include <PubSubClient.h>
#include <cstring>

#define LED_PIN LED_BUILTIN
#define LED_ON HIGH
#define LED_OFF LOW

const char* WIFI_SSID = "ADN-IOT";
const char* WIFI_PASSWORD = "WBNuyawB2a";

const char* MQTT_SERVER = "192.168.0.1";
const char* MQTT_CLIENT_ID = "adn-groupXY";
const char* MQTT_USERNAME = "adn-groupXY";
const char* MQTT_TOPIC = "adn/groupXY/temp";

WiFiClient espClient;
PubSubClient mqttClient(espClient);
Adafruit_BME280 bme;

unsigned long previousPublishMillis = 0;
unsigned long previousReconnectMillis = 0;
unsigned long previousBlinkMillis = 0;

const unsigned long PUBLISH_INTERVAL = 30000;
const unsigned long RECONNECT_INTERVAL = 5000;
const unsigned long BLINK_INTERVAL = 500;

bool ledState = false;

static_assert(sizeof(float) == 4, "Float must be 4 bytes");

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LED_OFF);

    WiFi.mode(WIFI_STA);
    WiFi.setHostname(MQTT_CLIENT_ID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    mqttClient.setServer(MQTT_SERVER, 1883);

    if (!bme.begin(0x76)) {
        Serial.println("BME280 not found!");
        while (true) delay(1000);
    }
}

void loop() {
    unsigned long currentMillis = millis();

    // Connecting state: blink LED
    if (WiFi.status() != WL_CONNECTED) {
        if (currentMillis - previousBlinkMillis >= BLINK_INTERVAL) {
            previousBlinkMillis = currentMillis;
            ledState = !ledState;
            digitalWrite(LED_PIN, ledState ? LED_ON : LED_OFF);
        }

        if (currentMillis - previousReconnectMillis >= RECONNECT_INTERVAL) {
            previousReconnectMillis = currentMillis;
            WiFi.reconnect();
        }

        return;
    }

    if (!mqttClient.connected()) {
        if (currentMillis - previousReconnectMillis >= RECONNECT_INTERVAL) {
            previousReconnectMillis = currentMillis;
            mqttClient.connect(MQTT_CLIENT_ID, MQTT_USERNAME, nullptr);
        }

        if (currentMillis - previousBlinkMillis >= BLINK_INTERVAL) {
            previousBlinkMillis = currentMillis;
            ledState = !ledState;
            digitalWrite(LED_PIN, ledState ? LED_ON : LED_OFF);
        }

        return;
    }

    // Connected state: LED continuously ON
    digitalWrite(LED_PIN, LED_ON);
    mqttClient.loop();

    // Publish all three values every 30 seconds
    if (currentMillis - previousPublishMillis >= PUBLISH_INTERVAL) {
        previousPublishMillis = currentMillis;

        float temperature = bme.readTemperature();
        float humidity = bme.readHumidity();
        float pressure = bme.readPressure() / 100.0F;

        char payload[3 * sizeof(float)];

        memcpy(payload, &temperature, sizeof(float));
        memcpy(payload + 4, &humidity, sizeof(float));
        memcpy(payload + 8, &pressure, sizeof(float));

        mqttClient.publish(MQTT_TOPIC, (uint8_t*)payload, sizeof(payload));

        Serial.print("Temperature: ");
        Serial.print(temperature);
        Serial.println(" °C");

        Serial.print("Humidity: ");
        Serial.print(humidity);
        Serial.println(" %");

        Serial.print("Pressure: ");
        Serial.print(pressure);
        Serial.println(" hPa");
    }
}
