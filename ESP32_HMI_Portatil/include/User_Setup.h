/*
 * ============================================================
 * CONFIGURACION TFT_eSPI PARA PANTALLA 2.8" SPI 240x320
 * ============================================================
 *
 * Este archivo configura la libreria TFT_eSPI para usar con:
 * - ESP32 DevKit
 * - Pantalla TFT 2.8" SPI 240x320 (ILI9341)
 *
 * IMPORTANTE: Este archivo debe copiarse a la carpeta de la
 * libreria TFT_eSPI si no se usa PlatformIO con lib_archive = no
 *
 * ============================================================
 */

// ============================================================
// SELECCION DE DRIVER
// ============================================================
#define ILI9341_DRIVER

// ============================================================
// RESOLUCION DE PANTALLA
// ============================================================
#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// ============================================================
// PINES SPI PARA ESP32
// ============================================================

// Chip Select (CS) - Pin de seleccion
#define TFT_CS   5

// Data/Command (DC) - tambien llamado RS
#define TFT_DC   2

// Reset (RST) - Pin de reinicio
#define TFT_RST  4

// Backlight (BL/LED) - Retroiluminacion (opcional)
// #define TFT_BL   27
// #define TFT_BACKLIGHT_ON HIGH

// ============================================================
// PINES SPI HARDWARE (ESP32 VSPI)
// ============================================================
// Estos son los pines por defecto del VSPI del ESP32
// MOSI = GPIO 23
// MISO = GPIO 19 (no se usa para TFT solo escritura)
// SCLK = GPIO 18

// Si quieres usar pines personalizados, descomenta:
// #define TFT_MOSI 23
// #define TFT_MISO 19
// #define TFT_SCLK 18

// ============================================================
// VELOCIDAD SPI
// ============================================================
// 40MHz funciona bien con la mayoria de pantallas
// Puedes probar 80MHz si la pantalla lo soporta
#define SPI_FREQUENCY  40000000

// Frecuencia para lectura (menor para estabilidad)
#define SPI_READ_FREQUENCY  20000000

// Frecuencia para touch (si se usa XPT2046)
#define SPI_TOUCH_FREQUENCY  2500000

// ============================================================
// FUENTES INCLUIDAS
// ============================================================
#define LOAD_GLCD   // Fuente original Adafruit 8 pixel
#define LOAD_FONT2  // Fuente pequeña 16 pixel
#define LOAD_FONT4  // Fuente mediana 26 pixel
#define LOAD_FONT6  // Fuente grande solo numeros 48 pixel
#define LOAD_FONT7  // Fuente 7 segmentos 48 pixel
#define LOAD_FONT8  // Fuente grande 75 pixel
#define LOAD_GFXFF  // Fuentes FreeFonts

// Fuentes suaves (smooth fonts)
#define SMOOTH_FONT

// ============================================================
// CONFIGURACION TOUCH (XPT2046) - OPCIONAL
// ============================================================
// Descomenta si tu pantalla tiene touch

// #define TOUCH_CS 15
// #define TOUCH_IRQ -1  // No usar interrupcion

// Calibracion del touch (ajustar segun tu pantalla)
// #define TOUCH_CALIBRATION_DATA { 350, 3600, 350, 3600, 2 }

// ============================================================
// OTRAS OPCIONES
// ============================================================

// Usar transacciones SPI (recomendado para estabilidad)
#define SUPPORT_TRANSACTIONS

// Habilitar DMA para ESP32 (mejora velocidad)
// #define USE_HSPI_PORT

// ============================================================
// PINES ALTERNATIVOS COMUNES
// ============================================================
// Si tu pantalla tiene pines diferentes, aqui hay configuraciones
// alternativas comunes:
//
// CONFIGURACION A (comun):
// TFT_CS   = 5
// TFT_DC   = 2
// TFT_RST  = 4
// MOSI     = 23
// SCLK     = 18
//
// CONFIGURACION B:
// TFT_CS   = 15
// TFT_DC   = 2
// TFT_RST  = 4
// MOSI     = 13
// SCLK     = 14
//
// CONFIGURACION C (HSPI):
// TFT_CS   = 15
// TFT_DC   = 27
// TFT_RST  = 26
// MOSI     = 13
// SCLK     = 14
