"""Compare the analytic load model to the supplied vector PDF. Requires PyMuPDF."""
import math
import sys
from pathlib import Path

import pymupdf


def ac(hz):
    """Independent continuous-frequency check, before limiting and cabinet."""
    s = 2j * math.pi * hz
    w = 2 * math.pi * 98.825
    z = 7.44 + s * 266.94e-6 + 34.352 / (1 + 5.317 * (s / w + w / s))
    for r, pole in [(6.928, 958.58), (30.227, 18168.31)]:
        z += r * s / (s + 2 * math.pi * pole)
    k = 3900 / 680000
    y = 3900 / (54000 + s * 27000**2 * 2.2e-6)
    ref = k * (1 + .47 / 8.22) + .22 / 8.22
    x = s * 3900 * 2.2e-6
    ratio = x / (1+x) * ref * z / (k*(z+.69) + .22 + y*(z+.22))
    return abs(z), 20 * math.log10(abs(ratio))


def check(path):
    with pymupdf.open(path) as pdf:
        # Orange impedance trace, not the red sound-pressure trace.
        traces = [d for d in pdf[0].get_drawings() if len(d["items"]) == 200
                  and d["color"] and d["color"][1] > .5]
        if len(traces) != 1:
            raise ValueError("Expected the original speaker datasheet vector graph")
        points = [line[-1] for line in traces[0]["items"]]
    errors = []
    for point in points:
        hz = 20 * 10 ** (3 * (point.x - 35.768) / 169.344)
        ohms = 7 * (60/7) ** ((707.976 - point.y) / 93.744)
        errors.append(abs(20 * math.log10(ac(hz)[0] / ohms)))
    rms = math.sqrt(sum(e*e for e in errors) / len(errors))
    print(f"{len(errors)} samples, magnitude RMS error {rms:.3f} dB, max {max(errors):.3f} dB")
    for hz in [40,80,94,99,220,1000,4000,8000]:
        z, db = ac(hz)
        print(f"{hz:4} Hz  {z:6.3f} ohm  {db:+.3f} dB")
    if rms > .4:
        raise ValueError("Impedance fit outside expected range")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
