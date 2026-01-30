/*
 * ============================================================
 * ARDUINO RECEPTOR - SISTEMA EVALUACION VIDRIOS POLARIZADOS
 * ============================================================
 *
 * Este Arduino recibe comandos desde:
 * - HMI PC via Bluetooth HC-05/HC-06
 * - HMI Portatil ESP32 via RF HC-12
 *
 * Sensores conectados:
 * - 3x TSL2591 (Luz visible e IR)
 * - 3x MLX90614 (Temperatura IR)
 * - 3x GUVA-S12SD (UV)
 *
 * Multiplexor I2C: TCA9548A
 *
 * ============================================================
 */

#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_TSL2591.h>
#include <Adafruit_MLX90614.h>
#include <SoftwareSerial.h>

// ============ CONFIGURACION HC-12 (RF) ============
#define HC12_TX 10  // Pin TX del Arduino -> RX del HC-12
#define HC12_RX 11  // Pin RX del Arduino -> TX del HC-12
SoftwareSerial HC12(HC12_RX, HC12_TX);

// ============ HC-05 BLUETOOTH ============
// Usa el Serial por hardware (Pines 0 y 1)
// No requiere SoftwareSerial
// NOTA: Para programar el Arduino, desconectar HC-05 temporalmente

// ============ CONFIGURACION TCA9548A ============
#define TCA9548A_ADDR 0x70

// Canales TSL2591
#define CH_TSL1 0   // Vidrio 1
#define CH_TSL2 1   // Vidrio 2
#define CH_TSLEXT 2 // Exterior

// Canales MLX90614
#define CH_MLX1 6   // Vidrio 1
#define CH_MLX2 4   // Vidrio 2
#define CH_MLXEXT 5 // Exterior

// ============ PINES GUVA-S12SD ============
#define GUVA1_PIN A0   // Vidrio 1
#define GUVA2_PIN A1   // Vidrio 2
#define GUVA3_PIN A2   // Exterior

// ============ PINES DE CONTROL DE ILUMINACION ============
#define LED_STRIP_PIN 7    // Tira LED 12V (blanca)
#define LED_UV1_PIN 8      // LED UV 1 (3W)
#define LED_UV2_PIN 9      // LED UV 2 (3W)

// ============ PINES DE LEDs INDICADORES ============
#define LED_GREEN_PIN 12   // LED Verde - Estado LISTO
#define LED_RED_PIN 13     // LED Rojo - Estado EN PRUEBA

// ============ PIN MONITOR DE BATERIA ============
#define BATTERY_PIN A3     // Divisor de voltaje bateria

// ============ INSTANCIAS SENSORES ============
Adafruit_TSL2591 tsl1 = Adafruit_TSL2591(1);
Adafruit_TSL2591 tsl2 = Adafruit_TSL2591(2);
Adafruit_TSL2591 tslExt = Adafruit_TSL2591(3);

Adafruit_MLX90614 mlx1 = Adafruit_MLX90614();
Adafruit_MLX90614 mlx2 = Adafruit_MLX90614();
Adafruit_MLX90614 mlxExt = Adafruit_MLX90614();

// ============ VARIABLES DE CONTROL ============
bool monitoringActive = false;
unsigned long lastSendTime = 0;
const unsigned long sendInterval = 500; // Enviar datos cada 500ms

// Estado de sensores MLX
bool mlx1_working = false;
bool mlx2_working = false;
bool mlx3_working = false;

// Control de inicializacion
bool systemInitialized = false;

// Bateria
float batteryVoltage = 0.0;
unsigned long lastBatteryCheck = 0;
const unsigned long batteryCheckInterval = 5000; // Cada 5 segundos

// ============ ESTRUCTURA DE DATOS ============
struct SensorData {
  float lux;
  uint16_t ir;
  uint16_t full;
  float temp_obj;    // Temperatura del objeto (vidrio)
  float temp_amb;    // Temperatura ambiente del sensor
  float uv_index;    // Indice UV
  float uv_mw;       // UV en mW/cm2
  bool valid;
};

SensorData data_v1, data_v2, data_ext;

// ============ FUNCIONES TCA9548A ============
void tcaSelect(uint8_t channel) {
  if (channel > 7) return;
  Wire.beginTransmission(TCA9548A_ADDR);
  Wire.write(1 << channel);
  Wire.endTransmission();
  delay(2);
}

void configureTSL(Adafruit_TSL2591 &tsl) {
  tsl.setGain(TSL2591_GAIN_MED);                 // 25x ganancia media
  tsl.setTiming(TSL2591_INTEGRATIONTIME_300MS);  // 300 ms integracion
}

