# HMI Portatil - Diagrama de Conexiones

## Sistema de Evaluacion de Vidrios Polarizados
### Control Remoto con ESP32 + TFT 2.8" + HC-12

---

## Componentes Necesarios

| Componente | Modelo | Cantidad |
|------------|--------|----------|
| Microcontrolador | ESP32 DevKit V1 | 1 |
| Pantalla | TFT 2.8" SPI 240x320 ILI9341 | 1 |
| Modulo RF | HC-12 433MHz | 1 |
| Pulsadores | 6x6mm | 3 |
| Buzzer | Pasivo 5V | 1 |
| Resistencias | 10K (pull-up) | 3 |
| Bateria | LiPo 3.7V 2000mAh | 1 |
| Modulo carga | TP4056 con proteccion | 1 |
| Regulador | AMS1117-3.3V | 1 |

---

## Diagrama de Conexiones ESP32

```
                    ESP32 DevKit V1
                   +-----------------+
                   |                 |
    TFT_CS    -----| GPIO 5     3V3  |-----> TFT VCC, HC12 VCC
    TFT_DC    -----| GPIO 2     GND  |-----> GND comun
    TFT_RST   -----| GPIO 4     GPIO23|----> TFT MOSI (SDA)
    HC12_SET  -----| GPIO 4     GPIO18|----> TFT SCK (SCL)
                   |            GPIO19|----> TFT MISO (no usado)
    HC12_TX   -----| GPIO 17          |
    HC12_RX   -----| GPIO 16          |
                   |                 |
    BTN_START -----| GPIO 32          |
    BTN_STOP  -----| GPIO 33          |
    BTN_MENU  -----| GPIO 25          |
                   |                 |
    BUZZER    -----| GPIO 26          |
    LED_STATUS-----| GPIO 2 (interno) |
                   +-----------------+
```

---

## Conexion Pantalla TFT 2.8" ILI9341

| Pin TFT | Pin ESP32 | Descripcion |
|---------|-----------|-------------|
| VCC | 3.3V | Alimentacion (NO usar 5V) |
| GND | GND | Tierra |
| CS | GPIO 5 | Chip Select |
| RESET | GPIO 4 | Reset |
| DC/RS | GPIO 2 | Data/Command |
| SDI/MOSI | GPIO 23 | SPI Data In |
| SCK | GPIO 18 | SPI Clock |
| LED | 3.3V o GPIO 27 | Retroiluminacion |
| SDO/MISO | GPIO 19 | SPI Data Out (opcional) |

### Notas sobre la pantalla:
- Usar **3.3V** para VCC, NO 5V
- Si la pantalla tiene pin T_CS, T_IRQ (touch), se pueden dejar sin conectar si no se usa touch
- Para mejor brillo, conectar LED a 3.3V directamente

---

## Conexion Modulo HC-12

| Pin HC-12 | Pin ESP32 | Descripcion |
|-----------|-----------|-------------|
| VCC | 3.3V o 5V | Alimentacion (3.3-5.5V) |
| GND | GND | Tierra |
| TXD | GPIO 16 (RX2) | HC-12 TX -> ESP32 RX |
| RXD | GPIO 17 (TX2) | HC-12 RX <- ESP32 TX |
| SET | GPIO 4 | Modo configuracion (HIGH=normal) |

### Notas sobre HC-12:
- Velocidad por defecto: 9600 baud
- Distancia maxima: ~1000m en campo abierto
- Debe coincidir canal y baudrate con el HC-12 del Arduino receptor

---

## Conexion Botones

```
         3.3V
          |
         [R] 10K (pull-up interno del ESP32)
          |
    GPIO--+--[BTN]--GND
```

| Boton | Pin ESP32 | Funcion |
|-------|-----------|---------|
| START | GPIO 32 | Iniciar prueba |
| STOP | GPIO 33 | Detener prueba |
| MENU | GPIO 25 | Cambiar pantalla/Info |

### Notas sobre botones:
- Se usa `INPUT_PULLUP` en el codigo
- Activos en LOW (presionado = GND)

---

## Conexion Buzzer

```
    GPIO 26 ---[R 100Ω]---[BUZZER+]
                              |
    GND ----------------------+
```

| Pin Buzzer | Conexion |
|------------|----------|
| + | GPIO 26 (con resistencia 100Ω) |
| - | GND |

---

