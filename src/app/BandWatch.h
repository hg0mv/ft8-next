// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - band monitor: asks PSK Reporter now and then who hears me and
// what the receivers around me hear, and sums it up per band.
#pragma once

#include "core/bandwatch.hpp"

#include <QDateTime>
#include <QObject>
#include <QTimer>

class QNetworkAccessManager;
class QNetworkReply;

class BandWatch : public QObject {
    Q_OBJECT
public:
    // Look-back windows of the two queries.
    static constexpr int kHeardMeMinutes = 30;
    static constexpr int kNearMeMinutes = 15;

    explicit BandWatch(QObject* parent = nullptr);

    void configure(const QString& call, const QString& locator);
    void setEnabled(bool on);
    bool isEnabled() const { return enabled_; }
    // Query as soon as the service's pacing allows.
    void refreshSoon();
    // When the next query may go out (invalid if none is planned).
    QDateTime nextQuery() const { return next_; }
    bool busy() const { return reply_ != nullptr; }

    const std::vector<ft8::BandActivity>& heardMe() const { return heardMe_; }
    const std::vector<ft8::BandActivity>& nearMe() const { return nearMe_; }
    QDateTime heardMeTime() const { return heardMeTime_; }
    QDateTime nearMeTime() const { return nearMeTime_; }
    QString status() const { return status_; }
    // The better of the two openings on a band ("20 m"), None if unknown.
    ft8::Opening openingOf(const QString& band) const;

signals:
    void updated();
    void statusChanged(const QString& text);

private:
    enum class Kind { HeardMe, NearMe };
    void schedule(qint64 delayMs);
    void query();
    void finished(Kind kind, QNetworkReply* reply);
    void setStatus(const QString& s);
    void resummarize();

    QNetworkAccessManager* net_;
    QNetworkReply* reply_ = nullptr;
    QTimer timer_;
    QTimer ageTimer_;
    bool enabled_ = false;
    QString call_, grid_;
    Kind nextKind_ = Kind::HeardMe;
    qint64 lastRequestMs_ = 0;
    qint64 backoffMs_ = 0;
    QDateTime next_;
    std::vector<ft8::ReceptionReport> heardReports_, nearReports_;
    std::vector<ft8::BandActivity> heardMe_, nearMe_;
    QDateTime heardMeTime_, nearMeTime_;
    QString status_;
};
