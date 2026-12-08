// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - offline world map of the stations heard: azimuthal
// equidistant projection centred on the own station (true bearings and
// distances from home) or a plain world map, with the day/night terminator.
#pragma once

#include "core/geo.hpp"

#include <QImage>
#include <QPainterPath>
#include <QPointF>
#include <QVector>
#include <QWidget>

#include <optional>

struct MapStation {
    QString call;
    QString grid;
    int snr = 0;
    qint64 lastMs = 0;     // when last heard (UTC ms)
    bool cq = false;
    bool toMe = false;
    bool partner = false;
    QString lastText;
};

class MapWidget : public QWidget {
    Q_OBJECT
public:
    enum class Projection { Azimuthal, World };

    explicit MapWidget(QWidget* parent = nullptr);

    void setHome(const QString& grid);
    void setStations(const QVector<MapStation>& s);
    void setProjection(Projection p);
    void setWindowMinutes(int minutes);
    void setShowNight(bool on);
    void setCqOnly(bool on);
    void resetView();   // fit the stations heard (or the whole world)

    Projection projection() const { return proj_; }

signals:
    void stationActivated(const QString& call);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void wheelEvent(QWheelEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent*) override;

private:
    ft8::XY project(const ft8::LatLon& p) const;
    std::optional<ft8::LatLon> unproject(const ft8::XY& q) const;
    QPointF toScreen(const ft8::XY& q) const;
    ft8::XY fromScreen(const QPointF& p) const;
    double fitScale() const;
    void rebuildPaths();
    void rebuildNight();
    int stationAt(const QPointF& pos) const;
    bool visible(const MapStation& s, qint64 now) const;
    void drawPolyline(QPainter& p, const std::vector<ft8::LatLon>& pts) const;

    Projection proj_ = Projection::Azimuthal;
    ft8::LatLon home_{47.5, 19.0};
    bool homeValid_ = false;
    QString homeGrid_;
    QVector<MapStation> stations_;
    int windowMin_ = 30;
    bool night_ = true;
    bool cqOnly_ = false;

    // View: projected units are radians of arc (azimuthal) or of lon/lat (world).
    double zoom_ = 1.0;
    QPointF pan_;          // pixels
    QPointF dragFrom_;
    bool dragging_ = false;
    bool fitted_ = false;   // auto-fitted to the stations once
    int hover_ = -1;

    QPainterPath land_, borders_, graticule_;   // in projected units
    QImage nightImg_;
    qint64 nightAt_ = 0;
};
