// SPDX-License-Identifier: GPL-3.0-or-later
#include "MapWidget.h"

#include "Faceplate.h"
#include "Theme.h"

#include <QDateTime>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <QWheelEvent>

#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;

struct WorldData {
    std::vector<std::vector<ft8::LatLon>> land, borders;
};

// Natural Earth land and borders, see data/map/README.md.
const WorldData& world()
{
    static const WorldData w = [] {
        WorldData d;
        QFile f(":/map/world.bin");
        if (!f.open(QIODevice::ReadOnly))
            return d;
        const QByteArray b = f.readAll();
        if (b.size() < 8 || !b.startsWith("FT8M"))
            return d;
        const auto* p = reinterpret_cast<const uchar*>(b.constData());
        const auto* end = p + b.size();
        auto u32 = [](const uchar* q) { return quint32(q[0]) | quint32(q[1]) << 8 | quint32(q[2]) << 16 | quint32(q[3]) << 24; };
        auto i16 = [](const uchar* q) { return qint16(quint16(q[0]) | quint16(q[1]) << 8); };
        p += 4;
        const quint32 rings = u32(p);
        p += 4;
        for (quint32 r = 0; r < rings && p + 5 <= end; ++r) {
            const int kind = p[0];
            const quint32 n = u32(p + 1);
            p += 5;
            if (p + 4 * n > end)
                break;
            std::vector<ft8::LatLon> pts(n);
            for (quint32 i = 0; i < n; ++i, p += 4)
                pts[i] = {i16(p + 2) / 100.0, i16(p) / 100.0};
            (kind == 0 ? d.land : d.borders).push_back(std::move(pts));
        }
        return d;
    }();
    return w;
}

// The map uses the faceplate colours: an LCD-dark sea, graphite land and
// amber markings, so it looks like part of the radio's front panel.
const Theme& theme()
{
    static const Theme t = Theme::make();
    return t;
}

QColor withAlpha(QColor c, int a)
{
    c.setAlpha(a);
    return c;
}

// Same meaning as in the band activity list: green CQ, red "to me",
// amber (the accent) for the QSO partner, muted for the rest.
QColor colorCq() { return theme().ok; }
QColor colorToMe() { return theme().bad; }
QColor colorPartner() { return theme().accent; }
QColor colorOther() { return theme().muted; }

QColor stationColor(const MapStation& s)
{
    if (s.partner)
        return colorPartner();
    if (s.toMe)
        return colorToMe();
    if (s.cq)
        return colorCq();
    return colorOther();
}
} // namespace

MapWidget::MapWidget(QWidget* parent) : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(400, 300);
    rebuildPaths();
}

void MapWidget::setHome(const QString& grid)
{
    const auto p = ft8::gridToLatLon(grid.toStdString());
    if (grid == homeGrid_ && homeValid_ == p.has_value())
        return;
    homeGrid_ = grid;
    homeValid_ = p.has_value();
    if (p)
        home_ = *p;
    rebuildPaths();
    nightAt_ = 0;
    update();
}

void MapWidget::setStations(const QVector<MapStation>& s)
{
    stations_ = s;
    hover_ = -1;
    if (!fitted_ && !stations_.isEmpty() && width() > 0) {
        fitted_ = true;
        resetView();
    }
    update();
}

void MapWidget::setProjection(Projection p)
{
    if (p == proj_)
        return;
    proj_ = p;
    rebuildPaths();
    resetView();
}

void MapWidget::setWindowMinutes(int m)
{
    windowMin_ = m;
    update();
}

void MapWidget::setShowNight(bool on)
{
    night_ = on;
    update();
}

void MapWidget::setCqOnly(bool on)
{
    cqOnly_ = on;
    update();
}

