#!/usr/bin/env python3
"""Make the outlines of the single regions (src/MiniOblastShapes.h).

The alert map screen can show one region enlarged and can mark the regions
with small signs of the threats. This script makes the tables for that
from the same picture as the map, assets/alert_map/regions.png:

* the outline of every region as a list of corner points;
* the place of the signs of every region on the map of Ukraine;
* where every region is in the picture, and where the picture is on the
  Earth, so that a target can be shown at its place in the region.

Run it again only when the picture or the size of the map changes, after
tools/make_alert_map.py:

    python3 tools/make_oblast_shapes.py
    python3 tools/make_oblast_shapes.py --tolerance 1.4
    python3 tools/make_oblast_shapes.py --help

Needs: Python 3.8+, Pillow and loguru (pip install Pillow loguru).
"""

import argparse
import math
import sys
from pathlib import Path

from loguru import logger
from PIL import Image

from make_alert_map import AREAS, PICTURE, ROOT, number_lines, shrink

HEADER = ROOT / "src" / "MiniOblastShapes.h"
MAP_WIDTH = 232      # width of the map of Ukraine, as in make_alert_map.py
SMALLEST_RING = 20   # smaller islands and holes (in points) are left out
SIGNS = (21, 11)     # width and height of two signs side by side
NOTES = (62, 112)    # the notes of the screen: left of x, below y
# Borders of the picture in degrees: the outermost points of Ukraine. The
# picture has the same number of points for a degree everywhere.
WEST, EAST = 22.137, 40.228
SOUTH, NORTH = 44.386, 52.379
DEEP = 6             # farther than this from the border counts the same

TEMPLATE = """\
#pragma once
// The outlines of the single regions for the alert map screen, and the
// places of the threat signs on the map of Ukraine. Made by
// tools/make_oblast_shapes.py: do not edit by hand.
//
// Shapes: COD-AB Ukraine v05 (ADM1), SSPE Kartographia and OCHA Ukraine,
// https://data.humdata.org/dataset/cod-ab-ukr, licence CC BY 3.0 IGO.
// Changed: drawn as points, simplified to straight lines, small islands
// left out; Sevastopol is one area with Crimea (docs/ALERT_MAP.md).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

namespace uspmini {{
// One region after another, in the order of mapArea(): width, height, number
// of rings, then for every ring the number of its corners and x, y of each.
// A second ring is an island or a hole.
constexpr uint8_t kOblastShapes[] USP_FLASH = {{
{shapes}
}};
// Where each region begins in kOblastShapes.
constexpr uint16_t kOblastStart[] USP_FLASH = {{
{starts}
}};
// Where each region is in the picture: left, top, width, height.
constexpr uint16_t kOblastFrames[] USP_FLASH = {{
{frames}
}};
// The top left corner of the picture in degrees, and its points in a degree.
constexpr float kPictureWest = {west}f, kPictureNorth = {north}f;
constexpr float kPicturePerLon = {per_lon:.3f}f, kPicturePerLat = {per_lat:.3f}f;
// Middle of the signs of each region on the map of Ukraine: x, y.
constexpr uint8_t kSignPlaces[] USP_FLASH = {{
{places}
}};
}}  // namespace uspmini
"""


def border_steps(rows, area):
    """The border of an area as steps from one point corner to the next.

    Returns a dictionary: a corner and the corners that follow it. The
    area is always on the right side of a step.
    """
    height, width = len(rows), len(rows[0])

    def inside(x, y):
        return 0 <= x < width and 0 <= y < height and rows[y][x] == area

    steps = {}
    for y in range(height):
        for x in range(width):
            if rows[y][x] != area:
                continue
            sides = (((x, y), (x + 1, y), inside(x, y - 1)),
                     ((x + 1, y), (x + 1, y + 1), inside(x + 1, y)),
                     ((x + 1, y + 1), (x, y + 1), inside(x, y + 1)),
                     ((x, y + 1), (x, y), inside(x - 1, y)))
            for start, end, hidden in sides:
                if not hidden:
                    steps.setdefault(start, []).append(end)
    return steps


def rings_of(rows, area):
    """The closed lines around an area, without the very small ones."""
    steps, rings = border_steps(rows, area), []
    while steps:
        first = corner = next(iter(steps))
        ring = []
        while not ring or corner != first:
            ring.append(corner)
            following = steps[corner].pop()
            if not steps[corner]:
                del steps[corner]
            corner = following
        if abs(ring_size(ring)) >= SMALLEST_RING:
            rings.append(ring)
    return rings


def ring_size(ring):
    """The area inside a closed line, in points (with a sign)."""
    return sum(ring[i - 1][0] * ring[i][1] - ring[i][0] * ring[i - 1][1]
               for i in range(len(ring))) / 2