## Sistema de Alimentacion

### Opcion 1: USB (desarrollo)
- Conectar ESP32 por USB
- La pantalla se alimenta de 3.3V del ESP32

### Opcion 2: Bateria LiPo (portatil)

```
    [Bateria LiPo 3.7V]
           |
    [TP4056 con proteccion]
           |
    [Switch ON/OFF]
           |
    [AMS1117-3.3V]-----> ESP32 3.3V, TFT VCC
           |
          GND
```

### Componentes alimentacion:
- Bateria: LiPo 3.7V 2000mAh o similar
- Cargador: TP4056 con DW01 (proteccion)
- Regulador: AMS1117-3.3V (o usar el del ESP32)

---

## Esquema Completo

```
                                    +------------------+
                                    |    BATERIA       |
                                    |   LiPo 3.7V      |
                                    +--------+---------+
                                             |
                                    +--------v---------+
                                    |     TP4056       |
                                    |   (Cargador)     |
                                    +--------+---------+
                                             |
                                    +--------v---------+
                                    |   AMS1117-3.3V   |
                                    +--------+---------+
                                             |
           +-----------------------------+---+---+-----------------------------+
           |                             |       |                             |
    +------v------+              +-------v-------+                     +-------v-------+
    |   ESP32     |              |  TFT 2.8"     |                     |    HC-12      |
    |  DevKit V1  |              |   ILI9341     |                     |   433MHz      |
    |             |              |               |                     |               |
    | GPIO5  -----+--CS          |               |                     |               |
    | GPIO2  -----+--DC          |               |     GPIO17 -------- RXD            |
    | GPIO4  -----+--RST         |               |     GPIO16 -------- TXD            |
    | GPIO23 -----+--MOSI        |               |                     |               |
    | GPIO18 -----+--SCK         |               |                     +---------------+
    |             |              +---------------+
    | GPIO32 <----+-- [BTN START]
    | GPIO33 <----+-- [BTN STOP]
    | GPIO25 <----+-- [BTN MENU]
    | GPIO26 -----+-- [BUZZER]
    +-------------+
```

---

## Configuracion HC-12

Para configurar el HC-12 en modo AT (si es necesario cambiar canal/baudrate):

1. Conectar pin SET a GND
2. Enviar comandos AT:
   - `AT` - Verificar conexion (responde "OK")
   - `AT+B9600` - Configurar 9600 baud
   - `AT+C001` - Canal 001 (433.4 MHz)
   - `AT+FU3` - Modo FU3 (balance velocidad/distancia)
3. Desconectar SET de GND (volver a modo normal)

### Canales HC-12:
- Canal 001: 433.4 MHz
- Canal 100: 473.0 MHz
- **Usar el mismo canal en ambos HC-12**

---

## Verificacion de Conexiones

### Test de pantalla:
1. Subir codigo y verificar que muestra interfaz
2. Si pantalla en blanco: verificar VCC, GND, CS, DC, RST

### Test de HC-12:
1. Abrir monitor serial a 115200
2. Ver mensajes "TX: PING" cada 3 segundos
3. Si hay conexion con Arduino, ver "RX: PONG"

### Test de botones:
1. Presionar cada boton
2. Verificar beep del buzzer
3. Ver cambios en pantalla

---

## Problemas Comunes

| Problema | Solucion |
|----------|----------|
| Pantalla en blanco | Verificar VCC=3.3V, conexiones SPI |
| Pantalla con ruido | Verificar conexion GND comun |
| No conecta HC-12 | Verificar mismo canal y baudrate |
| Botones no responden | Verificar pull-up, debounce |
| ESP32 se reinicia | Fuente de alimentacion insuficiente |

---

## Consumo de Energia

| Componente | Consumo Tipico |
|------------|----------------|
| ESP32 (activo) | ~80mA |
| TFT 2.8" | ~50mA |
| HC-12 (TX) | ~100mA |
| HC-12 (RX) | ~20mA |
| **Total maximo** | **~250mA** |

Con bateria 2000mAh: ~8 horas de uso continuo

---

## Archivos del Proyecto

```
ESP32_HMI_Portatil/
├── src/
│   └── main.cpp          # Codigo principal
├── include/
│   └── User_Setup.h      # Configuracion TFT_eSPI
├── platformio.ini        # Configuracion PlatformIO
└── CONEXIONES.md         # Este archivo
```