void MapWidget::resetView()
{
    zoom_ = 1.0;
    pan_ = {};
    nightAt_ = 0;
    // Fit the visible stations and home, keeping some margin.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    int n = 0;
    auto add = [&](const ft8::XY& q) {
        x0 = std::min(x0, q.x);
        x1 = std::max(x1, q.x);
        y0 = std::min(y0, q.y);
        y1 = std::max(y1, q.y);
        ++n;
    };
    if (homeValid_)
        add(project(home_));
    for (const auto& st : stations_)
        if (visible(st, now))
            add(project(*ft8::gridToLatLon(st.grid.toStdString())));
    if (n >= 2) {
        const double s0 = fitScale();
        const double bw = std::max(x1 - x0, 0.15), bh = std::max(y1 - y0, 0.15);
        zoom_ = std::clamp(std::min(width() * 0.8 / (bw * s0), height() * 0.8 / (bh * s0)), 1.0, 12.0);
        const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        pan_ = QPointF(-cx * s0 * zoom_, cy * s0 * zoom_);
    }
    update();
}

// ---- projection -----------------------------------------------------------

ft8::XY MapWidget::project(const ft8::LatLon& p) const
{
    if (proj_ == Projection::Azimuthal)
        return ft8::azimuthalProject(home_, p);
    return {p.lon * kPi / 180.0, p.lat * kPi / 180.0};
}

std::optional<ft8::LatLon> MapWidget::unproject(const ft8::XY& q) const
{
    if (proj_ == Projection::Azimuthal)
        return ft8::azimuthalUnproject(home_, q);
    if (std::fabs(q.x) > kPi || std::fabs(q.y) > kPi / 2)
        return std::nullopt;
    return ft8::LatLon{q.y * 180.0 / kPi, q.x * 180.0 / kPi};
}

double MapWidget::fitScale() const
{
    if (proj_ == Projection::Azimuthal)
        return 0.92 * std::min(width(), height()) / (2 * kPi);
    return 0.98 * std::min(width() / (2 * kPi), height() / kPi);
}

QPointF MapWidget::toScreen(const ft8::XY& q) const
{
    const double s = fitScale() * zoom_;
    return QPointF(width() / 2.0 + q.x * s + pan_.x(), height() / 2.0 - q.y * s + pan_.y());
}

ft8::XY MapWidget::fromScreen(const QPointF& p) const
{
    const double s = fitScale() * zoom_;
    return {(p.x() - width() / 2.0 - pan_.x()) / s, -(p.y() - height() / 2.0 - pan_.y()) / s};
}

void MapWidget::rebuildPaths()
{
    // Break a projected line where it jumps (across the antipode or the date line).
    auto addLine = [&](QPainterPath& path, const std::vector<ft8::LatLon>& pts, bool closed) {
        bool first = true;
        ft8::XY prev;
        for (const auto& ll : pts) {
            const ft8::XY q = project(ll);
            if (!first && std::hypot(q.x - prev.x, q.y - prev.y) > (closed ? 2.5 : 1.0))
                first = true;
            if (first)
                path.moveTo(q.x, q.y);
            else
                path.lineTo(q.x, q.y);
            first = false;
            prev = q;
        }
        if (closed)
            path.closeSubpath();
    };
    land_ = QPainterPath();
    land_.setFillRule(Qt::OddEvenFill);   // lakes are inner rings
    borders_ = QPainterPath();
    graticule_ = QPainterPath();
    for (const auto& r : world().land)
        addLine(land_, r, true);
    for (const auto& r : world().borders)
        addLine(borders_, r, false);
    // Maidenhead fields: 20 degrees of longitude by 10 of latitude.
    for (int lat = -80; lat <= 80; lat += 10) {
        std::vector<ft8::LatLon> l;
        for (int lon = -180; lon <= 180; lon += 2)
            l.push_back({double(lat), double(lon)});
        addLine(graticule_, l, false);
    }
    for (int lon = -180; lon < 180; lon += 20) {
        std::vector<ft8::LatLon> l;
        for (int lat = -90; lat <= 90; lat += 2)
            l.push_back({double(lat), double(lon)});
        addLine(graticule_, l, false);
    }
}

