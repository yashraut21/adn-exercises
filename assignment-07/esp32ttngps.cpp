#include <Arduino.h>
#include <HardwareSerial.h>
#include <WiMODLoRaWAN.h>
#include "TinyGPS++.h"

// Set to 1 only for indoor testing when PPS LED blinks at 4 Hz without a satellite fix;
// set back to 0 for live GPS function calls once positioned.
#define USE_FALLBACK_COORDS 0

// WiMOD LoRaWAN (UART2)
HardwareSerial loraSerial(2);
#define WIMOD_IF    loraSerial
#define WIMOD_IF_RX 23
#define WIMOD_IF_TX 05
#define PC_IF       Serial

WiMODLoRaWAN wimod(WIMOD_IF);

// GPS (UART1)
HardwareSerial gpsSerial(1);
TinyGPSPlus gps;

// Replace with your TTN JoinEUI (AppEUI) and generated AppKey
const unsigned char APPEUI[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
const unsigned char APPKEY[] = { 0xAB, 0xCD, 0xEF, 0x12, 0x34, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF, 0x12, 0x34, 0x45, 0x67, 0x89 };

// LoRa app
boolean sendLora;
unsigned long lastSent = 0;
#define loraBytesSize 11
byte loraBytes[loraBytesSize];

typedef enum TModemState {
    ModemState_Disconnected = 0,
    ModemState_ConnectRequestSent,
    ModemState_Connected,
    ModemState_FailedToConnect,
} TModemState;

typedef struct TRuntimeInfo {
    TModemState ModemState;
} TRuntimeInfo;

TRuntimeInfo RIB = { };
static TWiMODLORAWAN_TX_Data txData;

void debugMsg(String msg) { PC_IF.print(msg); }
void debugMsg(int a) { PC_IF.print(a, DEC); }
void debugMsgChar(char c) { PC_IF.print(c); }
void debugMsgHex(int a) {
    if (a < 0x10) {
        PC_IF.print(F("0"));
    }
    PC_IF.print(a, HEX);
}

void print_lora_config() {
  TWiMODLORAWAN_RadioStackConfig radioCfgnew;
  wimod.GetRadioStackConfig(&radioCfgnew);
  PC_IF.print("DataRateIndex: "); PC_IF.println(radioCfgnew.DataRateIndex);
  PC_IF.print("TXPowerLevel: "); PC_IF.println(radioCfgnew.TXPowerLevel);
  PC_IF.print("Options: "); PC_IF.println(radioCfgnew.Options);
  PC_IF.print("-> ADR: "); PC_IF.println(radioCfgnew.Options & LORAWAN_STK_OPTION_ADR);
  PC_IF.print("-> DUTYCYCLE: "); PC_IF.println(radioCfgnew.Options & LORAWAN_STK_OPTION_DUTY_CYCLE_CTRL);
  PC_IF.print("BandIndex: "); PC_IF.println(radioCfgnew.BandIndex);
}

void config_lora_radio() {
  TWiMODLORAWAN_RadioStackConfig radioCfg;
  wimod.GetRadioStackConfig(&radioCfg);
  TWiMODLRResultCodes res;
  UINT8 sta;
  radioCfg.DataRateIndex = LoRaWAN_DataRate_EU868_LoRa_SF7_125kHz; // SF7
  radioCfg.TXPowerLevel = 16;
  radioCfg.Options = LORAWAN_STK_OPTION_DUTY_CYCLE_CTRL; // ADR off
  radioCfg.PowerSavingMode = 1;
  radioCfg.Retransmissions = 7;
  radioCfg.BandIndex = LORAWAN_BAND_EU_868_RX2_SF9;
  Serial.print("Radio config successful, when 100 shown: ");
  Serial.print(wimod.SetRadioStackConfig(&radioCfg, &res, &sta));
  Serial.print(res);
  Serial.println(sta);
  delay(500);
  print_lora_config();
}

void onJoinTx(TWiMODLR_HCIMessage& rxMsg) {
    TWiMODLORAWAN_TxIndData txData;
    wimod.convert(rxMsg, &txData);
    debugMsg(F("joining attempt: "));
    debugMsg((int) txData.NumTxPackets);
    debugMsg(F("\n"));
}

void onJoinedNwk(TWiMODLR_HCIMessage& rxMsg) {
    TWiMODLORAWAN_RX_JoinedNwkData joinedData;
    debugMsg(F("Join-Indication received.\n"));

    if (wimod.convert(rxMsg, &joinedData)) {
        if ((LORAWAN_JOIN_NWK_IND_FORMAT_STATUS_JOIN_OK == joinedData.StatusFormat)
                || (LORAWAN_JOIN_NWK_IND_FORMAT_STATUS_JOIN_OK_CH_INFO == joinedData.StatusFormat)) {
            RIB.ModemState = ModemState_Connected;
            debugMsg(F("Device has joined a network.\n"));
            debugMsg(F("New Device address is: "));
            debugMsg((int) joinedData.DeviceAddress);
            debugMsg(F("\n"));
        } else {
            RIB.ModemState = ModemState_FailedToConnect;
            debugMsg(F("Failed to join a network.\n"));
        }
    }
}

void onRxData(TWiMODLR_HCIMessage& rxMsg) {
  debugMsg("Rx-Data Indication received.\n");
  TWiMODLORAWAN_RX_Data radioRxMsg;
  if (wimod.convert(rxMsg, &radioRxMsg)) {
    if (radioRxMsg.StatusFormat & LORAWAN_FORMAT_ACK_RECEIVED) {
      debugMsg(F("Ack-Packet received."));
    }
    if (radioRxMsg.Length > 0) {
      debugMsg(F("Rx-Message: ["));
      debugMsg(radioRxMsg.Length);
      debugMsg(F("]: "));
      for (int i = 0; i < radioRxMsg.Length; i++) {
        debugMsgHex(radioRxMsg.Payload[i]);
        debugMsg(F(" "));
      }
      debugMsg(F("\n"));
    } else {
      debugMsg(F("\n"));
    }
  }
}

void printDeviceEui() {
  uint8_t deviceEui[8] = { 0 };
  TWiMODLRResultCodes res;
  UINT8 sta;

  if (wimod.GetDeviceEUI(deviceEui, &res, &sta)) {
    debugMsg(F("Device EUI: "));
    for (int i = 0; i < 8; i++) {
      debugMsgHex(deviceEui[i]);
      if (i < 7) {
        debugMsg(F(" "));
      }
    }
    debugMsg(F("\n"));
  } else {
    debugMsg(F("Failed to read Device EUI\n"));
  }
}

void setup() {
  pinMode(BUILTIN_LED, OUTPUT);
  PC_IF.begin(115200);

  // GPS init (from Assignment 6.2)
  gpsSerial.begin(9600, SERIAL_8N1, 16, 17);
  delay(1000);
  Serial.println("hello world");
  // LoRa init
  WIMOD_IF.begin(WIMOD_LORAWAN_SERIAL_BAUDRATE, SERIAL_8N1, WIMOD_IF_RX, WIMOD_IF_TX);
  wimod.begin();
  delay(100); wimod.Reset(); delay(100);
  wimod.DeactivateDevice();

  debugMsg(F("Ping WiMOD: "));
  if (wimod.Ping() != true) {
      debugMsg(F("FAILED\n"));
  } else {
      debugMsg(F("OK.\n"));
      printDeviceEui();
      debugMsg(F("Starting join OTAA procedure...\n"));
      config_lora_radio();

      TWiMODLORAWAN_JoinParams joinParams;
      memcpy(joinParams.AppEUI, APPEUI, 8);
      memcpy(joinParams.AppKey, APPKEY, 16);
      wimod.SetJoinParameter(joinParams);

      wimod.RegisterJoinedNwkIndicationClient(onJoinedNwk);
      wimod.RegisterJoinTxIndicationClient(onJoinTx);
      wimod.RegisterRxUDataIndicationClient(onRxData);

      if (wimod.JoinNetwork()) {
        RIB.ModemState = ModemState_ConnectRequestSent;
        debugMsg(F("...waiting for nwk response...\n"));
      } else {
        debugMsg("Error sending join request: ");
        debugMsg((int) wimod.GetLastResponseStatus());
        debugMsg(F("\n"));
      }
  }
}

void loop() {
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }

#if USE_FALLBACK_COORDS
  double lat = 49.573796;
  double lng = 11.026791;
  uint32_t age = 500;
#else
  double lat = gps.location.lat();
  double lng = gps.location.lng();
  uint32_t age = gps.location.age();
#endif

  sendLora = true;
  if (millis() - lastSent < 15000) sendLora = false;
  if (RIB.ModemState != ModemState_Connected) sendLora = false;
  if (age >= 1000) sendLora = false;
  if (lat == 0.0) sendLora = false;

  if (sendLora) digitalWrite(BUILTIN_LED, HIGH); else digitalWrite(BUILTIN_LED, LOW);

  if (sendLora) {
    // Encode 11-byte GPS payload (from Exercise 7 slide 17)
    uint32_t latitudeBinary = (uint32_t)((lat + 90.0) * 10000000.0);
    loraBytes[0] = (latitudeBinary >> 24) & 0xFF;
    loraBytes[1] = (latitudeBinary >> 16) & 0xFF;
    loraBytes[2] = (latitudeBinary >> 8) & 0xFF;
    loraBytes[3] = latitudeBinary & 0xFF;

    uint32_t longitudeBinary = (uint32_t)((lng + 180.0) * 10000000.0);
    loraBytes[4] = (longitudeBinary >> 24) & 0xFF;
    loraBytes[5] = (longitudeBinary >> 16) & 0xFF;
    loraBytes[6] = (longitudeBinary >> 8) & 0xFF;
    loraBytes[7] = longitudeBinary & 0xFF;

    uint16_t altitudeBinary = (gps.altitude.meters() < 0) ? 0 : (uint16_t)gps.altitude.meters();
    loraBytes[8] = (altitudeBinary >> 8) & 0xFF;
    loraBytes[9] = altitudeBinary & 0xFF;

    uint16_t hdopBinary = (uint16_t)(gps.hdop.value() / 10);
    loraBytes[10] = hdopBinary & 0xFF;

    debugMsg(F("Sending GPS payload...\n"));
    txData.Port = 0x02;
    txData.Length = loraBytesSize;
    memcpy(txData.Payload, loraBytes, txData.Length);

    if (false == wimod.SendUData(&txData)) {
      if (LORAWAN_STATUS_CHANNEL_BLOCKED == wimod.GetLastResponseStatus()) {
        debugMsg(F("TX failed: Blocked due to DutyCycle...\n"));
      }
    } else {
      lastSent = millis();
    }
  }

  wimod.Process();
  delay(50);
}