#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MCP3421.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

BLEServer* pServer = NULL;
BLECharacteristic* pSensorCharacteristic = NULL;
BLECharacteristic* pLedCharacteristic = NULL;
bool deviceConnected = false;
bool oldDeviceConnected = false;
uint32_t value = 0;

const int ledPin = 2;

// gerador de UUIDs: https://www.uuidgenerator.net/
#define SERVICE_UUID        "19b10000-e8f2-537e-4f6c-d104768a1214"
#define SENSOR_CHARACTERISTIC_UUID "19b10001-e8f2-537e-4f6c-d104768a1214"
#define LED_CHARACTERISTIC_UUID "19b10002-e8f2-537e-4f6c-d104768a1214"

// definições do ADC externo
#define GAIN_MCP GAIN_1X
#define RESOLUTION_MCP RESOLUTION_18_BIT
#define MODE_MCP MODE_CONTINUOUS
#define DIVISOR_MCP_GAIN (330.0/1330.0) // divisor de tensão da entrada do mcp

Adafruit_MCP3421 mcp1;  // breakout MCP3421: sda1 scl1 v+1 vcc gnd v+2 scl2 sda2

// funções auxiliares
float mcpToVoltage(int32_t adc, float gain, uint8_t resolution);

class MyServerCallbacks: public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    deviceConnected = true;
  };

  void onDisconnect(BLEServer* pServer) {
    deviceConnected = false;
  }
};

class MyCharacteristicCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pLedCharacteristic) {
    std::string rxValue = pLedCharacteristic->getValue();

    if (rxValue.length() > 0) {
      uint8_t receivedValue = rxValue[0];

      Serial.print("Characteristic event, escrito: ");
      Serial.println(receivedValue);

      if (receivedValue == 1) {
        digitalWrite(ledPin, HIGH);
      } else {
        digitalWrite(ledPin, LOW);
      }
    }
  }
};

void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);

  Wire.begin();

  // Inicia o MCP
  if (!mcp1.begin(0x68, &Wire)) { 
    Serial.println("Falha, nenhum chip MCP3421 encontrado no barramento 1");
    while (1) {
      delay(10);
    }
  }
  // Opções: GAIN_1X, GAIN_2X, GAIN_4X, GAIN_8X
  mcp1.setGain(GAIN_MCP);
  // Opções: RESOLUTION_12_BIT (240 SPS), RESOLUTION_14_BIT (60 SPS), RESOLUTION_16_BIT (15 SPS), RESOLUTION_18_BIT (3.75 SPS)
  mcp1.setResolution(RESOLUTION_MCP);
  // Opções: MODE_CONTINUOUS, MODE_ONE_SHOT
  mcp1.setMode(MODE_MCP);

  // Criar o dispositivo BLE
  BLEDevice::init("ESP32");

  // Criar o server BLE
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());

  // Criar o Service do BLE
  BLEService *pService = pServer->createService(SERVICE_UUID);

  // Criar o Characteristic do BLE
  pSensorCharacteristic = pService->createCharacteristic(
                      SENSOR_CHARACTERISTIC_UUID,
                      BLECharacteristic::PROPERTY_READ   |
                      BLECharacteristic::PROPERTY_WRITE  |
                      BLECharacteristic::PROPERTY_NOTIFY |
                      BLECharacteristic::PROPERTY_INDICATE
                    );

  // Cria o ON button Characteristic
  pLedCharacteristic = pService->createCharacteristic(
                      LED_CHARACTERISTIC_UUID,
                      BLECharacteristic::PROPERTY_WRITE
                    );

  // Registra o callback para o ON button characteristic
  pLedCharacteristic->setCallbacks(new MyCharacteristicCallbacks());

  // Cria um BLE Descriptor
  pSensorCharacteristic->addDescriptor(new BLE2902());
  pLedCharacteristic->addDescriptor(new BLE2902());

  // Inicia service
  pService->start();

  // Inicia advertising
  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(false);
  pAdvertising->setMinPreferred(0x0);  // set value to 0x00 to not advertise this parameter
  BLEDevice::startAdvertising();
  Serial.println("Esperando uma conexão de cliente para notificar...");
}

void loop() {
  // notifica a mudança de valor
  if (deviceConnected) {
    int32_t adc = mcp1.readADC();
    float v = mcpToVoltage(adc, 1.0, RESOLUTION_MCP);
    float value = v / DIVISOR_MCP_GAIN;

    pSensorCharacteristic->setValue(String(value).c_str());
    pSensorCharacteristic->notify();
    Serial.print("Novo valor notificado: ");
    Serial.println(value);
    delay(3000); // A pilha Bluetooth entra em congestionamento se muitos pacotes forem enviados.
  }
  // desconectando
  if (!deviceConnected && oldDeviceConnected) {
    Serial.println("Dispositivo desconectado.");
    delay(500); // Dê ao conjunto de protocolos Bluetooth a chance de preparar tudo.
    pServer->startAdvertising(); // reiniciar advertising
    Serial.println("Iniciando advertising");
    oldDeviceConnected = deviceConnected;
  }
  // conectando
  if (deviceConnected && !oldDeviceConnected) {
    oldDeviceConnected = deviceConnected;
    Serial.println("Dispositivo Conectado");
  }
}

float mcpToVoltage(int32_t adc, float gain, uint8_t resolution) {
    int32_t maxCounts;

    switch (resolution) {
        case RESOLUTION_12_BIT: maxCounts = 2048; break;
        case RESOLUTION_14_BIT: maxCounts = 8192; break;
        case RESOLUTION_16_BIT: maxCounts = 32768; break;
        case RESOLUTION_18_BIT: maxCounts = 131072; break;
        default: maxCounts = 131072;
    }

    return (adc * 2.048) / (maxCounts * gain);
}