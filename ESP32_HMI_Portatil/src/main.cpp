/*
 * ============================================================
 * HMI PORTATIL - EVALUACION DE VIDRIOS POLARIZADOS
 * ============================================================
 * Hardware: ESP32 + TFT 2.8" SPI 240x320 (ILI9341) + HC-12
 * Comunicacion: RF 433MHz via HC-12
 *
 * Dispositivo INDEPENDIENTE que replica la interfaz del HMI PC
 * Funciona como alternativa cuando no se puede usar la PC
 *
 * Version: 2.0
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
#define HC12_SET_PIN 4  // Pin SET del HC-12 (opcional)

// Botones fisicos
#define BTN_START_PIN 32   // Boton INICIAR PRUEBA
#define BTN_STOP_PIN 33    // Boton DETENER PRUEBA
#define BTN_MODE_PIN 25    // Boton CAMBIAR VISTA

// LED indicador
#define LED_STATUS_PIN 2   // LED integrado del ESP32

// Buzzer (opcional)
#define BUZZER_PIN 26

// ============================================================
// COLORES - Exactamente igual al HMI PC (RGB565)
// ============================================================
#define COLOR_BG          0x1082  // #1a1a2e - Fondo principal
#define COLOR_HEADER      0x1105  // #16213e - Header/barras
#define COLOR_PANEL       0x0861  // #0f3460 - Paneles
#define COLOR_CYAN        0x06DF  // #00d9ff - Vidrio 1 / Acentos
#define COLOR_MAGENTA     0xF80D  // #ff006e - Vidrio 2
#define COLOR_YELLOW      0xFDE0  // #ffbe0b - Exterior
#define COLOR_GREEN       0x2E69  // #2ed573 - OK/Start
#define COLOR_RED         0xF886  // #ff4757 - Error/Stop
#define COLOR_ORANGE      0xFD20  // #ffa502 - Progreso
#define COLOR_WHITE       0xFFFF
#define COLOR_GRAY        0x9CF3  // #95afc0 - Texto secundario
#define COLOR_DARK_BG     0x0821  // #0a0e27 - Fondo log

// ============================================================
// INSTANCIAS Y VARIABLES
// ============================================================
TFT_eSPI tft = TFT_eSPI();

// Datos de sensores
struct SensorData {
    float lux;
    int ir;
    float temp;
    float uv;
    bool valid;
};

struct {
    SensorData v1;
    SensorData v2;
    SensorData ext;
    bool dataValid;
} sensors;

// Estado del sistema
bool isConnected = false;
bool testInProgress = false;
unsigned long testStartTime = 0;
const unsigned long TEST_DURATION = 60000;  // 60 segundos
int testSamples = 0;

// Historial para graficas
#define GRAPH_POINTS 60
float historyV1[GRAPH_POINTS];
float historyV2[GRAPH_POINTS];
float historyExt[GRAPH_POINTS];
float historyV1Temp[GRAPH_POINTS];
float historyV2Temp[GRAPH_POINTS];
float historyExtTemp[GRAPH_POINTS];
float historyV1UV[GRAPH_POINTS];
float historyV2UV[GRAPH_POINTS];
float historyExtUV[GRAPH_POINTS];
int historyIndex = 0;
int historyCount = 0;

// Modos de pantalla
enum ViewMode {
    VIEW_MAIN,      // Vista principal con datos
    VIEW_GRAPH_LUX, // Grafica de LUX
    VIEW_GRAPH_TEMP,// Grafica de Temperatura
    VIEW_GRAPH_UV   // Grafica de UV
};
ViewMode currentView = VIEW_MAIN;

// Comunicacion
String rxBuffer = "";
unsigned long lastDataTime = 0;
unsigned long lastPingTime = 0;
unsigned long lastRefresh = 0;

// Debounce
unsigned long lastBtnTime = 0;
const unsigned long BTN_DEBOUNCE = 250;

// ============================================================
// PROTOTIPOS
// ============================================================
void setupDisplay();
void setupHC12();
void setupButtons();
void drawMainView();
void drawHeader();
void drawConnectionBar();
void drawSensorPanel(int x, int y, int w, int h, const char* title, SensorData& data, uint16_t color);
void drawComparisonPanel();
void drawControlButtons();
void drawProgressBar();
void drawGraphView(const char* title, float* v1, float* v2, float* ext, const char* unit);
void updateMainView();
void handleButtons();
void handleSerial();
void processMessage(String msg);
void parseData(String data);
void sendCmd(const char* cmd);
void startTest();
void stopTest();
void finishTest();
void addToHistory();
void beep(int ms);

// ============================================================
// SETUP
// ============================================================
void setup() {
    Serial.begin(115200);
    Serial.println("\n========================================");
    Serial.println("  HMI PORTATIL - VIDRIOS POLARIZADOS");
    Serial.println("  Comunicacion: HC-12 RF 433MHz");
    Serial.println("========================================\n");

    // Inicializar
    memset(&sensors, 0, sizeof(sensors));
    memset(historyV1, 0, sizeof(historyV1));
    memset(historyV2, 0, sizeof(historyV2));
    memset(historyExt, 0, sizeof(historyExt));

    setupDisplay();
    setupHC12();
    setupButtons();

    pinMode(LED_STATUS_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);

    // Beep inicio
    beep(150);
    delay(80);
    beep(80);

    drawMainView();

    delay(500);
    sendCmd("PING");
}

// ============================================================
// LOOP
// ============================================================
void loop() {
    unsigned long now = millis();

    handleSerial();
    handleButtons();

    // Ping periodico
    if (now - lastPingTime >= 3000) {
        sendCmd("PING");
        lastPingTime = now;
    }

    // Verificar timeout conexion
    if (isConnected && (now - lastDataTime > 8000)) {
        isConnected = false;
        if (currentView == VIEW_MAIN) drawConnectionBar();
    }

    // Actualizar pantalla
    if (now - lastRefresh >= 300) {
        if (currentView == VIEW_MAIN) {
            updateMainView();
        }
        lastRefresh = now;
    }

    // Verificar fin de prueba
    if (testInProgress && (now - testStartTime >= TEST_DURATION)) {
        finishTest();
    }

    // LED status
    if (testInProgress) {
        digitalWrite(LED_STATUS_PIN, (now / 500) % 2);
    } else {
        digitalWrite(LED_STATUS_PIN, isConnected ? HIGH : LOW);
    }

    delay(10);
}

// ============================================================
// CONFIGURACION DISPLAY
// ============================================================
void setupDisplay() {
    tft.init();
    tft.setRotation(1);  // Landscape 320x240
    tft.fillScreen(COLOR_BG);
    Serial.println("Display: 320x240 Landscape");
}

// ============================================================
// CONFIGURACION HC-12
// ============================================================
void setupHC12() {
    Serial2.begin(9600, SERIAL_8N1, HC12_RX_PIN, HC12_TX_PIN);
    pinMode(HC12_SET_PIN, OUTPUT);
    digitalWrite(HC12_SET_PIN, HIGH);  // Modo normal
    Serial.println("HC-12: Inicializado (9600 baud)");
}

// ============================================================
// CONFIGURACION BOTONES
// ============================================================
void setupButtons() {
    pinMode(BTN_START_PIN, INPUT_PULLUP);
    pinMode(BTN_STOP_PIN, INPUT_PULLUP);
    pinMode(BTN_MODE_PIN, INPUT_PULLUP);
    Serial.println("Botones: GPIO 32, 33, 25");
}

// ============================================================
// DIBUJAR VISTA PRINCIPAL (similar al HMI PC)
// ============================================================
void drawMainView() {
    tft.fillScreen(COLOR_BG);

    drawHeader();
    drawConnectionBar();

    // 3 paneles de sensores en fila
    drawSensorPanel(3, 42, 103, 95, "VIDRIO 1", sensors.v1, COLOR_CYAN);
    drawSensorPanel(109, 42, 103, 95, "VIDRIO 2", sensors.v2, COLOR_MAGENTA);
    drawSensorPanel(215, 42, 103, 95, "EXTERIOR", sensors.ext, COLOR_YELLOW);

    // Panel de comparacion
    drawComparisonPanel();

    // Barra de progreso o botones
    if (testInProgress) {
        drawProgressBar();
    }

    // Botones de control
    drawControlButtons();
}

// ============================================================
// HEADER - Titulo del sistema
// ============================================================
void drawHeader() {
    tft.fillRect(0, 0, 320, 22, COLOR_HEADER);

    // Titulo centrado
    tft.setTextColor(COLOR_CYAN, COLOR_HEADER);
    tft.setTextSize(1);
    tft.setCursor(35, 7);
    tft.print("SISTEMA EVALUACION VIDRIOS - RF HC-12");
}

// ============================================================
// BARRA DE CONEXION
// ============================================================
void drawConnectionBar() {
    tft.fillRect(0, 22, 320, 18, COLOR_BG);

    // Indicador circular
    uint16_t dotColor = isConnected ? COLOR_GREEN : COLOR_RED;
    tft.fillCircle(12, 31, 5, dotColor);

    // Texto estado
    tft.setTextColor(dotColor, COLOR_BG);
    tft.setTextSize(1);
    tft.setCursor(22, 28);

    if (isConnected) {
        tft.print("Conectado (HC-12)");
    } else {
        tft.print("Sin conexion");
    }

    // Muestras durante prueba
    if (testInProgress) {
        tft.setTextColor(COLOR_ORANGE, COLOR_BG);
        tft.setCursor(220, 28);
        tft.printf("Muestras: %d", testSamples);
    }
}

// ============================================================
// PANEL DE SENSOR - Replica el estilo del HMI PC
// ============================================================
void drawSensorPanel(int x, int y, int w, int h, const char* title, SensorData& data, uint16_t color) {
    // Fondo del panel
    tft.fillRoundRect(x, y, w, h, 4, COLOR_PANEL);

    // Barra de titulo con color
    tft.fillRoundRect(x, y, w, 16, 4, color);
    tft.fillRect(x, y + 10, w, 6, color);  // Cubrir esquinas inferiores

    // Titulo centrado
    tft.setTextColor(TFT_BLACK, color);
    tft.setTextSize(1);
    int titleLen = strlen(title) * 6;
    tft.setCursor(x + (w - titleLen) / 2, y + 4);
    tft.print(title);

    // Datos del sensor
    int dataY = y + 20;
    int lineH = 18;

    tft.setTextColor(color, COLOR_PANEL);

    // LUX
    tft.setCursor(x + 4, dataY);
    tft.print("LUX");
    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(x + 35, dataY);
    if (data.valid && testInProgress) {
        tft.printf("%.1f", data.lux);
    } else {
        tft.print("--");
    }

    // IR
    tft.setTextColor(color, COLOR_PANEL);
    tft.setCursor(x + 4, dataY + lineH);
    tft.print("IR");
    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(x + 35, dataY + lineH);
    if (data.valid && testInProgress) {
        tft.printf("%d", data.ir);
    } else {
        tft.print("--");
    }

    // TEMP
    tft.setTextColor(color, COLOR_PANEL);
    tft.setCursor(x + 4, dataY + lineH * 2);
    tft.print("TEMP");
    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(x + 35, dataY + lineH * 2);
    if (data.valid && testInProgress) {
        tft.printf("%.1f", data.temp);
        tft.setTextColor(COLOR_GRAY, COLOR_PANEL);
        tft.print("C");
    } else {
        tft.print("--");
    }

    // UV
    tft.setTextColor(color, COLOR_PANEL);
    tft.setCursor(x + 4, dataY + lineH * 3);
    tft.print("UV");
    tft.setTextColor(COLOR_WHITE, COLOR_PANEL);
    tft.setCursor(x + 35, dataY + lineH * 3);
    if (data.valid && testInProgress) {
        tft.printf("%.2f", data.uv);
    } else {
        tft.print("--");
    }
}

// ============================================================
// PANEL DE COMPARACION
// ============================================================
void drawComparisonPanel() {
    int x = 3;
    int y = 140;
    int w = 314;
    int h = 38;

    tft.fillRoundRect(x, y, w, h, 4, COLOR_HEADER);

    // Titulo
    tft.setTextColor(COLOR_WHITE, COLOR_HEADER);
    tft.setTextSize(1);
    tft.setCursor(x + 8, y + 5);
    tft.print("COMPARACION");

    if (sensors.dataValid && sensors.ext.lux > 0 && testInProgress) {
        float rejV1 = ((sensors.ext.lux - sensors.v1.lux) / sensors.ext.lux) * 100;
        float rejV2 = ((sensors.ext.lux - sensors.v2.lux) / sensors.ext.lux) * 100;

        // Rechazo V1
        tft.setTextColor(COLOR_CYAN, COLOR_HEADER);
        tft.setCursor(x + 8, y + 22);
        tft.printf("V1: %.1f%%", rejV1);

        // Separador
        tft.setTextColor(COLOR_GRAY, COLOR_HEADER);
        tft.setCursor(x + 85, y + 22);
        tft.print("|");

        // Rechazo V2
        tft.setTextColor(COLOR_MAGENTA, COLOR_HEADER);
        tft.setCursor(x + 100, y + 22);
        tft.printf("V2: %.1f%%", rejV2);

        // Mejor vidrio
        tft.setTextColor(COLOR_GREEN, COLOR_HEADER);
        tft.setCursor(x + 200, y + 22);
        if (rejV1 > rejV2) {
            tft.print("MEJOR: VIDRIO 1");
        } else if (rejV2 > rejV1) {
            tft.print("MEJOR: VIDRIO 2");
        } else {
            tft.print("IGUALES");
        }
    } else {
        tft.setTextColor(COLOR_GRAY, COLOR_HEADER);
        tft.setCursor(x + 8, y + 22);
        tft.print("Esperando datos de prueba...");
    }
}

// ============================================================
// BARRA DE PROGRESO DE PRUEBA
// ============================================================
void drawProgressBar() {
    int x = 3;
    int y = 181;
    int w = 314;
    int h = 22;

    unsigned long elapsed = millis() - testStartTime;
    float progress = (float)elapsed / TEST_DURATION;
    if (progress > 1.0) progress = 1.0;

    int remaining = (TEST_DURATION - elapsed) / 1000;
    if (remaining < 0) remaining = 0;

    // Fondo
    tft.fillRoundRect(x, y, w, h, 4, COLOR_PANEL);

    // Barra de progreso
    int barW = (int)((w - 6) * progress);
    if (barW > 0) {
        tft.fillRoundRect(x + 3, y + 3, barW, h - 6, 3, COLOR_GREEN);
    }

    // Texto centrado
    tft.setTextColor(COLOR_WHITE, barW > w/2 ? COLOR_GREEN : COLOR_PANEL);
    tft.setTextSize(1);
    tft.setCursor(x + w/2 - 40, y + 7);
    tft.printf("PRUEBA EN CURSO: %ds", remaining);
}

// ============================================================
// BOTONES DE CONTROL
// ============================================================
void drawControlButtons() {
    int y = 206;
    int h = 30;

    // Boton INICIAR
    uint16_t startBg = (!testInProgress && isConnected) ? COLOR_GREEN : COLOR_PANEL;
    uint16_t startFg = (!testInProgress && isConnected) ? TFT_BLACK : COLOR_GRAY;

    tft.fillRoundRect(3, y, 100, h, 5, startBg);
    tft.setTextColor(startFg, startBg);
    tft.setTextSize(1);
    tft.setCursor(12, y + 11);
    tft.print("INICIAR 60s");

    // Boton DETENER
    uint16_t stopBg = testInProgress ? COLOR_RED : COLOR_PANEL;
    uint16_t stopFg = testInProgress ? TFT_WHITE : COLOR_GRAY;

    tft.fillRoundRect(108, y, 100, h, 5, stopBg);
    tft.setTextColor(stopFg, stopBg);
    tft.setCursor(130, y + 11);
    tft.print("DETENER");

    // Boton VER GRAFICAS
    tft.fillRoundRect(213, y, 104, h, 5, COLOR_PANEL);
    tft.setTextColor(COLOR_CYAN, COLOR_PANEL);
    tft.setCursor(225, y + 11);
    tft.print("GRAFICAS");
}

// ============================================================
// ACTUALIZAR VISTA PRINCIPAL (sin redibujar todo)
// ============================================================
void updateMainView() {
    drawConnectionBar();

    // Actualizar paneles de sensores
    drawSensorPanel(3, 42, 103, 95, "VIDRIO 1", sensors.v1, COLOR_CYAN);
    drawSensorPanel(109, 42, 103, 95, "VIDRIO 2", sensors.v2, COLOR_MAGENTA);
    drawSensorPanel(215, 42, 103, 95, "EXTERIOR", sensors.ext, COLOR_YELLOW);

    // Actualizar comparacion
    drawComparisonPanel();

    // Actualizar progreso
    if (testInProgress) {
        drawProgressBar();
    } else {
        // Limpiar area de progreso
        tft.fillRect(3, 181, 314, 22, COLOR_BG);
    }

    drawControlButtons();
}

// ============================================================
// DIBUJAR VISTA DE GRAFICA
// ============================================================
void drawGraphView(const char* title, float* v1, float* v2, float* ext, const char* unit) {
    tft.fillScreen(COLOR_BG);

    // Header
    tft.fillRect(0, 0, 320, 22, COLOR_HEADER);
    tft.setTextColor(COLOR_CYAN, COLOR_HEADER);
    tft.setTextSize(1);
    tft.setCursor(80, 7);
    tft.print("GRAFICA: ");
    tft.print(title);

    // Area de grafica
    int gx = 40;
    int gy = 30;
    int gw = 270;
    int gh = 160;

    tft.drawRect(gx, gy, gw, gh, COLOR_GRAY);

    if (historyCount < 2) {
        tft.setTextColor(COLOR_GRAY, COLOR_BG);
        tft.setCursor(100, 110);
        tft.print("Sin datos suficientes");
    } else {
        // Encontrar maximo
        float maxVal = 1;
        for (int i = 0; i < historyCount && i < GRAPH_POINTS; i++) {
            if (v1[i] > maxVal) maxVal = v1[i];
            if (v2[i] > maxVal) maxVal = v2[i];
            if (ext[i] > maxVal) maxVal = ext[i];
        }

        // Etiquetas Y
        tft.setTextColor(COLOR_GRAY, COLOR_BG);
        tft.setCursor(5, gy);
        tft.printf("%.0f", maxVal);
        tft.setCursor(5, gy + gh - 10);
        tft.print("0");

        // Dibujar lineas
        int points = min(historyCount, GRAPH_POINTS);
        float xStep = (float)gw / (points - 1);

        for (int i = 1; i < points; i++) {
            int idx1 = (historyIndex - points + i - 1 + GRAPH_POINTS) % GRAPH_POINTS;
            int idx2 = (historyIndex - points + i + GRAPH_POINTS) % GRAPH_POINTS;

            int x1 = gx + (i - 1) * xStep;
            int x2 = gx + i * xStep;

            // V1 - Cyan
            int y1 = gy + gh - (v1[idx1] / maxVal * gh);
            int y2 = gy + gh - (v1[idx2] / maxVal * gh);
            tft.drawLine(x1, y1, x2, y2, COLOR_CYAN);

            // V2 - Magenta
            y1 = gy + gh - (v2[idx1] / maxVal * gh);
            y2 = gy + gh - (v2[idx2] / maxVal * gh);
            tft.drawLine(x1, y1, x2, y2, COLOR_MAGENTA);

            // Ext - Yellow
            y1 = gy + gh - (ext[idx1] / maxVal * gh);
            y2 = gy + gh - (ext[idx2] / maxVal * gh);
            tft.drawLine(x1, y1, x2, y2, COLOR_YELLOW);
        }
    }

    // Leyenda
    int ly = 200;
    tft.fillCircle(50, ly + 8, 4, COLOR_CYAN);
    tft.setTextColor(COLOR_WHITE, COLOR_BG);
    tft.setCursor(60, ly + 4);
    tft.print("V1");

    tft.fillCircle(100, ly + 8, 4, COLOR_MAGENTA);
    tft.setCursor(110, ly + 4);
    tft.print("V2");

    tft.fillCircle(150, ly + 8, 4, COLOR_YELLOW);
    tft.setCursor(160, ly + 4);
    tft.print("EXT");

    // Unidad
    tft.setTextColor(COLOR_GRAY, COLOR_BG);
    tft.setCursor(200, ly + 4);
    tft.print("Unidad: ");
    tft.print(unit);

    // Boton volver
    tft.fillRoundRect(3, 220, 80, 18, 3, COLOR_RED);
    tft.setTextColor(TFT_WHITE, COLOR_RED);
    tft.setCursor(18, 225);
    tft.print("VOLVER");

    // Boton siguiente
    tft.fillRoundRect(237, 220, 80, 18, 3, COLOR_CYAN);
    tft.setTextColor(TFT_BLACK, COLOR_CYAN);
    tft.setCursor(245, 225);
    tft.print("SIGUIENTE");
}

// ============================================================
// MANEJAR BOTONES
// ============================================================
void handleButtons() {
    unsigned long now = millis();
    if (now - lastBtnTime < BTN_DEBOUNCE) return;

    // BOTON START (GPIO 32)
    if (digitalRead(BTN_START_PIN) == LOW) {
        lastBtnTime = now;
        beep(50);

        if (currentView != VIEW_MAIN) {
            // Volver a vista principal
            currentView = VIEW_MAIN;
            drawMainView();
        } else if (!testInProgress && isConnected) {
            startTest();
        }
    }

    // BOTON STOP (GPIO 33)
    if (digitalRead(BTN_STOP_PIN) == LOW) {
        lastBtnTime = now;
        beep(50);

        if (testInProgress) {
            stopTest();
        } else if (currentView != VIEW_MAIN) {
            currentView = VIEW_MAIN;
            drawMainView();
        }
    }

    // BOTON MODE (GPIO 25) - Cambiar vista de graficas
    if (digitalRead(BTN_MODE_PIN) == LOW) {
        lastBtnTime = now;
        beep(50);

        // Ciclar entre vistas
        switch (currentView) {
            case VIEW_MAIN:
                currentView = VIEW_GRAPH_LUX;
                drawGraphView("LUZ VISIBLE", historyV1, historyV2, historyExt, "lux");
                break;
            case VIEW_GRAPH_LUX:
                currentView = VIEW_GRAPH_TEMP;
                drawGraphView("TEMPERATURA", historyV1Temp, historyV2Temp, historyExtTemp, "C");
                break;
            case VIEW_GRAPH_TEMP:
                currentView = VIEW_GRAPH_UV;
                drawGraphView("RADIACION UV", historyV1UV, historyV2UV, historyExtUV, "mW/cm2");
                break;
            case VIEW_GRAPH_UV:
                currentView = VIEW_MAIN;
                drawMainView();
                break;
        }
    }
}

// ============================================================
// MANEJAR COMUNICACION SERIAL HC-12
// ============================================================
void handleSerial() {
    while (Serial2.available()) {
        char c = Serial2.read();

        if (c == '\n' || c == '\r') {
            if (rxBuffer.length() > 0) {
                processMessage(rxBuffer);
                rxBuffer = "";
            }
        } else {
            rxBuffer += c;
            if (rxBuffer.length() > 500) rxBuffer = "";
        }
    }
}

// ============================================================
// PROCESAR MENSAJE RECIBIDO
// ============================================================
void processMessage(String msg) {
    msg.trim();
    Serial.print("RX: ");
    Serial.println(msg);

    lastDataTime = millis();

    if (msg.startsWith("V1_L:")) {
        parseData(msg);
        isConnected = true;
    }
    else if (msg == "PONG") {
        isConnected = true;
        Serial.println(">> PONG - Conectado");
    }
    else if (msg == "ACK_START") {
        isConnected = true;
        Serial.println(">> Prueba iniciada en Arduino");
    }
    else if (msg == "ACK_STOP") {
        isConnected = true;
        Serial.println(">> Prueba detenida en Arduino");
    }
    else if (msg.startsWith("SYSTEM_READY")) {
        isConnected = true;
        beep(100);
        Serial.println(">> Arduino LISTO");
    }
    else if (msg.startsWith("INIT:") || msg.startsWith("SENSORS:") || msg.startsWith("BATTERY:")) {
        Serial.print(">> Info: ");
        Serial.println(msg);
    }
}

// ============================================================
// PARSEAR DATOS DE SENSORES
// ============================================================
void parseData(String data) {
    // Solo procesar si hay prueba activa
    if (!testInProgress) return;

    sensors.v1.valid = false;
    sensors.v2.valid = false;
    sensors.ext.valid = false;

    int start = 0;
    int end;

    while ((end = data.indexOf(',', start)) != -1 || start < (int)data.length()) {
        String part;
        if (end == -1) {
            part = data.substring(start);
            start = data.length();
        } else {
            part = data.substring(start, end);
            start = end + 1;
        }

        int colon = part.indexOf(':');
        if (colon == -1) continue;

        String key = part.substring(0, colon);
        float val = part.substring(colon + 1).toFloat();

        // Vidrio 1
        if (key == "V1_L") { sensors.v1.lux = val; sensors.v1.valid = true; }
        else if (key == "V1_I") sensors.v1.ir = (int)val;
        else if (key == "V1_T") sensors.v1.temp = val;
        else if (key == "V1_U") sensors.v1.uv = val;

        // Vidrio 2
        else if (key == "V2_L") { sensors.v2.lux = val; sensors.v2.valid = true; }
        else if (key == "V2_I") sensors.v2.ir = (int)val;
        else if (key == "V2_T") sensors.v2.temp = val;
        else if (key == "V2_U") sensors.v2.uv = val;

        // Exterior
        else if (key == "EXT_L") { sensors.ext.lux = val; sensors.ext.valid = true; }
        else if (key == "EXT_I") sensors.ext.ir = (int)val;
        else if (key == "EXT_T") sensors.ext.temp = val;
        else if (key == "EXT_U") sensors.ext.uv = val;
    }

    if (sensors.v1.valid && sensors.v2.valid && sensors.ext.valid) {
        sensors.dataValid = true;
        testSamples++;
        addToHistory();
    }
}

// ============================================================
// AGREGAR AL HISTORIAL DE GRAFICAS
// ============================================================
void addToHistory() {
    historyV1[historyIndex] = sensors.v1.lux;
    historyV2[historyIndex] = sensors.v2.lux;
    historyExt[historyIndex] = sensors.ext.lux;

    historyV1Temp[historyIndex] = sensors.v1.temp;
    historyV2Temp[historyIndex] = sensors.v2.temp;
    historyExtTemp[historyIndex] = sensors.ext.temp;

    historyV1UV[historyIndex] = sensors.v1.uv;
    historyV2UV[historyIndex] = sensors.v2.uv;
    historyExtUV[historyIndex] = sensors.ext.uv;

    historyIndex = (historyIndex + 1) % GRAPH_POINTS;
    if (historyCount < GRAPH_POINTS) historyCount++;
}

// ============================================================
// ENVIAR COMANDO
// ============================================================
void sendCmd(const char* cmd) {
    Serial2.println(cmd);
    Serial.print("TX: ");
    Serial.println(cmd);
}

// ============================================================
// INICIAR PRUEBA
// ============================================================
void startTest() {
    if (!isConnected) {
        Serial.println("ERROR: No conectado");
        return;
    }

    testInProgress = true;
    testStartTime = millis();
    testSamples = 0;

    // Limpiar historial
    historyIndex = 0;
    historyCount = 0;
    memset(historyV1, 0, sizeof(historyV1));
    memset(historyV2, 0, sizeof(historyV2));
    memset(historyExt, 0, sizeof(historyExt));
    memset(historyV1Temp, 0, sizeof(historyV1Temp));
    memset(historyV2Temp, 0, sizeof(historyV2Temp));
    memset(historyExtTemp, 0, sizeof(historyExtTemp));
    memset(historyV1UV, 0, sizeof(historyV1UV));
    memset(historyV2UV, 0, sizeof(historyV2UV));
    memset(historyExtUV, 0, sizeof(historyExtUV));

    sensors.dataValid = false;

    sendCmd("START");
    beep(200);

    Serial.println("=== PRUEBA INICIADA (60s) ===");

    if (currentView == VIEW_MAIN) {
        drawMainView();
    }
}

// ============================================================
// DETENER PRUEBA
// ============================================================
void stopTest() {
    testInProgress = false;
    sendCmd("STOP");

    beep(100);
    delay(80);
    beep(100);

    Serial.println("=== PRUEBA DETENIDA ===");
    Serial.printf("Muestras: %d\n", testSamples);

    if (currentView == VIEW_MAIN) {
        drawMainView();
    }
}

// ============================================================
// FINALIZAR PRUEBA (60s completados)
// ============================================================
void finishTest() {
    testInProgress = false;
    sendCmd("STOP");

    // Beep triple
    beep(250);
    delay(100);
    beep(150);
    delay(100);
    beep(150);

    Serial.println("=== PRUEBA COMPLETADA ===");
    Serial.printf("Total muestras: %d\n", testSamples);

    // Mostrar mensaje en pantalla
    if (currentView == VIEW_MAIN) {
        tft.fillRoundRect(3, 181, 314, 22, 4, COLOR_GREEN);
        tft.setTextColor(TFT_BLACK, COLOR_GREEN);
        tft.setTextSize(1);
        tft.setCursor(70, 187);
        tft.printf("PRUEBA COMPLETADA - %d muestras", testSamples);
    }
}

// ============================================================
// BEEP
// ============================================================
void beep(int ms) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(ms);
    digitalWrite(BUZZER_PIN, LOW);
}
