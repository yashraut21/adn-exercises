#include <Arduino.h>
#include <WiFi.h>
#include <HardwareSerial.h>
#include "TinyGPS++.h"

#define LED_PIN LED_BUILTIN
#define LED_ON HIGH
#define LED_OFF LOW

// Set to 1 if red PPS LED blinks at 4 Hz without a fix and you need the assignment fallback values
#define USE_FALLBACK_COORDS 0

const char* WIFI_SSID = "ADN-IOT";
const char* WIFI_PASSWORD = "WBNuyawB2a";
const char* DEVICE_HOSTNAME = "adn-group43";

HardwareSerial gpsSerial(1);
TinyGPSPlus gps;

unsigned long previousPrintMillis = 0;
unsigned long previousReconnectMillis = 0;
unsigned long previousBlinkMillis = 0;

const unsigned long PRINT_INTERVAL = 2000;
const unsigned long RECONNECT_INTERVAL = 5000;
const unsigned long BLINK_INTERVAL = 500;

bool ledState = false;

void updateStatusLed(unsigned long currentMillis, bool connected) {
    if (connected) {
        digitalWrite(LED_PIN, LED_ON);
        ledState = true;
        return;
    }

    if (currentMillis - previousBlinkMillis >= BLINK_INTERVAL) {
        previousBlinkMillis = currentMillis;
        ledState = !ledState;
        digitalWrite(LED_PIN, ledState ? LED_ON : LED_OFF);
    }
}

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LED_OFF);

    WiFi.mode(WIFI_STA);
    WiFi.setHostname(DEVICE_HOSTNAME);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    gpsSerial.begin(9600, SERIAL_8N1, 16, 17);
    delay(1000);
}

void loop() {
    unsigned long currentMillis = millis();

    if (WiFi.status() != WL_CONNECTED) {
        updateStatusLed(currentMillis, false);
        if (currentMillis - previousReconnectMillis >= RECONNECT_INTERVAL) {
            previousReconnectMillis = currentMillis;
            WiFi.reconnect();
        }
    } else {
        updateStatusLed(currentMillis, true);
    }

    while (gpsSerial.available() > 0) {
        gps.encode(gpsSerial.read());
    }

    if (currentMillis - previousPrintMillis >= PRINT_INTERVAL) {
        previousPrintMillis = currentMillis;

#if USE_FALLBACK_COORDS
        double latitude = 49.573796;
        double longitude = 11.026791;
        uint32_t age = static_cast<uint32_t>(500);
#else
        double latitude = gps.location.lat();
        double longitude = gps.location.lng();
        uint32_t age = gps.location.age();
#endif

        double altitude = gps.altitude.meters();
        uint32_t hdop = gps.hdop.value();
        uint32_t satellites = gps.satellites.value();
        uint32_t failedChecksums = gps.failedChecksum();
        uint32_t processedChars = gps.charsProcessed();

        Serial.print("Lat: ");
        Serial.print(latitude, 6);
        Serial.print(" | Lng: ");
        Serial.print(longitude, 6);
        Serial.print(" | Alt (m): ");
        Serial.print(altitude, 2);
        Serial.print(" | HDOP: ");
        Serial.print(hdop);
        Serial.print(" | Sats: ");
        Serial.print(satellites);
        Serial.print(" | Age (ms): ");
        Serial.print(age);
        Serial.print(" | Failed Checksums: ");
        Serial.print(failedChecksums);
        Serial.print(" | Processed Chars: ");
        Serial.println(processedChars);
    }
}
