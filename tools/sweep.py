"""Prints a script for run_test.ps1: the gun sweeps over the picture and fires all the time.  sweep.py <seconds>"""
import math
import sys

t, out = 0.3, []
while t < float(sys.argv[1]):
    yaw, pitch = 24 * math.sin(t * 2.3), 5 * math.sin(t * 5.1) - 3
    out.append(f"{t:.2f}:R 0.16 -0.18 -0.42 {pitch:.1f} {yaw:.1f} 0")
    t += 0.2
print(";".join(["0.02:none"] + out))
