#!/usr/bin/env python3 -I
"""Eigene, einfache Zielflagge (Schachbrett an einer Stange, leicht wehend) als
Atlas für maneuver_render: 14 Bilder je 128x128 RGBA nebeneinander.
Nur für Stufe 0 am Mac; ersetzt luka-devs Flaggenbilder, die wir nicht nutzen.
Aufruf: make_flag.py <ziel.rgba>"""
import math
import sys

W = H = 128
N = 14
atlas = bytearray(W * N * H * 4)


def put(f, x, y, r, g, b, a=255):
    if 0 <= x < W and 0 <= y < H:
        i = (y * W * N + f * W + x) * 4
        atlas[i:i + 4] = bytes((r, g, b, a))


for f in range(N):
    ph = 2 * math.pi * f / N
    # Stange
    for y in range(18, 124):
        for x in range(30, 35):
            put(f, x, y, 205, 210, 215)
    # Fahne: 70 x 46, Schachbrett 7 x 4 (+ Welle)
    for u in range(70):
        wave = 4.0 * math.sin(ph + u / 11.0) * (u / 70.0)
        for v in range(46):
            x = 35 + u
            y = int(round(20 + v + wave))
            cell = (u // 10 + v // 12) % 2
            shade = 0.82 + 0.18 * math.cos(ph + u / 11.0)
            c = 250 if cell == 0 else 25
            c = int(c * shade) if cell == 0 else c
            put(f, x, y, c, c, c)

open(sys.argv[1], "wb").write(atlas)
print(len(atlas), "Bytes")
