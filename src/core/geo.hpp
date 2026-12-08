// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - geography for the map: Maidenhead locators, great circles,
// azimuthal equidistant projection and the day/night terminator.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace ft8 {

struct LatLon {
    double lat = 0;   // degrees, north positive
    double lon = 0;   // degrees, east positive
};

// Centre of a 4- or 6-character Maidenhead locator ("KN07", "JN97hm").
std::optional<LatLon> gridToLatLon(const std::string& grid);
// Locator of a point, 4 or 6 characters.
std::string latLonToGrid(const LatLon& p, int chars = 6);

double distanceKm(const LatLon& a, const LatLon& b);
double bearingDeg(const LatLon& from, const LatLon& to);   // 0 = north, clockwise

// Points along the great circle from a to b (inclusive), n >= 2.
std::vector<LatLon> greatCircle(const LatLon& a, const LatLon& b, int n);

// Azimuthal equidistant projection centred on 'centre'. Output is in radians
// of arc: the whole globe fits in a disc of radius pi. x east, y north.
struct XY {
    double x = 0, y = 0;
};
XY azimuthalProject(const LatLon& centre, const LatLon& p);
// Inverse; nullopt outside the disc of radius pi.
std::optional<LatLon> azimuthalUnproject(const LatLon& centre, const XY& q);

// Point on Earth where the Sun is overhead at the given Unix time (UTC).
LatLon subsolarPoint(double unixSeconds);
// Sun elevation in degrees at p (negative = night).
double sunElevationDeg(const LatLon& sun, const LatLon& p);

} // namespace ft8