bool initTSL(Adafruit_TSL2591 &tsl, uint8_t channel, const char *name) {
  tcaSelect(channel);
  if (!tsl.begin()) {
    return false;
  }
  configureTSL(tsl);
  return true;
}

bool initMLX(Adafruit_MLX90614 &mlx, uint8_t channel, const char *name) {
  tcaSelect(channel);
  if (!mlx.begin()) {
    return false;
  }
  return true;
}

// ============ FUNCIONES GUVA-S12SD ============
float readUV_mW(int pin) {
  int sensorValue = analogRead(pin);
  float voltage = sensorValue * (5.0 / 1023.0);
  float uvIntensity = voltage;
  return uvIntensity;
}

float readUV_Index(int pin) {
  float uvIntensity = readUV_mW(pin);
  float uvIndex = uvIntensity / 0.25;
  return uvIndex;
}

// ============ LECTURA DE BATERIA ============
float readBatteryVoltage() {
  // Leer valor analogico del divisor
  int rawValue = analogRead(BATTERY_PIN);

  // Convertir a voltaje (ADC referencia 5V)
  float vout = rawValue * (5.0 / 1023.0);

  // Calcular voltaje real de bateria
  // Divisor: R1=10kOhm, R2=3.3kOhm
  // Vin = Vout x (R1 + R2) / R2
  float vin = vout * (13.3 / 3.3);

  return vin;
}

void checkBatteryStatus() {
  unsigned long currentTime = millis();

  if (currentTime - lastBatteryCheck >= batteryCheckInterval) {
    batteryVoltage = readBatteryVoltage();
    lastBatteryCheck = currentTime;

    // Advertencia si bateria baja
    if (batteryVoltage < 7.0 && batteryVoltage > 1.0) {
      // Parpadear LED rojo 3 veces
      for (int i = 0; i < 3; i++) {
        digitalWrite(LED_RED_PIN, HIGH);
        delay(100);
        digitalWrite(LED_RED_PIN, LOW);
        delay(100);
      }
    }
  }
}

// ============ LECTURA DE SENSORES COMPLETA ============
SensorData readSensors(Adafruit_TSL2591 &tsl, uint8_t tslChannel,
                       Adafruit_MLX90614 &mlx, uint8_t mlxChannel, bool mlxWorking,
                       int guvaPin) {
  SensorData data;
  data.valid = false;

  // Leer TSL2591 (Luz e IR)
  tcaSelect(tslChannel);
  delay(5);

  uint32_t lum = tsl.getFullLuminosity();
  data.ir = lum >> 16;
  data.full = lum & 0xFFFF;
  data.lux = tsl.calculateLux(data.full, data.ir);

  // Validar luz
  if (data.lux >= 0 && data.lux < 100000) {
    data.valid = true;
  }

  // Leer MLX90614 (Temperatura)
  if (mlxWorking) {
    tcaSelect(mlxChannel);
    delay(5);

    float temp = mlx.readObjectTempC();
    float temp_amb = mlx.readAmbientTempC();

    if (!isnan(temp) && temp > -40 && temp < 125) {
      data.temp_obj = temp;
      data.temp_amb = temp_amb;
    } else {
      data.temp_obj = 0.0;
      data.temp_amb = 0.0;
    }
  } else {
    data.temp_obj = 0.0;
    data.temp_amb = 0.0;
  }

  // Leer GUVA-S12SD (UV)
  data.uv_mw = readUV_mW(guvaPin);
  data.uv_index = readUV_Index(guvaPin);

  return data;
}

void readAllSensors() {
  data_v1 = readSensors(tsl1, CH_TSL1, mlx1, CH_MLX1, mlx1_working, GUVA1_PIN);
  delay(10);
  data_v2 = readSensors(tsl2, CH_TSL2, mlx2, CH_MLX2, mlx2_working, GUVA2_PIN);
  delay(10);
  data_ext = readSensors(tslExt, CH_TSLEXT, mlxExt, CH_MLXEXT, mlx3_working, GUVA3_PIN);
}