def distance(point, start, end):
    """How far a point is from the straight line between two others."""
    length = math.dist(start, end)
    if not length:
        return math.dist(point, start)
    return abs((end[0] - start[0]) * (start[1] - point[1])
               - (start[0] - point[0]) * (end[1] - start[1])) / length


def simplify(ring, tolerance):
    """Leave out corners that move the line by less than `tolerance`."""
    points = ring + ring[:1]
    keep, parts = {0}, [(0, len(points) - 1)]
    while parts:
        start, end = parts.pop()
        if end - start < 2:
            continue
        far = max(range(start + 1, end),
                  key=lambda i: distance(points[i], points[start], points[end]))
        if distance(points[far], points[start], points[end]) > tolerance:
            keep.add(far)
            parts += [(start, far), (far, end)]
    return [points[i] for i in sorted(keep)]


def frame_of(rings):
    """Left, top, width and height of the frame around a region."""
    left = min(x for ring in rings for x, _ in ring)
    top = min(y for ring in rings for _, y in ring)
    return (left, top, max(x for ring in rings for x, _ in ring) - left,
            max(y for ring in rings for _, y in ring) - top)


def pack_outline(rings):
    """The bytes of one region (the format is in TEMPLATE)."""
    left, top, width, height = frame_of(rings)
    packed = [width, height, len(rings)]
    for ring in rings:
        packed.append(len(ring))
        packed += [value for x, y in ring for value in (x - left, y - top)]
    if max(packed) > 255:
        raise ValueError("an outline does not fit in bytes")
    return packed


def depths(rows):
    """How deep every point is inside its area, from 1 to DEEP."""
    height, width = len(rows), len(rows[0])
    depth = [[1] * width for _ in rows]
    for level in range(1, DEEP):
        before = [line[:] for line in depth]
        for y in range(1, height - 1):
            for x in range(1, width - 1):
                near = ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1))
                if all(rows[b][a] == rows[y][x] and before[b][a] >= level
                       for a, b in near):
                    depth[y][x] = level + 1
    return depth


def free_corners(rows, taken):
    """Top left corners where the signs hide no other signs or notes."""
    wide, high = SIGNS
    for y in range(len(rows) - high + 1):
        for x in range(len(rows[0]) - wide + 1):
            if x < NOTES[0] and y + high > NOTES[1]:
                continue
            if all(abs(x - a) > wide or abs(y - b) > high for a, b in taken):
                yield x, y


def sign_places(rows):
    """The middle of the signs of every area, the smallest areas first."""
    depth, (wide, high) = depths(rows), SIGNS
    size = {area: sum(row.count(area) for row in rows)
            for area in range(1, AREAS + 1)}
    corners = {}
    for area in sorted(size, key=size.get):
        value = [[deep if own == area else 0 for own, deep in zip(*lines)]
                 for lines in zip(rows, depth)]

        def worth(corner):
            x, y = corner
            return sum(sum(line[x:x + wide]) for line in value[y:y + high])

        corners[area] = max(free_corners(rows, corners.values()), key=worth)
    return [value for area in range(1, AREAS + 1)
            for value in (corners[area][0] + wide // 2,
                          corners[area][1] + high // 2)]


def parse_args():
    """The options of the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--picture", type=Path, default=PICTURE,
                        help="picture of the regions (default: %(default)s)")
    parser.add_argument("--tolerance", type=float, default=1.4,
                        help="how far a simplified line may be from the "
                             "border, in points (default: %(default)s)")
    parser.add_argument("--out", type=Path, default=HEADER,
                        help="header to write (default: %(default)s)")
    return parser.parse_args()


def main():
    """Read the picture and write the header. Returns the exit code."""
    args = parse_args()
    with Image.open(args.picture) as picture:
        if picture.mode != "P" or picture.getextrema() != (0, AREAS):
            logger.error("{} is not a picture of {} areas with a palette",
                         args.picture, AREAS)
            return 1
        small = shrink(picture, MAP_WIDTH)
        (width, height), points = picture.size, picture.tobytes()
    rows = [points[i:i + width] for i in range(0, len(points), width)]
    shapes, starts, frames = [], [], []
    for area in range(1, AREAS + 1):
        starts.append(len(shapes))
        # The small city of Kyiv is enlarged more, so its line is finer.
        tolerance = args.tolerance / 2 if area == AREAS else args.tolerance
        rings = [simplify(ring, tolerance) for ring in rings_of(rows, area)]
        shapes += pack_outline(rings)
        frames += frame_of(rings)
    args.out.write_text(TEMPLATE.format(
        shapes=number_lines(shapes), starts=number_lines(starts),
        frames=number_lines(frames), places=number_lines(sign_places(small)),
        west=WEST, north=NORTH, per_lon=width / (EAST - WEST),
        per_lat=height / (NORTH - SOUTH)), encoding="utf-8")
    logger.info("{}: {} bytes of outlines", args.out, len(shapes))
    return 0


if __name__ == "__main__":
    sys.exit(main())
