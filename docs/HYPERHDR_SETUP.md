# Configuración de HyperHDR como emisor (PC → ESP32 por DDP/UDP)

HyperHDR (https://github.com/awawa-dev/HyperHDR) captura la pantalla, calcula
el color promedio de cada zona del borde y lo envía a la ESP32 con su driver de
red **`ddp`** (Distributed Display Protocol, UDP puerto 4048). Reemplaza al
script de Python con `mss` planteado en la propuesta.

## 1. Instalación
- Descargar el instalador de *Releases* del repositorio (Windows `.exe`,
  Linux `.deb`/`.rpm`/AppImage/Flatpak, macOS `.dmg`) e instalar.
- Abrir la interfaz web: <http://localhost:8090>.

## 2. Dispositivo LED (driver DDP)
*LED Hardware → LED Controller*
| Campo | Valor |
|---|---|
| Controller type | **ddp** (grupo *network*) |
| Target IP | **`ambilight.local`** (nombre mDNS de la ESP32). Si no resuelve, usar la IP que aparece en la telemetría serial (`IP=...`) |
| Port | **4048** (= `CONFIG_RT_DDP_PORT`) |
| RGBW / Infinite Color Engine RGBW | **desactivado** (la WS2812 es RGB) |
| Color order | `rgb` (el firmware ya convierte a GRB para la WS2812) |

Guardar.

## 3. Layout de LEDs
*LED Hardware → LED Layout*: distribuir los LEDs (arriba/abajo/izquierda/derecha,
punto de inicio y sentido) de forma que coincida con el montaje físico de la tira.
**No hay que recompilar el firmware:** la ESP32 detecta automáticamente cuántos
LEDs envía HyperHDR (hasta `CONFIG_RT_NUM_LEDS` = 300) y ajusta el largo de la
trama WS2812 a ese número.

## 4. Captura de pantalla
*Video capturing → System (screen) capture*: habilitar el grabber del sistema
(DirectX en Windows, X11/PipeWire en Linux, macOS screen capture).
Activar la instancia y el componente *LED device*.

## 5. Tasa de envío
*Image processing / Smoothing*: ajustar la frecuencia de actualización a
**~50 Hz** (igual al periodo de refresco de 20 ms del firmware). Se puede
probar 30–60 Hz para estudiar el comportamiento: la ESP32 siempre muestra el
**último** frame recibido (cola de tamaño 1 con `xQueueOverwrite`), por lo que
enviar más rápido no acumula retraso.

## 6. Comprobación
En el monitor serial (`idf.py monitor`) debe verse `modo=AMBILIGHT`,
`RX ~50 fps` y `perdidos` cercano a 0. Al cerrar HyperHDR (o desactivar el LED
device), después de 2 s el sistema pasa a `STANDBY` (watchdog con software timer).

## Formato DDP enviado por HyperHDR (referencia)
`sources/led-drivers/net/DriverNetDDP.cpp`:
```
byte 0   flags   0x40 (versión 1) | 0x01 PUSH en el último paquete del frame
byte 1   seq     1..15, una por frame (todos los paquetes del frame la comparten)
byte 2   tipo    0x0B = RGB 8 bits
byte 3   destino 0x01
byte 4-7 offset  (bytes, big-endian)
byte 8-9 len     (bytes, big-endian)
datos    R,G,B,R,G,B,...   (máx. 480 LEDs por paquete)
```
