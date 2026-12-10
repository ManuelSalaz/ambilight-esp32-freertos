# Ambilight con ESP32 y FreeRTOS

Proyecto final de Sistemas de Tiempo Real (2026-2).
Manuel Salazar y Mauricio Aguas.

La idea es tener luces detrás del monitor que copien los colores de los bordes
de la pantalla. En el PC corre HyperHDR, que captura la pantalla y manda los
colores por wifi a una ESP32. La ESP32 recibe esos datos y actualiza una tira
WS2812 cada 20 ms.

El firmware está hecho con ESP-IDF (FreeRTOS) y tiene 4 tareas:

- `udp_rx` (core 0): recibe los paquetes DDP que manda HyperHDR.
- `led_refresh` (core 1): cada 20 ms toma el último frame y lo pinta en la tira.
- `alert` (core 1): se activa con el botón BOOT, pone la tira en rojo.
- `telemetry` (core 1): cada segundo imprime por serial frecuencia, jitter, WCET y deadlines perdidos.

Si pasan 2 s sin datos la tira queda en azul "respirando" hasta que vuelva a
llegar algo.

## Materiales

- ESP32 (DevKit)
- Tira WS2812 (hasta 300 LEDs)
- Fuente de 5 V para la tira
- Resistencia de ~330 Ω en la línea de datos

Conexión: datos de la tira al GPIO 21, GND de la fuente unido al GND de la ESP32.

## Compilar y flashear

Se necesita ESP-IDF v6.0 (lo instalamos con el EIM de Espressif).

```
cd firmware
idf.py set-target esp32
idf.py menuconfig
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

En `menuconfig`, en el menú "RT Ambilight", se pone el nombre y la clave del wifi.
Ahí también se puede cambiar el pin, el brillo máximo y los tiempos.

Cuando conecta, por el monitor serial sale la IP. También responde como
`ambilight.local`.

## HyperHDR

1. Instalar HyperHDR desde https://awawa-dev.github.io/
2. En LED Hardware elegir el controlador `ddp`, poner `ambilight.local` (o la IP) y puerto 4048.
3. Poner el número de LEDs que tenga la tira y armar el layout. La ESP32 detecta sola cuántos LEDs le llegan, no hay que recompilar.
4. Activar la captura de pantalla.

Más detalle en [docs/HYPERHDR_SETUP.md](docs/HYPERHDR_SETUP.md).

## Probar sin HyperHDR

Hay un script que manda paquetes DDP igual que HyperHDR:

```
python3 tools/ddp_test_sender.py ambilight.local --leds 60 --fps 50
```

Tiene opciones para cambiar el patrón y simular pérdida de paquetes (`--help`).

## Guardar los logs

Para guardar lo que imprime la ESP32 por serial (sirve para las capturas y las gráficas):

```
python3 tools/serial_logger.py
```

Busca el puerto solo (en Windows se puede pasar `--port COM5`). Guarda en `logs/`
un `.log` con todo el texto y un `.csv` con una fila por segundo de telemetría.
Al cortar con Ctrl+C muestra un resumen: Hz, jitter máximo, WCET, misses y latencias.
Necesita `pip install pyserial`.

## Resultados

Con 60 LEDs medimos:

- refresco estable a 50 Hz, jitter de unos pocos µs
- tiempo de ejecución de la tarea de refresco ~2.2 ms (con 300 LEDs ~10 ms)
- 0 deadlines perdidos
- respuesta del botón ~2.2 ms