void MapWidget::rebuildNight()
{
    // Low-resolution shading, smoothed when scaled up; one pass per minute.
    const int f = 4;
    const int w = std::max(1, width() / f), h = std::max(1, height() / f);
    nightImg_ = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    nightImg_.fill(Qt::transparent);
    const auto sun = ft8::subsolarPoint(QDateTime::currentSecsSinceEpoch());
    for (int y = 0; y < h; ++y) {
        auto* line = reinterpret_cast<QRgb*>(nightImg_.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const auto ll = unproject(fromScreen(QPointF((x + 0.5) * f, (y + 0.5) * f)));
            if (!ll)
                continue;
            const double el = ft8::sunElevationDeg(sun, *ll);
            // Full night below -12 degrees (nautical dusk), fading to day at 0.
            const double t = std::clamp(-el / 12.0, 0.0, 1.0);
            const int a = static_cast<int>(t * 120);
            line[x] = qPremultiply(qRgba(0, 0, 0, a));
        }
    }
    nightAt_ = QDateTime::currentMSecsSinceEpoch();
}

void MapWidget::resizeEvent(QResizeEvent*) { nightAt_ = 0; }

bool MapWidget::visible(const MapStation& s, qint64 now) const
{
    if (now - s.lastMs > qint64(windowMin_) * 60000 && !s.partner)
        return false;
    if (cqOnly_ && !s.cq && !s.partner && !s.toMe)
        return false;
    return ft8::gridToLatLon(s.grid.toStdString()).has_value();
}

void MapWidget::drawPolyline(QPainter& p, const std::vector<ft8::LatLon>& pts) const
{
    QPainterPath path;
    bool first = true;
    ft8::XY prev;
    for (const auto& ll : pts) {
        const ft8::XY q = project(ll);
        if (!first && std::hypot(q.x - prev.x, q.y - prev.y) > 1.0)
            first = true;
        const QPointF s = toScreen(q);
        if (first)
            path.moveTo(s);
        else
            path.lineTo(s);
        first = false;
        prev = q;
    }
    p.drawPath(path);
}

// ---- painting ---------------------------------------------------------------

