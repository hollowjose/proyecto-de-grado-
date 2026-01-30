/*
 * ============================================================
 * HMI PORTATIL - EVALUACION DE VIDRIOS POLARIZADOS
 * ============================================================
 * Hardware: ESP32 + TFT 2.8" SPI 240x320 (ILI9341) + HC-12
 * Comunicacion: RF 433MHz via HC-12
 *
 * Este dispositivo funciona como control remoto para el sistema
 * de evaluacion de vidrios, comunicandose con el Arduino receptor
 * via HC-12 (RF 433MHz) en lugar de Bluetooth.
 *
 * Autor: Sistema de Evaluacion Vidrios Polarizados
 * Version: 1.0
 * ============================================================
 */

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SPI.h>

// ============================================================
// CONFIGURACION DE PINES ESP32
// ============================================================

// HC-12 RF Module (usar Serial2 del ESP32)
#define HC12_TX_PIN 17  // ESP32 TX2 -> HC12 RX
#define HC12_RX_PIN 16  // ESP32 RX2 -> HC12 TX
#define HC12_SET_PIN 4  // Pin SET del HC-12 (opcional, para configuracion)

// Botones fisicos (touch pins del ESP32 o botones normales)
#define BTN_START_PIN 32   // Boton INICIAR PRUEBA
#define BTN_STOP_PIN 33    // Boton DETENER PRUEBA
#define BTN_MENU_PIN 25    // Boton MENU/INFO

// LED indicador
#define LED_STATUS_PIN 2   // LED integrado del ESP32

// Buzzer (opcional)
#define BUZZER_PIN 26

// ============================================================
// CONFIGURACION DE COLORES (formato RGB565)
// ============================================================
#define COLOR_BG          0x1082  // #1a1a2e - Fondo oscuro
#define COLOR_HEADER      0x1105  // #16213e - Header
#define COLOR_PANEL       0x0861  // #0f3460 - Paneles
#define COLOR_CYAN        0x06DF  // #00d9ff - Vidrio 1
#define COLOR_MAGENTA     0xF80E  // #ff006e - Vidrio 2
#define COLOR_YELLOW      0xFDE0  // #ffbe0b - Exterior
#define COLOR_GREEN       0x2E89  // #2ed573 - OK/Start
#define COLOR_RED         0xF886  // #ff4757 - Error/Stop
#define COLOR_WHITE       0xFFFF
#define COLOR_GRAY        0x9CF3  // #95afc0
#define COLOR_ORANGE      0xFD20  // #ffa502

// ============================================================
// INSTANCIAS
// ============================================================
TFT_eSPI tft = TFT_eSPI();

// ============================================================
// ESTRUCTURAS DE DATOS
// ============================================================
struct SensorData {
    float lux;
    int ir;
    float temp;
    float uv;
    bool valid;
};

struct SystemData {
    SensorData v1;      // Vidrio 1
    SensorData v2;      // Vidrio 2
    SensorData ext;     // Exterior
    bool dataValid;
    unsigned long lastUpdate;
};

// ============================================================
// VARIABLES GLOBALES
// ============================================================
SystemData sensorData;

// Estado del sistema
bool isConnected = false;
bool testInProgress = false;
unsigned long testStartTime = 0;
const unsigned long testDuration = 60000;  // 60 segundos
int testSamples = 0;

// Historial para mini-graficas (ultimos 30 puntos)
#define GRAPH_POINTS 60
float graphV1Lux[GRAPH_POINTS];
float graphV2Lux[GRAPH_POINTS];
float graphExtLux[GRAPH_POINTS];
int graphIndex = 0;
int graphCount = 0;

// Control de pantalla
enum ScreenMode {
    SCREEN_MAIN,
    SCREEN_GRAPH,
    SCREEN_INFO
};
ScreenMode currentScreen = SCREEN_MAIN;

// Timing
unsigned long lastPing = 0;
unsigned long lastScreenUpdate = 0;
const unsigned long pingInterval = 3000;
const unsigned long screenUpdateInterval = 250;

// Comunicacion
String rxBuffer = "";
unsigned long lastDataReceived = 0;

