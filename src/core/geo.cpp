// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/geo.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ft8 {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kEarthKm = 6371.0;
double rad(double d) { return d * kPi / 180.0; }
double deg(double r) { return r * 180.0 / kPi; }
} // namespace

std::optional<LatLon> gridToLatLon(const std::string& g)
{
    if (g.size() != 4 && g.size() != 6)
        return std::nullopt;
    const int a = std::toupper(static_cast<unsigned char>(g[0])) - 'A';
    const int b = std::toupper(static_cast<unsigned char>(g[1])) - 'A';
    const int c = g[2] - '0', d = g[3] - '0';
    if (a < 0 || a > 17 || b < 0 || b > 17 || c < 0 || c > 9 || d < 0 || d > 9)
        return std::nullopt;
    double lon = -180.0 + a * 20.0 + c * 2.0;
    double lat = -90.0 + b * 10.0 + d * 1.0;
    if (g.size() == 6) {
        const int e = std::tolower(static_cast<unsigned char>(g[4])) - 'a';
        const int f = std::tolower(static_cast<unsigned char>(g[5])) - 'a';
        if (e < 0 || e > 23 || f < 0 || f > 23)
            return std::nullopt;
        lon += e * (2.0 / 24) + 1.0 / 24;
        lat += f * (1.0 / 24) + 0.5 / 24;
    } else {
        lon += 1.0;
        lat += 0.5;
    }
    return LatLon{lat, lon};
}

std::string latLonToGrid(const LatLon& p, int chars)
{
    double lon = std::fmod(p.lon + 180.0, 360.0);
    if (lon < 0)
        lon += 360.0;
    double lat = std::clamp(p.lat + 90.0, 0.0, 179.9999);
    std::string g;
    g += static_cast<char>('A' + static_cast<int>(lon / 20));
    g += static_cast<char>('A' + static_cast<int>(lat / 10));
    g += static_cast<char>('0' + static_cast<int>(std::fmod(lon, 20) / 2));
    g += static_cast<char>('0' + static_cast<int>(std::fmod(lat, 10)));
    if (chars >= 6) {
        g += static_cast<char>('a' + static_cast<int>(std::fmod(lon, 2) * 12));
        g += static_cast<char>('a' + static_cast<int>(std::fmod(lat, 1) * 24));
    }
    return g;
}

static double centralAngle(const LatLon& a, const LatLon& b)
{
    const double p1 = rad(a.lat), p2 = rad(b.lat), dl = rad(b.lon - a.lon);
    const double h = std::sin((p2 - p1) / 2) * std::sin((p2 - p1) / 2) +
                     std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
    return 2 * std::atan2(std::sqrt(h), std::sqrt(std::max(0.0, 1 - h)));
}

double distanceKm(const LatLon& a, const LatLon& b) { return kEarthKm * centralAngle(a, b); }

double bearingDeg(const LatLon& from, const LatLon& to)
{
    const double p1 = rad(from.lat), p2 = rad(to.lat), dl = rad(to.lon - from.lon);
    const double y = std::sin(dl) * std::cos(p2);
    const double x = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
    const double b = deg(std::atan2(y, x));
    return b < 0 ? b + 360.0 : b;
}

std::vector<LatLon> greatCircle(const LatLon& a, const LatLon& b, int n)
{
    std::vector<LatLon> out;
    const double d = centralAngle(a, b);
    const double p1 = rad(a.lat), l1 = rad(a.lon), p2 = rad(b.lat), l2 = rad(b.lon);
    for (int i = 0; i < n; ++i) {
        const double f = n > 1 ? double(i) / (n - 1) : 0.0;
        if (d < 1e-9) {
            out.push_back(a);
            continue;
        }
        const double A = std::sin((1 - f) * d) / std::sin(d), B = std::sin(f * d) / std::sin(d);
        const double x = A * std::cos(p1) * std::cos(l1) + B * std::cos(p2) * std::cos(l2);
        const double y = A * std::cos(p1) * std::sin(l1) + B * std::cos(p2) * std::sin(l2);
        const double z = A * std::sin(p1) + B * std::sin(p2);
        out.push_back({deg(std::atan2(z, std::sqrt(x * x + y * y))), deg(std::atan2(y, x))});
    }
    return out;
}

XY azimuthalProject(const LatLon& c, const LatLon& p)
{
    const double r = centralAngle(c, p);
    const double az = rad(bearingDeg(c, p));
    return {r * std::sin(az), r * std::cos(az)};
}

std::optional<LatLon> azimuthalUnproject(const LatLon& c, const XY& q)
{
    const double r = std::hypot(q.x, q.y);
    if (r > kPi)
        return std::nullopt;
    if (r < 1e-12)
        return c;
    const double az = std::atan2(q.x, q.y);
    const double p1 = rad(c.lat), l1 = rad(c.lon);
    const double p2 = std::asin(std::sin(p1) * std::cos(r) + std::cos(p1) * std::sin(r) * std::cos(az));
    const double l2 = l1 + std::atan2(std::sin(az) * std::sin(r) * std::cos(p1), std::cos(r) - std::sin(p1) * std::sin(p2));
    double lon = deg(l2);
    lon = std::fmod(lon + 540.0, 360.0) - 180.0;
    return LatLon{deg(p2), lon};
}

LatLon subsolarPoint(double t)
{
    // Low-precision solar position (good to ~0.1 degree, plenty for a map).
    const double d = t / 86400.0 + 2440587.5 - 2451545.0;   // days since J2000
    const double g = rad(std::fmod(357.529 + 0.98560028 * d, 360.0));
    const double q = std::fmod(280.459 + 0.98564736 * d, 360.0);
    const double L = rad(q + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g));
    const double e = rad(23.439 - 0.00000036 * d);
    const double decl = std::asin(std::sin(e) * std::sin(L));
    const double ra = std::atan2(std::cos(e) * std::sin(L), std::cos(L));
    const double gmst = std::fmod(280.46061837 + 360.98564736629 * d, 360.0);
    double lon = deg(ra) - gmst;
    lon = std::fmod(lon + 540.0, 360.0) - 180.0;
    return {deg(decl), lon};
}

double sunElevationDeg(const LatLon& sun, const LatLon& p) { return 90.0 - deg(centralAngle(sun, p)); }

} // namespace ft8
