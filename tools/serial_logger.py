#!/usr/bin/env python3
"""
Guarda lo que imprime la ESP32 por el puerto serial.

Crea dos archivos en logs/:
  - <fecha>.log : todo el texto tal cual, con la hora del PC al inicio de cada linea
  - <fecha>.csv : una fila por segundo con los datos de la telemetria
                  (Hz, periodo, jitter, C_max, WCET, misses, fps, perdidos, latencia...)

Uso:
  python3 tools/serial_logger.py                 # busca el puerto solo
  python3 tools/serial_logger.py --port COM5     # Windows
  python3 tools/serial_logger.py --port /dev/ttyUSB0 --duracion 60

Se detiene con Ctrl+C y al final muestra un resumen.
Requiere pyserial:  pip install pyserial
"""
import argparse
import csv
import re
import sys
import time
from datetime import datetime
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("Falta pyserial. Instalalo con:  pip install pyserial")

ANSI = re.compile(r"\x1b\[[0-9;]*m")

# [t=   12.1s] IP=... modo=AMBILIGHT | LED 50.0 Hz  T[min/avg/max]=a/b/c us  jitter[avg/max]=d/e us  C_max=f us  WCET=g us  misses=h
RE_LED = re.compile(
    r"\[t=\s*([\d.]+)s\].*?modo=(\w+).*?LED ([\d.]+) Hz\s+T\[min/avg/max\]=(-?\d+)/(-?\d+)/(-?\d+) us"
    r"\s+jitter\[avg/max\]=(-?\d+)/(-?\d+) us\s+C_max=(-?\d+) us\s+WCET=(-?\d+) us\s+misses=(\d+)"
)
# RX 50.0 fps  50 pkt/s | total frames=N perdidos=M (x%) invalidos=K | latencia rx->LED=L us | boton: n=B ult=U us max=X us
RE_RX = re.compile(
    r"RX ([\d.]+) fps\s+(\d+) pkt/s \| total frames=(\d+) perdidos=(\d+) \(([\d.]+)%\) invalidos=(\d+)"
    r" \| latencia rx->LED=(-?\d+) us \| boton: n=(\d+) ult=(-?\d+) us max=(-?\d+) us"
)

COLUMNAS = ["hora_pc", "t_esp_s", "modo", "led_hz", "T_min_us", "T_avg_us", "T_max_us",
            "jitter_avg_us", "jitter_max_us", "C_max_us", "WCET_us", "misses",
            "rx_fps", "rx_pkt_s", "frames_total", "frames_perdidos", "perdida_pct",
            "pkt_invalidos", "latencia_rx_led_us", "boton_n", "boton_ult_us", "boton_max_us"]


def buscar_puerto():
    """Devuelve el primer puerto que parezca una ESP32 (CH340, CP210x, FTDI o USB nativo)."""
    conocidos = {0x1A86, 0x10C4, 0x0403, 0x303A}
    puertos = list(list_ports.comports())
    for p in puertos:
        if p.vid in conocidos:
            return p.device
    if len(puertos) == 1:
        return puertos[0].device
    return None


def main():
    ap = argparse.ArgumentParser(description="Guarda los logs seriales de la ESP32")
    ap.add_argument("--port", help="puerto serial (ej. COM5 o /dev/ttyUSB0). Si no se da, se busca solo")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--out", default="logs", help="carpeta donde guardar (por defecto logs/)")
    ap.add_argument("--duracion", type=float, default=0, help="segundos a grabar (0 = hasta Ctrl+C)")
    ap.add_argument("--reset", action="store_true", help="reinicia la ESP32 al empezar (para ver el arranque)")
    args = ap.parse_args()

    puerto = args.port or buscar_puerto()
    if not puerto:
        print("No encontre la ESP32. Puertos disponibles:")
        for p in list_ports.comports():
            if p.description and p.description != "n/a":
                print(f"  {p.device}  {p.description}")
        sys.exit("Usa --port para indicar cual es.")

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    nombre = datetime.now().strftime("%Y-%m-%d_%H-%M-%S")
    ruta_log = out / f"{nombre}.log"
    ruta_csv = out / f"{nombre}.csv"

    ser = serial.Serial()
    ser.port = puerto
    ser.baudrate = args.baud
    ser.timeout = 0.5
    ser.dtr = False      # abrir el puerto sin reiniciar la placa
    ser.rts = False
    ser.open()
    if args.reset:
        ser.rts = True
        time.sleep(0.1)
        ser.rts = False

    print(f"Leyendo {puerto} a {args.baud} baudios. Guardando en {ruta_log} y {ruta_csv}")
    print("Ctrl+C para terminar.\n")

    filas = []
    pendiente = None   # fila de la linea LED esperando su linea RX
    inicio = time.time()

    with open(ruta_log, "w", encoding="utf-8") as flog, open(ruta_csv, "w", newline="", encoding="utf-8") as fcsv:
        w = csv.writer(fcsv)
        w.writerow(COLUMNAS)
        try:
            while True:
                if args.duracion and time.time() - inicio >= args.duracion:
                    break
                crudo = ser.readline()
                if not crudo:
                    continue
                linea = ANSI.sub("", crudo.decode("utf-8", errors="replace")).rstrip("\r\n")
                hora = datetime.now().strftime("%H:%M:%S.%f")[:-3]
                print(linea)
                flog.write(f"{hora}  {linea}\n")
                flog.flush()

                m = RE_LED.search(linea)
                if m:
                    pendiente = [hora, *m.groups()]
                    continue
                m = RE_RX.search(linea)
                if m and pendiente:
                    fila = pendiente + list(m.groups())
                    w.writerow(fila)
                    fcsv.flush()
                    filas.append(fila)
                    pendiente = None
        except KeyboardInterrupt:
            pass
        except serial.SerialException as e:
            print(f"\nSe perdio la conexion con el puerto: {e}")
        finally:
            ser.close()

    resumen(filas, ruta_log, ruta_csv)


def resumen(filas, ruta_log, ruta_csv):
    print("\n----- Resumen -----")
    if not filas:
        print("No llego ninguna linea de telemetria.")
    else:
        col = {c: i for i, c in enumerate(COLUMNAS)}
        num = lambda c: [float(f[col[c]]) for f in filas]
        hz = num("led_hz")
        print(f"Muestras (1 por segundo): {len(filas)}")
        print(f"Frecuencia LED promedio:  {sum(hz) / len(hz):.2f} Hz")
        print(f"Periodo min / max:        {min(num('T_min_us')):.0f} / {max(num('T_max_us')):.0f} us")
        print(f"Jitter maximo:            {max(num('jitter_max_us')):.0f} us")
        print(f"WCET:                     {max(num('WCET_us')):.0f} us")
        print(f"Deadline misses:          {int(max(num('misses')))}")
        print(f"RX fps promedio:          {sum(num('rx_fps')) / len(filas):.1f}")
        print(f"Frames perdidos:          {int(max(num('frames_perdidos')))}")
        lat = [x for x in num("latencia_rx_led_us") if x > 0]
        if lat:
            print(f"Latencia rx->LED prom:    {sum(lat) / len(lat):.0f} us")
        btn = num("boton_max_us")
        if max(btn) > 0:
            print(f"Boton, respuesta max:     {max(btn):.0f} us")
    print(f"\nLog: {ruta_log}\nCSV: {ruta_csv}")


if __name__ == "__main__":
    main()