// Debounce botones
unsigned long lastButtonPress = 0;
const unsigned long debounceDelay = 300;

// ============================================================
// PROTOTIPOS DE FUNCIONES
// ============================================================
void setupDisplay();
void setupHC12();
void setupButtons();
void drawMainScreen();
void drawHeader();
void drawConnectionStatus();
void drawSensorPanel(int x, int y, const char* title, SensorData& data, uint16_t color);
void drawComparison();
void drawProgressBar();
void drawMiniGraph();
void drawInfoScreen();
void drawGraphScreen();
void updateDisplay();
void handleButtons();
void handleSerial();
void parseData(String data);
void sendCommand(const char* cmd);
void startTest();
void stopTest();
void finishTest();
void pingDevice();
void beep(int duration = 100);
void addToGraph(float v1, float v2, float ext);

// ============================================================
// SETUP
// ============================================================
void setup() {
    // Debug serial
    Serial.begin(115200);
    Serial.println("\n=== HMI Portatil Vidrios v1.0 ===");

    // Inicializar estructuras
    memset(&sensorData, 0, sizeof(sensorData));
    memset(graphV1Lux, 0, sizeof(graphV1Lux));
    memset(graphV2Lux, 0, sizeof(graphV2Lux));
    memset(graphExtLux, 0, sizeof(graphExtLux));

    // Configurar perifericos
    setupDisplay();
    setupHC12();
    setupButtons();

    // LED y buzzer
    pinMode(LED_STATUS_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(LED_STATUS_PIN, LOW);

    // Beep de inicio
    beep(200);
    delay(100);
    beep(100);

    // Dibujar pantalla inicial
    drawMainScreen();

    // Ping inicial
    delay(500);
    sendCommand("PING");

    Serial.println("Setup completado");
}

// ============================================================
// LOOP PRINCIPAL
// ============================================================
void loop() {
    unsigned long currentTime = millis();

    // Manejar comunicacion serial
    handleSerial();

    // Manejar botones
    handleButtons();

    // Ping periodico para verificar conexion
    if (currentTime - lastPing >= pingInterval) {
        pingDevice();
        lastPing = currentTime;
    }

    // Actualizar pantalla
    if (currentTime - lastScreenUpdate >= screenUpdateInterval) {
        updateDisplay();
        lastScreenUpdate = currentTime;
    }

    // Verificar timeout de conexion
    if (isConnected && (currentTime - lastDataReceived > 10000)) {
        isConnected = false;
        drawConnectionStatus();
    }

    // Actualizar progreso de prueba
    if (testInProgress) {
        unsigned long elapsed = currentTime - testStartTime;
        if (elapsed >= testDuration) {
            finishTest();
        }
    }

    // Parpadeo LED si esta conectado y en prueba
    if (testInProgress) {
        digitalWrite(LED_STATUS_PIN, (currentTime / 500) % 2);
    } else {
        digitalWrite(LED_STATUS_PIN, isConnected ? HIGH : LOW);
    }

    delay(10);
}

// ============================================================
// CONFIGURACION DE DISPLAY
// ============================================================
void setupDisplay() {
    tft.init();
    tft.setRotation(1);  // Landscape (320x240)
    tft.fillScreen(COLOR_BG);
    tft.setTextColor(COLOR_WHITE, COLOR_BG);
    tft.setTextSize(1);

    Serial.println("Display inicializado: 320x240");
}

// ============================================================
// CONFIGURACION HC-12
// ============================================================
void setupHC12() {
    // Usar Serial2 del ESP32
    Serial2.begin(9600, SERIAL_8N1, HC12_RX_PIN, HC12_TX_PIN);

    // Pin SET (si se usa para configuracion)
    pinMode(HC12_SET_PIN, OUTPUT);
    digitalWrite(HC12_SET_PIN, HIGH);  // HIGH = modo normal

    Serial.println("HC-12 inicializado en Serial2");
}

// ============================================================
// CONFIGURACION BOTONES
// ============================================================
void setupButtons() {
    pinMode(BTN_START_PIN, INPUT_PULLUP);
    pinMode(BTN_STOP_PIN, INPUT_PULLUP);
    pinMode(BTN_MENU_PIN, INPUT_PULLUP);

    Serial.println("Botones configurados");
}

// ============================================================
// DIBUJAR PANTALLA PRINCIPAL
// ============================================================
void drawMainScreen() {
    tft.fillScreen(COLOR_BG);

    drawHeader();
    drawConnectionStatus();

    // Paneles de sensores
    drawSensorPanel(5, 45, "VIDRIO 1", sensorData.v1, COLOR_CYAN);
    drawSensorPanel(110, 45, "VIDRIO 2", sensorData.v2, COLOR_MAGENTA);
    drawSensorPanel(215, 45, "EXTERIOR", sensorData.ext, COLOR_YELLOW);

    // Area de comparacion
    drawComparison();

    // Mini grafica
    drawMiniGraph();

    // Botones en pantalla
    drawButtons();

    // Progreso si hay prueba activa
    if (testInProgress) {
        drawProgressBar();
    }
}

// ============================================================
// DIBUJAR HEADER
// ============================================================
void drawHeader() {
    tft.fillRect(0, 0, 320, 25, COLOR_HEADER);
    tft.setTextColor(COLOR_CYAN, COLOR_HEADER);
    tft.setTextSize(1);
    tft.setCursor(5, 5);
    tft.print("EVAL. VIDRIOS - HC-12 RF");

    // Version
    tft.setTextColor(COLOR_GRAY, COLOR_HEADER);
    tft.setCursor(250, 5);
    tft.print("v1.0");

    // Indicador de prueba
    if (testInProgress) {
        tft.fillCircle(305, 12, 6, COLOR_RED);
        tft.setTextColor(COLOR_WHITE, COLOR_RED);
        tft.setCursor(302, 9);
        tft.print("R");
    }
}

// ============================================================
// DIBUJAR ESTADO DE CONEXION
// ============================================================
void drawConnectionStatus() {
    int statusY = 27;
    tft.fillRect(0, statusY, 320, 15, COLOR_BG);

    // Icono de conexion
    if (isConnected) {
        tft.fillCircle(10, statusY + 7, 5, COLOR_GREEN);
        tft.setTextColor(COLOR_GREEN, COLOR_BG);
        tft.setCursor(20, statusY + 3);
        tft.print("CONECTADO");
    } else {
        tft.fillCircle(10, statusY + 7, 5, COLOR_RED);
        tft.setTextColor(COLOR_RED, COLOR_BG);
        tft.setCursor(20, statusY + 3);
        tft.print("SIN CONEXION");
    }

    // Muestras si hay prueba
    if (testInProgress) {
        tft.setTextColor(COLOR_ORANGE, COLOR_BG);
        tft.setCursor(200, statusY + 3);
        tft.print("Muestras: ");
        tft.print(testSamples);
    }
}

// ============================================================
// DIBUJAR PANEL DE SENSOR
// ============================================================
void drawSensorPanel(int x, int y, const char* title, SensorData& data, uint16_t color) {
    int w = 100;
    int h = 85;

    // Fondo del panel
    tft.fillRoundRect(x, y, w, h, 3, COLOR_PANEL);

    // Titulo
    tft.fillRect(x, y, w, 15, color);
    tft.setTextColor(TFT_BLACK, color);
    tft.setTextSize(1);
    int titleX = x + (w - strlen(title) * 6) / 2;
    tft.setCursor(titleX, y + 4);
    tft.print(title);

    // Datos
    tft.setTextColor(color, COLOR_PANEL);
    int dataY = y + 20;
    int lineH = 16;

    // LUX
    tft.setCursor(x + 5, dataY);
    tft.print("LUX:");
    tft.setCursor(x + 35, dataY);
    if (data.valid) {
        tft.printf("%.1f", data.lux);
    } else {
        tft.print("--");
    }

    // IR
    tft.setCursor(x + 5, dataY + lineH);
    tft.print("IR:");
    tft.setCursor(x + 35, dataY + lineH);
    if (data.valid) {
        tft.print(data.ir);
    } else {
        tft.print("--");
    }

    // TEMP
    tft.setCursor(x + 5, dataY + lineH * 2);
    tft.print("T:");
    tft.setCursor(x + 35, dataY + lineH * 2);
    if (data.valid) {
        tft.printf("%.1fC", data.temp);
    } else {
        tft.print("--");
    }

    // UV
    tft.setCursor(x + 5, dataY + lineH * 3);
    tft.print("UV:");
    tft.setCursor(x + 35, dataY + lineH * 3);
    if (data.valid) {
        tft.printf("%.2f", data.uv);
    } else {
        tft.print("--");
    }
}

// ============================================================
// DIBUJAR COMPARACION
// ============================================================
void drawComparison() {
    int x = 5;
    int y = 135;
    int w = 205;
    int h = 35;

    tft.fillRoundRect(x, y, w, h, 3, COLOR_PANEL);
    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(x + 5, y + 5);
    tft.print("COMPARACION:");

    if (sensorData.dataValid && sensorData.ext.lux > 0) {
        float rejV1 = ((sensorData.ext.lux - sensorData.v1.lux) / sensorData.ext.lux) * 100;
        float rejV2 = ((sensorData.ext.lux - sensorData.v2.lux) / sensorData.ext.lux) * 100;

        tft.setTextColor(COLOR_CYAN, COLOR_PANEL);
        tft.setCursor(x + 5, y + 20);
        tft.printf("V1:%.1f%%", rejV1);

        tft.setTextColor(COLOR_MAGENTA, COLOR_PANEL);
        tft.setCursor(x + 70, y + 20);
        tft.printf("V2:%.1f%%", rejV2);

        // Mejor vidrio
        tft.setTextColor(COLOR_GREEN, COLOR_PANEL);
        tft.setCursor(x + 135, y + 20);
        if (rejV1 > rejV2) {
            tft.print("MEJOR:V1");
        } else {
            tft.print("MEJOR:V2");
        }
    } else {
        tft.setTextColor(COLOR_GRAY, COLOR_PANEL);
        tft.setCursor(x + 5, y + 20);
        tft.print("Esperando datos...");
    }
}

// ============================================================
// DIBUJAR MINI GRAFICA
// ============================================================
void drawMiniGraph() {
    int x = 215;
    int y = 135;
    int w = 100;
    int h = 65;

    tft.fillRoundRect(x, y, w, h, 3, COLOR_PANEL);
    tft.drawRect(x + 5, y + 15, w - 10, h - 20, COLOR_GRAY);

    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(x + 25, y + 3);
    tft.print("LUX");

    if (graphCount < 2) return;

    // Encontrar max para escala
    float maxLux = 1;
    for (int i = 0; i < graphCount && i < GRAPH_POINTS; i++) {
        if (graphV1Lux[i] > maxLux) maxLux = graphV1Lux[i];
        if (graphV2Lux[i] > maxLux) maxLux = graphV2Lux[i];
        if (graphExtLux[i] > maxLux) maxLux = graphExtLux[i];
    }

    // Dibujar lineas
    int graphW = w - 12;
    int graphH = h - 22;
    int graphX = x + 6;
    int graphY = y + 16;

    int points = min(graphCount, GRAPH_POINTS);
    float xStep = (float)graphW / (points - 1);

    for (int i = 1; i < points; i++) {
        int idx1 = (graphIndex - points + i - 1 + GRAPH_POINTS) % GRAPH_POINTS;
        int idx2 = (graphIndex - points + i + GRAPH_POINTS) % GRAPH_POINTS;

        int x1 = graphX + (i - 1) * xStep;
        int x2 = graphX + i * xStep;

        // V1 - Cyan
        int y1 = graphY + graphH - (graphV1Lux[idx1] / maxLux * graphH);
        int y2 = graphY + graphH - (graphV1Lux[idx2] / maxLux * graphH);
        tft.drawLine(x1, y1, x2, y2, COLOR_CYAN);

        // V2 - Magenta
        y1 = graphY + graphH - (graphV2Lux[idx1] / maxLux * graphH);
        y2 = graphY + graphH - (graphV2Lux[idx2] / maxLux * graphH);
        tft.drawLine(x1, y1, x2, y2, COLOR_MAGENTA);

        // Ext - Yellow
        y1 = graphY + graphH - (graphExtLux[idx1] / maxLux * graphH);
        y2 = graphY + graphH - (graphExtLux[idx2] / maxLux * graphH);
        tft.drawLine(x1, y1, x2, y2, COLOR_YELLOW);
    }
}

// ============================================================
// DIBUJAR BOTONES EN PANTALLA
// ============================================================
void drawButtons() {
    int y = 205;
    int h = 30;
    int spacing = 5;

    // Boton START
    uint16_t startColor = (!testInProgress && isConnected) ? COLOR_GREEN : COLOR_GRAY;
    tft.fillRoundRect(5, y, 100, h, 5, startColor);
    tft.setTextColor(TFT_BLACK, startColor);
    tft.setCursor(20, y + 10);
    tft.print("INICIAR");

    // Boton STOP
    uint16_t stopColor = testInProgress ? COLOR_RED : COLOR_GRAY;
    tft.fillRoundRect(110, y, 100, h, 5, stopColor);
    tft.setTextColor(TFT_WHITE, stopColor);
    tft.setCursor(125, y + 10);
    tft.print("DETENER");

    // Boton INFO
    tft.fillRoundRect(215, y, 100, h, 5, COLOR_PANEL);
    tft.setTextColor(COLOR_CYAN, COLOR_PANEL);
    tft.setCursor(240, y + 10);
    tft.print("INFO");
}

// ============================================================
// DIBUJAR BARRA DE PROGRESO
// ============================================================
void drawProgressBar() {
    int x = 5;
    int y = 175;
    int w = 310;
    int h = 25;

    unsigned long elapsed = millis() - testStartTime;
    float progress = (float)elapsed / testDuration;
    if (progress > 1.0) progress = 1.0;

    int remaining = (testDuration - elapsed) / 1000;
    if (remaining < 0) remaining = 0;

    // Fondo
    tft.fillRoundRect(x, y, w, h, 3, COLOR_PANEL);

    // Barra de progreso
    int barW = (w - 10) * progress;
    tft.fillRoundRect(x + 5, y + 5, barW, h - 10, 2, COLOR_GREEN);

    // Texto
    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(x + w/2 - 30, y + 8);
    tft.printf("PRUEBA: %ds", remaining);
}

// ============================================================
// ACTUALIZAR DISPLAY
// ============================================================
void updateDisplay() {
    switch (currentScreen) {
        case SCREEN_MAIN:
            // Solo actualizar partes dinamicas
            drawConnectionStatus();
            drawSensorPanel(5, 45, "VIDRIO 1", sensorData.v1, COLOR_CYAN);
            drawSensorPanel(110, 45, "VIDRIO 2", sensorData.v2, COLOR_MAGENTA);
            drawSensorPanel(215, 45, "EXTERIOR", sensorData.ext, COLOR_YELLOW);
            drawComparison();
            drawMiniGraph();
            if (testInProgress) {
                drawProgressBar();
            }
            drawButtons();
            break;

        case SCREEN_GRAPH:
            drawGraphScreen();
            break;

        case SCREEN_INFO:
            drawInfoScreen();
            break;
    }
}

// ============================================================
// DIBUJAR PANTALLA DE GRAFICAS
// ============================================================
void drawGraphScreen() {
    tft.fillScreen(COLOR_BG);
    tft.setTextColor(COLOR_CYAN, COLOR_BG);
    tft.setCursor(100, 5);
    tft.print("GRAFICAS EN TIEMPO REAL");

    // Grafica grande
    int graphX = 40;
    int graphY = 30;
    int graphW = 270;
    int graphH = 180;

    tft.drawRect(graphX, graphY, graphW, graphH, COLOR_GRAY);

    if (graphCount < 2) {
        tft.setTextColor(COLOR_GRAY, COLOR_BG);
        tft.setCursor(100, 120);
        tft.print("Sin datos suficientes");
        return;
    }

    // Escala Y
    float maxLux = 1;
    for (int i = 0; i < graphCount && i < GRAPH_POINTS; i++) {
        if (graphV1Lux[i] > maxLux) maxLux = graphV1Lux[i];
        if (graphV2Lux[i] > maxLux) maxLux = graphV2Lux[i];
        if (graphExtLux[i] > maxLux) maxLux = graphExtLux[i];
    }

    // Etiquetas Y
    tft.setTextColor(COLOR_GRAY, COLOR_BG);
    tft.setCursor(5, graphY);
    tft.printf("%.0f", maxLux);
    tft.setCursor(5, graphY + graphH - 10);
    tft.print("0");

    // Leyenda
    tft.setTextColor(COLOR_CYAN, COLOR_BG);
    tft.setCursor(50, 215);
    tft.print("V1");
    tft.setTextColor(COLOR_MAGENTA, COLOR_BG);
    tft.setCursor(100, 215);
    tft.print("V2");
    tft.setTextColor(COLOR_YELLOW, COLOR_BG);
    tft.setCursor(150, 215);
    tft.print("EXT");

    // Dibujar datos
    int points = min(graphCount, GRAPH_POINTS);
    float xStep = (float)graphW / (points - 1);

    for (int i = 1; i < points; i++) {
        int idx1 = (graphIndex - points + i - 1 + GRAPH_POINTS) % GRAPH_POINTS;
        int idx2 = (graphIndex - points + i + GRAPH_POINTS) % GRAPH_POINTS;

        int x1 = graphX + (i - 1) * xStep;
        int x2 = graphX + i * xStep;

        // V1
        int y1 = graphY + graphH - (graphV1Lux[idx1] / maxLux * graphH);
        int y2 = graphY + graphH - (graphV1Lux[idx2] / maxLux * graphH);
        tft.drawLine(x1, y1, x2, y2, COLOR_CYAN);

        // V2
        y1 = graphY + graphH - (graphV2Lux[idx1] / maxLux * graphH);
        y2 = graphY + graphH - (graphV2Lux[idx2] / maxLux * graphH);
        tft.drawLine(x1, y1, x2, y2, COLOR_MAGENTA);

        // Ext
        y1 = graphY + graphH - (graphExtLux[idx1] / maxLux * graphH);
        y2 = graphY + graphH - (graphExtLux[idx2] / maxLux * graphH);
        tft.drawLine(x1, y1, x2, y2, COLOR_YELLOW);
    }

    // Boton volver
    tft.fillRoundRect(250, 215, 60, 20, 3, COLOR_PANEL);
    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(260, 220);
    tft.print("VOLVER");
}

// ============================================================
// DIBUJAR PANTALLA DE INFO
// ============================================================
void drawInfoScreen() {
    tft.fillScreen(COLOR_BG);

    tft.setTextColor(COLOR_CYAN, COLOR_BG);
    tft.setCursor(80, 10);
    tft.setTextSize(2);
    tft.print("SISTEMA INFO");
    tft.setTextSize(1);

    int y = 50;
    int lineH = 20;

    tft.setTextColor(COLOR_WHITE, COLOR_BG);

    tft.setCursor(20, y);
    tft.print("Dispositivo: HMI Portatil ESP32");

    tft.setCursor(20, y + lineH);
    tft.print("Comunicacion: HC-12 RF 433MHz");

    tft.setCursor(20, y + lineH * 2);
    tft.print("Pantalla: TFT 2.8\" 320x240");

    tft.setCursor(20, y + lineH * 3);
    tft.printf("Estado: %s", isConnected ? "CONECTADO" : "DESCONECTADO");

    tft.setCursor(20, y + lineH * 4);
    tft.printf("Prueba: %s", testInProgress ? "EN CURSO" : "INACTIVA");

    tft.setCursor(20, y + lineH * 5);
    tft.printf("Muestras: %d", testSamples);

    // Solicitar info del Arduino
    if (isConnected) {
        sendCommand("INFO");
        sendCommand("BATTERY");
    }

    // Boton volver
    tft.fillRoundRect(130, 200, 60, 25, 3, COLOR_GREEN);
    tft.setTextColor(TFT_BLACK, COLOR_GREEN);
    tft.setCursor(140, 208);
    tft.print("VOLVER");
}

// ============================================================
// MANEJAR BOTONES
// ============================================================
void handleButtons() {
    unsigned long currentTime = millis();

    if (currentTime - lastButtonPress < debounceDelay) {
        return;
    }

    // Boton START
    if (digitalRead(BTN_START_PIN) == LOW) {
        lastButtonPress = currentTime;
        if (!testInProgress && isConnected) {
            startTest();
        }
        beep(50);
    }

    // Boton STOP
    if (digitalRead(BTN_STOP_PIN) == LOW) {
        lastButtonPress = currentTime;
        if (testInProgress) {
            stopTest();
        } else if (currentScreen != SCREEN_MAIN) {
            // Volver a pantalla principal
            currentScreen = SCREEN_MAIN;
            drawMainScreen();
        }
        beep(50);
    }

    // Boton MENU/INFO
    if (digitalRead(BTN_MENU_PIN) == LOW) {
        lastButtonPress = currentTime;

        // Ciclar entre pantallas
        if (currentScreen == SCREEN_MAIN) {
            currentScreen = SCREEN_INFO;
            drawInfoScreen();
        } else if (currentScreen == SCREEN_INFO) {
            currentScreen = SCREEN_GRAPH;
            drawGraphScreen();
        } else {
            currentScreen = SCREEN_MAIN;
            drawMainScreen();
        }
        beep(50);
    }
}

// ============================================================
// MANEJAR COMUNICACION SERIAL (HC-12)
// ============================================================
void handleSerial() {
    while (Serial2.available()) {
        char c = Serial2.read();

        if (c == '\n' || c == '\r') {
            if (rxBuffer.length() > 0) {
                processReceivedData(rxBuffer);
                rxBuffer = "";
            }
        } else {
            rxBuffer += c;

            // Proteccion contra buffer overflow
            if (rxBuffer.length() > 500) {
                rxBuffer = "";
            }
        }
    }
}

// ============================================================
// PROCESAR DATOS RECIBIDOS
// ============================================================
void processReceivedData(String data) {
    data.trim();

    Serial.print("RX: ");
    Serial.println(data);

    lastDataReceived = millis();

    if (data.startsWith("V1_L:")) {
        // Datos de sensores
        parseData(data);
        isConnected = true;

    } else if (data == "PONG") {
        isConnected = true;
        Serial.println("PONG recibido - Conectado");

    } else if (data == "ACK_START") {
        Serial.println("ACK_START recibido");
        isConnected = true;

    } else if (data == "ACK_STOP") {
        Serial.println("ACK_STOP recibido");
        isConnected = true;

    } else if (data.startsWith("SYSTEM_READY")) {
        isConnected = true;
        Serial.println("Sistema Arduino listo");
        beep(100);

    } else if (data.startsWith("INIT:") || data.startsWith("SENSORS:")) {
        Serial.print("Info sistema: ");
        Serial.println(data);

    } else if (data.startsWith("BATTERY:")) {
        Serial.print("Bateria: ");
        Serial.println(data);
    }
}

// ============================================================
// PARSEAR DATOS DE SENSORES
// ============================================================
void parseData(String data) {
    if (!testInProgress) return;

    // Formato: V1_L:xxx,V1_I:xxx,V1_T:xxx,V1_U:xxx,V2_L:xxx,...

    sensorData.v1.valid = false;
    sensorData.v2.valid = false;
    sensorData.ext.valid = false;

    int start = 0;
    int end;

    while ((end = data.indexOf(',', start)) != -1 || start < data.length()) {
        String part;
        if (end == -1) {
            part = data.substring(start);
            start = data.length();
        } else {
            part = data.substring(start, end);
            start = end + 1;
        }

        int colonPos = part.indexOf(':');
        if (colonPos == -1) continue;

        String key = part.substring(0, colonPos);
        float value = part.substring(colonPos + 1).toFloat();

        // Vidrio 1
        if (key == "V1_L") { sensorData.v1.lux = value; sensorData.v1.valid = true; }
        else if (key == "V1_I") sensorData.v1.ir = (int)value;
        else if (key == "V1_T") sensorData.v1.temp = value;
        else if (key == "V1_U") sensorData.v1.uv = value;

        // Vidrio 2
        else if (key == "V2_L") { sensorData.v2.lux = value; sensorData.v2.valid = true; }
        else if (key == "V2_I") sensorData.v2.ir = (int)value;
        else if (key == "V2_T") sensorData.v2.temp = value;
        else if (key == "V2_U") sensorData.v2.uv = value;

        // Exterior
        else if (key == "EXT_L") { sensorData.ext.lux = value; sensorData.ext.valid = true; }
        else if (key == "EXT_I") sensorData.ext.ir = (int)value;
        else if (key == "EXT_T") sensorData.ext.temp = value;
        else if (key == "EXT_U") sensorData.ext.uv = value;
    }

    if (sensorData.v1.valid && sensorData.v2.valid && sensorData.ext.valid) {
        sensorData.dataValid = true;
        sensorData.lastUpdate = millis();
        testSamples++;

        // Agregar a historial de graficas
        addToGraph(sensorData.v1.lux, sensorData.v2.lux, sensorData.ext.lux);
    }
}

// ============================================================
// AGREGAR DATOS A HISTORIAL DE GRAFICAS
// ============================================================
void addToGraph(float v1, float v2, float ext) {
    graphV1Lux[graphIndex] = v1;
    graphV2Lux[graphIndex] = v2;
    graphExtLux[graphIndex] = ext;

    graphIndex = (graphIndex + 1) % GRAPH_POINTS;
    if (graphCount < GRAPH_POINTS) graphCount++;
}

// ============================================================
// ENVIAR COMANDO AL ARDUINO
// ============================================================
void sendCommand(const char* cmd) {
    Serial2.println(cmd);
    Serial.print("TX: ");
    Serial.println(cmd);
}

// ============================================================
// INICIAR PRUEBA
// ============================================================
void startTest() {
    if (!isConnected) {
        Serial.println("No conectado - no se puede iniciar prueba");
        return;
    }

    testInProgress = true;
    testStartTime = millis();
    testSamples = 0;

    // Limpiar historial de graficas
    graphIndex = 0;
    graphCount = 0;
    memset(graphV1Lux, 0, sizeof(graphV1Lux));
    memset(graphV2Lux, 0, sizeof(graphV2Lux));
    memset(graphExtLux, 0, sizeof(graphExtLux));

    // Limpiar datos
    sensorData.dataValid = false;

    sendCommand("START");

    beep(200);
    Serial.println("Prueba iniciada");

    if (currentScreen == SCREEN_MAIN) {
        drawMainScreen();
    }
}

// ============================================================
// DETENER PRUEBA
// ============================================================
void stopTest() {
    testInProgress = false;
    sendCommand("STOP");

    beep(100);
    delay(100);
    beep(100);

    Serial.println("Prueba detenida manualmente");
    Serial.printf("Muestras recolectadas: %d\n", testSamples);

    if (currentScreen == SCREEN_MAIN) {
        drawMainScreen();
    }
}

// ============================================================
// FINALIZAR PRUEBA (60 segundos)
// ============================================================
void finishTest() {
    testInProgress = false;
    sendCommand("STOP");

    // Beep de finalizacion
    beep(300);
    delay(100);
    beep(150);
    delay(100);
    beep(150);

    Serial.println("Prueba completada (60s)");
    Serial.printf("Total muestras: %d\n", testSamples);

    // Mostrar resumen
    if (currentScreen == SCREEN_MAIN) {
        tft.fillRect(0, 175, 320, 25, COLOR_GREEN);
        tft.setTextColor(TFT_BLACK, COLOR_GREEN);
        tft.setCursor(80, 182);
        tft.printf("COMPLETADO - %d muestras", testSamples);
    }
}

// ============================================================
// PING AL DISPOSITIVO
// ============================================================
void pingDevice() {
    sendCommand("PING");
}

// ============================================================
// BEEP
// ============================================================
void beep(int duration) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(duration);
    digitalWrite(BUZZER_PIN, LOW);
}
