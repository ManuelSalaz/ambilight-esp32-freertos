#!/usr/bin/env python3
"""
ddp_test_sender.py - Emisor DDP de prueba / estrés para el Ambilight ESP32.

Genera tramas con el MISMO formato que el driver "ddp" de HyperHDR
(sources/led-drivers/net/DriverNetDDP.cpp):
  - cabecera de 10 bytes: flags 0x40 (0x41 en el último paquete = PUSH),
    secuencia 1..15 (una por frame), tipo 0x0B (RGB), destino 0x01,
    offset (uint32 BE) y longitud (uint16 BE)
  - como máximo 480 LEDs (1440 bytes) por paquete UDP

Sirve para probar el firmware sin HyperHDR y para pruebas de carga:
variar FPS, número de LEDs y simular pérdida de frames.

Ejemplos:
  python3 ddp_test_sender.py 192.168.1.50                       # arcoíris 60 LEDs @ 50 fps
  python3 ddp_test_sender.py 192.168.1.50 --fps 120 --leds 300  # estrés
  python3 ddp_test_sender.py 192.168.1.50 --loss 10             # 10 % de frames perdidos
  python3 ddp_test_sender.py 192.168.1.50 --duration 5          # parar a los 5 s -> STANDBY
"""
import argparse
import colorsys
import random
import socket
import struct
import time

DDP_PORT = 4048
MAX_LEDS_PER_PACKET = 480
FLAG_VER1 = 0x40
FLAG_PUSH = 0x01
TYPE_RGB8 = 0x0B
DEST_DEFAULT = 0x01


def build_packets(rgb: bytes, seq: int):
    """Divide un frame RGB en paquetes DDP como lo hace HyperHDR."""
    packets = []
    max_bytes = MAX_LEDS_PER_PACKET * 3
    offset = 0
    while offset < len(rgb):
        chunk = rgb[offset:offset + max_bytes]
        last = offset + len(chunk) >= len(rgb)
        flags = FLAG_VER1 | (FLAG_PUSH if last else 0)
        hdr = struct.pack(">BBBBIH", flags, seq, TYPE_RGB8, DEST_DEFAULT, offset, len(chunk))
        packets.append(hdr + chunk)
        offset += len(chunk)
    return packets


def pattern_rainbow(n: int, t: float) -> bytes:
    out = bytearray()
    for i in range(n):
        r, g, b = colorsys.hsv_to_rgb((i / n + t * 0.2) % 1.0, 1.0, 1.0)
        out += bytes((int(r * 255), int(g * 255), int(b * 255)))
    return bytes(out)


def pattern_chase(n: int, t: float) -> bytes:
    pos = int(t * n) % n
    out = bytearray(n * 3)
    out[pos * 3:pos * 3 + 3] = b"\xff\xff\xff"
    return bytes(out)


def pattern_solid(n: int, t: float) -> bytes:
    # Alterna rojo/verde/azul cada segundo: fácil de ver latencia a simple vista
    c = [(255, 0, 0), (0, 255, 0), (0, 0, 255)][int(t) % 3]
    return bytes(c) * n


PATTERNS = {"rainbow": pattern_rainbow, "chase": pattern_chase, "solid": pattern_solid}


def main():
    ap = argparse.ArgumentParser(description="Emisor DDP de prueba (formato HyperHDR)")
    ap.add_argument("host", help="IP de la ESP32")
    ap.add_argument("--port", type=int, default=DDP_PORT)
    ap.add_argument("--leds", type=int, default=60)
    ap.add_argument("--fps", type=float, default=50.0)
    ap.add_argument("--pattern", choices=PATTERNS, default="rainbow")
    ap.add_argument("--loss", type=float, default=0.0, help="%% de frames a descartar (simula pérdida)")
    ap.add_argument("--duration", type=float, default=0.0, help="segundos (0 = infinito)")
    args = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    period = 1.0 / args.fps
    gen = PATTERNS[args.pattern]
    seq = 0
    sent = dropped = 0
    t0 = time.perf_counter()
    next_t = t0
    last_report = t0

    print(f"Enviando DDP a {args.host}:{args.port}  leds={args.leds}  fps={args.fps}  "
          f"patrón={args.pattern}  pérdida={args.loss}%  (Ctrl+C para salir)")
    try:
        while True:
            now = time.perf_counter()
            if args.duration and now - t0 >= args.duration:
                break
            seq = (seq % 15) + 1               # igual que HyperHDR: 1..15
            if random.random() * 100.0 < args.loss:
                dropped += 1                   # se "pierde": la secuencia avanza igual
            else:
                for pkt in build_packets(gen(args.leds, now - t0), seq):
                    sock.sendto(pkt, (args.host, args.port))
                sent += 1
            if now - last_report >= 1.0:
                print(f"  t={now - t0:6.1f}s  frames enviados={sent}  descartados={dropped}")
                last_report = now
            next_t += period
            delay = next_t - time.perf_counter()
            if delay > 0:
                time.sleep(delay)
            else:
                next_t = time.perf_counter()   # vamos atrasados: re-sincronizar
    except KeyboardInterrupt:
        pass
    print(f"Fin. frames enviados={sent} descartados={dropped}. "
          f"La ESP32 debe pasar a STANDBY tras el timeout.")


if __name__ == "__main__":
    main()