// ============ COMUNICACION TRIPLE (BLUETOOTH + HC-12) ============
void sendDataToAll() {
  String dataString = "";

  // VIDRIO 1
  dataString += "V1_L:";
  dataString += String(data_v1.valid ? data_v1.lux : 0, 2);
  dataString += ",V1_I:";
  dataString += String(data_v1.valid ? data_v1.ir : 0);
  dataString += ",V1_T:";
  dataString += String(data_v1.valid ? data_v1.temp_obj : 0, 2);
  dataString += ",V1_U:";
  dataString += String(data_v1.valid ? data_v1.uv_mw : 0, 3);

  // VIDRIO 2
  dataString += ",V2_L:";
  dataString += String(data_v2.valid ? data_v2.lux : 0, 2);
  dataString += ",V2_I:";
  dataString += String(data_v2.valid ? data_v2.ir : 0);
  dataString += ",V2_T:";
  dataString += String(data_v2.valid ? data_v2.temp_obj : 0, 2);
  dataString += ",V2_U:";
  dataString += String(data_v2.valid ? data_v2.uv_mw : 0, 3);

  // EXTERIOR
  dataString += ",EXT_L:";
  dataString += String(data_ext.valid ? data_ext.lux : 0, 2);
  dataString += ",EXT_I:";
  dataString += String(data_ext.valid ? data_ext.ir : 0);
  dataString += ",EXT_T:";
  dataString += String(data_ext.valid ? data_ext.temp_obj : 0, 2);
  dataString += ",EXT_U:";
  dataString += String(data_ext.valid ? data_ext.uv_mw : 0, 3);

  // Enviar por AMBOS canales
  Serial.println(dataString);    // Bluetooth HC-05
  HC12.println(dataString);      // RF para ESP32
}

void handleCommands() {
  String command = "";

  // Leer desde Bluetooth HC-05 (Serial por hardware)
  if (Serial.available()) {
    command = Serial.readStringUntil('\n');
    command.trim();
    processCommand(command, true);  // true = vino de Bluetooth
  }

  // Leer desde HC-12 (ESP32)
  if (HC12.available()) {
    command = HC12.readStringUntil('\n');
    command.trim();
    processCommand(command, false);  // false = vino de HC-12
  }
}

void processCommand(String command, bool fromBluetooth) {
  if (command == "START") {
    monitoringActive = true;

    // LED ROJO encendido (prueba activa)
    digitalWrite(LED_GREEN_PIN, LOW);
    digitalWrite(LED_RED_PIN, HIGH);

    if (fromBluetooth) {
      Serial.println("ACK_START");
    } else {
      HC12.println("ACK_START");
    }

  } else if (command == "STOP") {
    monitoringActive = false;

    // LED VERDE encendido (listo)
    digitalWrite(LED_RED_PIN, LOW);
    digitalWrite(LED_GREEN_PIN, HIGH);

    if (fromBluetooth) {
      Serial.println("ACK_STOP");
    } else {
      HC12.println("ACK_STOP");
    }

  } else if (command == "GET_DATA") {
    readAllSensors();
    sendDataToAll();

  } else if (command == "PING") {
    if (fromBluetooth) {
      Serial.println("PONG");
    } else {
      HC12.println("PONG");
    }

  } else if (command == "STATUS") {
    String status = monitoringActive ? "MONITORING" : "IDLE";
    if (fromBluetooth) {
      Serial.print("STATUS:");
      Serial.println(status);
    } else {
      HC12.print("STATUS:");
      HC12.println(status);
    }

  } else if (command == "RESET") {
    // Reiniciar monitoreo
    monitoringActive = false;
    if (fromBluetooth) {
      Serial.println("ACK_RESET");
    } else {
      HC12.println("ACK_RESET");
    }

  } else if (command == "INFO") {
    // Informacion del sistema
    String info = "SENSORS:";
    info += "TSL=3,MLX=";
    info += String(mlx1_working + mlx2_working + mlx3_working);
    info += ",GUVA=3";

    if (fromBluetooth) {
      Serial.println(info);
    } else {
      HC12.println(info);
    }

  } else if (command == "LED_STRIP_ON") {
    digitalWrite(LED_STRIP_PIN, HIGH);
    if (fromBluetooth) {
      Serial.println("ACK_LED_STRIP_ON");
    } else {
      HC12.println("ACK_LED_STRIP_ON");
    }

  } else if (command == "LED_STRIP_OFF") {
    digitalWrite(LED_STRIP_PIN, LOW);
    if (fromBluetooth) {
      Serial.println("ACK_LED_STRIP_OFF");
    } else {
      HC12.println("ACK_LED_STRIP_OFF");
    }

  } else if (command == "LED_UV_ON") {
    digitalWrite(LED_UV1_PIN, HIGH);
    digitalWrite(LED_UV2_PIN, HIGH);
    if (fromBluetooth) {
      Serial.println("ACK_LED_UV_ON");
    } else {
      HC12.println("ACK_LED_UV_ON");
    }

  } else if (command == "LED_UV_OFF") {
    digitalWrite(LED_UV1_PIN, LOW);
    digitalWrite(LED_UV2_PIN, LOW);
    if (fromBluetooth) {
      Serial.println("ACK_LED_UV_OFF");
    } else {
      HC12.println("ACK_LED_UV_OFF");
    }

  } else if (command == "ALL_LIGHTS_ON") {
    digitalWrite(LED_STRIP_PIN, HIGH);
    digitalWrite(LED_UV1_PIN, HIGH);
    digitalWrite(LED_UV2_PIN, HIGH);
    if (fromBluetooth) {
      Serial.println("ACK_ALL_LIGHTS_ON");
    } else {
      HC12.println("ACK_ALL_LIGHTS_ON");
    }

  } else if (command == "ALL_LIGHTS_OFF") {
    digitalWrite(LED_STRIP_PIN, LOW);
    digitalWrite(LED_UV1_PIN, LOW);
    digitalWrite(LED_UV2_PIN, LOW);
    if (fromBluetooth) {
      Serial.println("ACK_ALL_LIGHTS_OFF");
    } else {
      HC12.println("ACK_ALL_LIGHTS_OFF");
    }

  } else if (command == "BATTERY") {
    // Enviar voltaje de bateria
    float voltage = readBatteryVoltage();
    String batteryInfo = "BATTERY:";
    batteryInfo += String(voltage, 2);
    batteryInfo += "V";

    if (fromBluetooth) {
      Serial.println(batteryInfo);
    } else {
      HC12.println(batteryInfo);
    }
  }
}

