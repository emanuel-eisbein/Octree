#!/usr/bin/env python3
"""Erzeugt die Standard-Atomkonfiguration im Snapshot-Format.

Die Positionen sind gleichverteilt in einem Wuerfel. Die Kantenlaenge ist so
gewaehlt, dass das Volumen pro Atom gerade (mittlerer Abstand)^3 ist:

    L = cbrt(nAtoms) * meanSpacing

Damit ist der mittlere Abstand (Volumen pro Atom)^(1/3) = meanSpacing.
Die Geschwindigkeiten sind 0.
"""

import argparse
import random


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", help="Zielpfad der xyz-Datei")
    parser.add_argument("--count", type=int, default=100096)
    parser.add_argument("--spacing", type=float, default=100.0)
    parser.add_argument("--seed", type=int, default=1)
    args = parser.parse_args()

    if args.count <= 0:
        raise SystemExit("count must be positive")

    box = args.count ** (1.0 / 3.0) * args.spacing
    half = 0.5 * box
    rng = random.Random(args.seed)

    with open(args.output, "w", encoding="ascii", newline="\n") as out:
        out.write(f"{args.count}\n")
        out.write(f"Box: {box:.9e} {box:.9e} {box:.9e}\n")

        for _ in range(args.count):
            x = rng.uniform(-half, half)
            y = rng.uniform(-half, half)
            z = rng.uniform(-half, half)

            out.write(
                f"Xx  {x:.9e} {y:.9e} {z:.9e} "
                f"{0.0:.9e} {0.0:.9e} {0.0:.9e}\n"
            )


if __name__ == "__main__":
    main()