void MapWidget::paintEvent(QPaintEvent*)
{
    const Theme& th = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), th.bg);

    const double s = fitScale() * zoom_;
    QTransform t;
    t.translate(width() / 2.0 + pan_.x(), height() / 2.0 + pan_.y());
    t.scale(s, -s);

    // Ocean: the disc (azimuthal) or the rectangle (world).
    p.save();
    p.setTransform(t);
    p.setPen(Qt::NoPen);
    p.setBrush(th.lcdBg);
    QPainterPath globe;
    if (proj_ == Projection::Azimuthal)
        globe.addEllipse(QPointF(0, 0), kPi, kPi);
    else
        globe.addRect(QRectF(-kPi, -kPi / 2, 2 * kPi, kPi));
    p.drawPath(globe);
    p.setClipPath(globe);
    p.setBrush(th.surface2);
    QPen coast(th.border.lighter(170));
    coast.setCosmetic(true);
    coast.setWidthF(0.8);
    p.setPen(coast);
    p.drawPath(land_);
    QPen grat(withAlpha(th.lcdDim, 50));
    grat.setCosmetic(true);
    p.setPen(grat);
    p.setBrush(Qt::NoBrush);
    p.drawPath(graticule_);
    QPen bord(withAlpha(th.border.lighter(140), 160));
    bord.setCosmetic(true);
    bord.setWidthF(0.6);
    p.setPen(bord);
    p.drawPath(borders_);
    p.restore();

    // Day / night.
    if (night_) {
        if (QDateTime::currentMSecsSinceEpoch() - nightAt_ > 60000 || nightImg_.isNull())
            rebuildNight();
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(rect(), nightImg_);
        p.restore();
    }

    // Distance rings and compass for the azimuthal view.
    if (proj_ == Projection::Azimuthal && homeValid_) {
        const QPen ring(withAlpha(th.lcdDim, 110), 1, Qt::DashLine);
        p.setPen(ring);
        p.setBrush(Qt::NoBrush);
        p.setFont(QFont(faceplate::lcdFamily(), 8));
        const QPointF c = toScreen({0, 0});
        for (int km : {2500, 5000, 10000, 15000}) {
            const double r = km / 6371.0 * s;
            p.drawEllipse(c, r, r);
            p.setPen(th.lcdDim);
            p.drawText(c + QPointF(4, -r - 3), QString("%1 km").arg(km));
            p.setPen(ring);
        }
        p.setPen(th.lcdText);
        const double R = kPi * s + 10;
        const char* dirs[] = {QT_TR_NOOP("É"), QT_TR_NOOP("K"), QT_TR_NOOP("D"), QT_TR_NOOP("Ny")};
        for (int i = 0; i < 4; ++i) {
            const double a = i * kPi / 2;
            const QPointF q = c + QPointF(std::sin(a) * R, -std::cos(a) * R);
            p.drawText(QRectF(q.x() - 12, q.y() - 8, 24, 16), Qt::AlignCenter, QString::fromUtf8(dirs[i]));
        }
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // Great circle to the QSO partner and to the hovered station.
    auto pathTo = [&](const MapStation& st, const QColor& col, Qt::PenStyle style) {
        const auto ll = ft8::gridToLatLon(st.grid.toStdString());
        if (!ll || !homeValid_)
            return;
        QPen pen(col, 1.6, style);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        drawPolyline(p, ft8::greatCircle(home_, *ll, 64));
    };
    for (const auto& st : stations_)
        if (st.partner && visible(st, now))
            pathTo(st, withAlpha(colorPartner(), 210), Qt::SolidLine);
    if (hover_ >= 0 && hover_ < stations_.size())
        pathTo(stations_[hover_], withAlpha(th.lcdClock, 150), Qt::DashLine);

    // Stations: older first so fresh ones are on top.
    QVector<int> order;
    for (int i = 0; i < stations_.size(); ++i)
        if (visible(stations_[i], now))
            order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return stations_[a].lastMs < stations_[b].lastMs; });
    QVector<QRectF> labels;
    QFont lf(faceplate::lcdFamily(), 9);
    p.setFont(lf);
    const QFontMetrics fm(lf);
    for (int idx : order) {
        const auto& st = stations_[idx];
        const auto ll = ft8::gridToLatLon(st.grid.toStdString());
        const QPointF q = toScreen(project(*ll));
        const double age = double(now - st.lastMs) / (windowMin_ * 60000.0);
        const int alpha = st.partner ? 255 : static_cast<int>(255 * std::clamp(1.0 - 0.7 * age, 0.3, 1.0));
        QColor col = stationColor(st);
        col.setAlpha(alpha);
        const double r = 3.0 + std::clamp((st.snr + 24) / 8.0, 0.0, 4.0);
        p.setPen(QPen(withAlpha(th.lcdBg, alpha), 1));
        p.setBrush(col);
        p.drawEllipse(q, r, r);
        // Labels where they do not collide (important ones first is good enough
        // with the age order: the freshest are drawn last and win ties visually).
        const QRectF lr(q.x() + r + 2, q.y() - fm.height() / 2.0, fm.horizontalAdvance(st.call) + 2, fm.height());
        bool clash = false;
        for (const auto& o : labels)
            if (o.intersects(lr)) {
                clash = true;
                break;
            }
        if (!clash || st.partner || st.toMe) {
            labels.push_back(lr);
            p.setPen(withAlpha(th.text, alpha));
            p.drawText(lr, Qt::AlignVCenter | Qt::AlignLeft, st.call);
        }
    }

    // Home.
    if (homeValid_) {
        const QPointF h = toScreen(project(home_));
        p.setPen(QPen(th.lcdBg, 1));
        p.setBrush(th.lcdClock);
        QPolygonF star;
        for (int i = 0; i < 10; ++i) {
            const double a = i * kPi / 5 - kPi / 2;
            const double rr = i % 2 ? 3.5 : 8.0;
            star << h + QPointF(std::cos(a) * rr, std::sin(a) * rr);
        }
        p.drawPolygon(star);
    }

    // Legend.
    const QString legend = tr("● CQ   ● neked szól   ● QSO partner   ● egyéb      utolsó %1 perc, %2 állomás")
                               .arg(windowMin_)
                               .arg(order.size());
    p.setFont(QFont(font().family(), 9));
    const QFontMetrics lm(p.font());
    QRectF box(8, height() - lm.height() - 14, lm.horizontalAdvance(legend) + 16, lm.height() + 8);
    p.setPen(QPen(th.border, 1));
    p.setBrush(withAlpha(th.plate, 230));
    p.drawRoundedRect(box, 6, 6);
    // Coloured bullets: draw the text in pieces.
    const QStringList parts = legend.split(QStringLiteral("●"));
    const QColor bullets[] = {colorCq(), colorToMe(), colorPartner(), colorOther()};
    double x = box.left() + 8;
    const double y = box.top() + 4 + lm.ascent();
    for (int i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            p.setPen(bullets[std::min(i - 1, 3)]);
            p.drawText(QPointF(x, y), QStringLiteral("●"));
            x += lm.horizontalAdvance(QStringLiteral("●"));
        }
        p.setPen(th.muted);
        p.drawText(QPointF(x, y), parts[i]);
        x += lm.horizontalAdvance(parts[i]);
    }

    if (!homeValid_) {
        p.setPen(th.accentText);
        p.drawText(rect().adjusted(10, 10, -10, -10), Qt::AlignTop | Qt::AlignHCenter,
                   tr("Add meg a lokátorodat a Beállításokban, hogy a térkép tőled mutassa az irányokat."));
    }
}

