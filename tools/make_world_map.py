#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Convert Natural Earth GeoJSON (public domain, https://www.naturalearthdata.com)
# into the compact binary used by the map window:
#   "FT8M" magic, uint32 ring count, then per ring:
#   uint8 kind (0 = land polygon, 1 = border line), uint32 point count,
#   point count x (int16 lon*100, int16 lat*100), all little endian.
# Usage: make_world_map.py ne_50m_land.geojson ne_110m_admin_0_boundary_lines_land.geojson out.bin
import json
import struct
import sys


def rings(path):
    d = json.load(open(path))
    for ft in d["features"]:
        g = ft["geometry"]
        t, c = g["type"], g["coordinates"]
        if t == "Polygon":
            yield from c
        elif t == "MultiPolygon":
            for p in c:
                yield from p
        elif t == "LineString":
            yield c
        elif t == "MultiLineString":
            yield from c


def main():
    land, borders, out = sys.argv[1:4]
    items = [(0, r) for r in rings(land)] + [(1, r) for r in rings(borders)]
    with open(out, "wb") as f:
        f.write(b"FT8M")
        f.write(struct.pack("<I", len(items)))
        for kind, r in items:
            pts = []
            for lon, lat in r:
                p = (round(lon * 100), round(lat * 100))
                if not pts or pts[-1] != p:   # drop duplicates after quantising
                    pts.append(p)
            f.write(struct.pack("<BI", kind, len(pts)))
            for lon, lat in pts:
                f.write(struct.pack("<hh", lon, lat))


if __name__ == "__main__":
    main()