// ============ SETUP ============
void setup() {
  // IMPORTANTE: Esperar un poco antes de inicializar Serial
  // para dar tiempo a conectar el HC-05
  delay(1000);

  // Inicializar comunicacion por hardware (HC-05 Bluetooth)
  Serial.begin(9600);

  // Inicializar HC-12 (RF)
  HC12.begin(9600);

  delay(500);

  // Configurar pines analogicos GUVA
  pinMode(GUVA1_PIN, INPUT);
  pinMode(GUVA2_PIN, INPUT);
  pinMode(GUVA3_PIN, INPUT);

  // Configurar pines de control de iluminacion
  pinMode(LED_STRIP_PIN, OUTPUT);
  pinMode(LED_UV1_PIN, OUTPUT);
  pinMode(LED_UV2_PIN, OUTPUT);

  // Apagar todas las luces al inicio
  digitalWrite(LED_STRIP_PIN, LOW);
  digitalWrite(LED_UV1_PIN, LOW);
  digitalWrite(LED_UV2_PIN, LOW);

  // Configurar LEDs indicadores
  pinMode(LED_GREEN_PIN, OUTPUT);
  pinMode(LED_RED_PIN, OUTPUT);

  // LED verde encendido (sistema listo)
  digitalWrite(LED_GREEN_PIN, HIGH);
  digitalWrite(LED_RED_PIN, LOW);

  // Configurar pin de bateria
  pinMode(BATTERY_PIN, INPUT);

  // Inicializar I2C
  Wire.begin();
  delay(100);

  // Inicializar sensores TSL2591
  bool ok1 = initTSL(tsl1, CH_TSL1, "TSL1");
  bool ok2 = initTSL(tsl2, CH_TSL2, "TSL2");
  bool ok3 = initTSL(tslExt, CH_TSLEXT, "TSL3");

  // Inicializar sensores MLX90614
  mlx1_working = initMLX(mlx1, CH_MLX1, "MLX1");
  mlx2_working = initMLX(mlx2, CH_MLX2, "MLX2");
  mlx3_working = initMLX(mlxExt, CH_MLXEXT, "MLX3");

  systemInitialized = true;

  // Notificar a ambos canales que el sistema esta listo
  Serial.println("SYSTEM_READY");
  HC12.println("SYSTEM_READY");

  // Enviar informacion de sensores detectados
  String sensorInfo = "INIT:TSL=";
  sensorInfo += String(ok1 + ok2 + ok3);
  sensorInfo += ",MLX=";
  sensorInfo += String(mlx1_working + mlx2_working + mlx3_working);
  sensorInfo += ",GUVA=3";

  Serial.println(sensorInfo);
  HC12.println(sensorInfo);

  delay(100);
}

// ============ LOOP ============
void loop() {
  // Procesar comandos de AMBOS canales
  handleCommands();

  // Verificar estado de bateria periodicamente
  checkBatteryStatus();

  if (monitoringActive) {
    unsigned long currentTime = millis();

    if (currentTime - lastSendTime >= sendInterval) {
      readAllSensors();
      sendDataToAll();
      lastSendTime = currentTime;
    }
  }

  delay(10);
}