// ---- interaction ------------------------------------------------------------

int MapWidget::stationAt(const QPointF& pos) const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int best = -1;
    double bestD = 10.0;
    for (int i = 0; i < stations_.size(); ++i) {
        if (!visible(stations_[i], now))
            continue;
        const auto ll = ft8::gridToLatLon(stations_[i].grid.toStdString());
        const QPointF q = toScreen(project(*ll));
        const double d = std::hypot(q.x() - pos.x(), q.y() - pos.y());
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

void MapWidget::wheelEvent(QWheelEvent* e)
{
    const double f = std::pow(1.0015, e->angleDelta().y());
    const double nz = std::clamp(zoom_ * f, 0.8, 40.0);
    // Keep the point under the cursor fixed.
    const QPointF c(width() / 2.0, height() / 2.0);
    const QPointF m = e->position();
    pan_ = m - c - (m - c - pan_) * (nz / zoom_);
    zoom_ = nz;
    nightAt_ = 0;
    update();
}

void MapWidget::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton) {
        dragging_ = true;
        dragFrom_ = e->position();
    }
}

void MapWidget::mouseMoveEvent(QMouseEvent* e)
{
    if (dragging_) {
        pan_ += e->position() - dragFrom_;
        dragFrom_ = e->position();
        nightAt_ = 0;
        update();
        return;
    }
    const int h = stationAt(e->position());
    if (h != hover_) {
        hover_ = h;
        update();
    }
    if (h < 0) {
        QToolTip::hideText();
        return;
    }
    const auto& st = stations_[h];
    QString tip = QString("<b>%1</b> %2<br>%3 dB<br>%4").arg(st.call, st.grid).arg(st.snr).arg(st.lastText.toHtmlEscaped());
    if (homeValid_) {
        const auto ll = ft8::gridToLatLon(st.grid.toStdString());
        tip += tr("<br>%1 km, %2°").arg(std::lround(ft8::distanceKm(home_, *ll))).arg(std::lround(ft8::bearingDeg(home_, *ll)));
    }
    const qint64 ago = (QDateTime::currentMSecsSinceEpoch() - st.lastMs) / 60000;
    tip += tr("<br>%1 perce").arg(ago);
    if (st.cq)
        tip += tr("<br><i>Dupla kattintás: hívás</i>");
    QToolTip::showText(e->globalPosition().toPoint(), tip, this);
}

void MapWidget::mouseReleaseEvent(QMouseEvent*) { dragging_ = false; }

void MapWidget::mouseDoubleClickEvent(QMouseEvent* e)
{
    const int h = stationAt(e->position());
    if (h >= 0)
        emit stationActivated(stations_[h].call);
    else
        resetView();
}

void MapWidget::leaveEvent(QEvent*)
{
    if (hover_ >= 0) {
        hover_ = -1;
        update();
    }
}
