// SPDX-License-Identifier: GPL-3.0-or-later
#include "BandWatchWindow.h"

#include "BandWatch.h"
#include "Faceplate.h"
#include "Theme.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>

#include <cmath>

namespace {
constexpr int kSegments = 12;

QColor openingColour(ft8::Opening o, const Theme& t)
{
    switch (o) {
    case ft8::Opening::Good: return t.ok;
    case ft8::Opening::Open: return t.lcdText;
    case ft8::Opening::Weak: return t.lcdDim;
    case ft8::Opening::None: break;
    }
    return QColor(0x3a, 0x34, 0x2c);
}

QString openingName(ft8::Opening o)
{
    switch (o) {
    case ft8::Opening::Good: return QObject::tr("jól nyitva");
    case ft8::Opening::Open: return QObject::tr("nyitva");
    case ft8::Opening::Weak: return QObject::tr("gyenge");
    case ft8::Opening::None: break;
    }
    return QObject::tr("csend");
}

// Lit segments for a station count: 1, 2, 4, 8 ... stations add one or two each.
int segmentsFor(int stations)
{
    if (stations <= 0)
        return 0;
    return std::min(kSegments, 1 + static_cast<int>(std::lround(std::log2(stations) * 1.6)));
}

QString kmText(double km)
{
    return QLocale().toString(static_cast<int>(std::lround(km))) + " km";
}
} // namespace

// ---- BandChart

BandChart::BandChart(QWidget* parent) : QWidget(parent)
{
    QFont f(faceplate::lcdFamily());
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(font().pointSizeF() * 1.05);
    setFont(f);
    setMouseTracking(true);
    const auto& bands = ft8::amateurBands();
    heard_.resize(bands.size());
    near_.resize(bands.size());
    for (size_t i = 0; i < bands.size(); ++i)
        heard_[i].band = near_[i].band = bands[i].name;
}

void BandChart::setData(const std::vector<ft8::BandActivity>& heardMe, const std::vector<ft8::BandActivity>& nearMe)
{
    if (heardMe.size() == heard_.size())
        heard_ = heardMe;
    if (nearMe.size() == near_.size())
        near_ = nearMe;
    update();
}

void BandChart::setCurrentBand(const QString& band)
{
    if (band == current_)
        return;
    current_ = band;
    update();
}

int BandChart::rowHeight() const { return QFontMetrics(font()).height() + 10; }
int BandChart::headerHeight() const { return QFontMetrics(faceplate::captionFont(QWidget::font())).height() + 18; }

QSize BandChart::sizeHint() const
{
    const QFontMetrics fm(font());
    return {fm.horizontalAdvance('0') * 96, headerHeight() + rowHeight() * static_cast<int>(heard_.size()) + 16};
}

QSize BandChart::minimumSizeHint() const
{
    const QFontMetrics fm(font());
    return {fm.horizontalAdvance('0') * 72, sizeHint().height()};
}

int BandChart::rowAt(int y) const
{
    const int r = (y - 8 - headerHeight()) / rowHeight();
    return y < 8 + headerHeight() || r >= static_cast<int>(heard_.size()) ? -1 : r;
}

void BandChart::paintEvent(QPaintEvent*)
{
    const Theme t = Theme::make();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(t.border);
    p.setBrush(t.lcdBg);
    p.drawRoundedRect(frame, 10, 10);

    const QFontMetrics fm(font());
    const int cw = fm.horizontalAdvance('0');
    const int left = 16, top = 8;
    const int bandW = cw * 7, lampW = 22;
    const int colX0 = left + bandW + lampW + cw * 2;
    const int colW = (width() - colX0 - 16) / 2;
    const int rh = rowHeight();

    // Header
    QFont cap = faceplate::captionFont(QWidget::font());
    p.setFont(cap);
    p.setPen(t.lcdDim);
    const int hh = headerHeight();
    p.drawText(QRect(left, top, bandW, hh), Qt::AlignLeft | Qt::AlignVCenter, tr("Sáv"));
    p.drawText(QRect(colX0, top, colW, hh), Qt::AlignLeft | Qt::AlignVCenter,
               tr("Ki hall engem · %1 perc").arg(BandWatch::kHeardMeMinutes));
    p.drawText(QRect(colX0 + colW, top, colW, hh), Qt::AlignLeft | Qt::AlignVCenter,
               tr("Mit hallanak a környéken · %1 perc").arg(BandWatch::kNearMeMinutes));
    p.setPen(QColor(0x2a, 0x2a, 0x24));
    p.drawLine(left, top + hh - 4, width() - 16, top + hh - 4);

    p.setFont(font());
    for (size_t i = 0; i < heard_.size(); ++i) {
        const int y = top + hh + static_cast<int>(i) * rh;
        const QString band = QString::fromStdString(heard_[i].band);
        const ft8::Opening best = std::max(heard_[i].opening, near_[i].opening);
        if (band == current_) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x2e, 0x25, 0x14));
            p.drawRoundedRect(QRectF(left - 8, y + 1, width() - 2 * left + 16, rh - 2), 5, 5);
        }
        p.setPen(best == ft8::Opening::None ? t.lcdDim : t.lcdText);
        p.drawText(QRect(left, y, bandW, rh), Qt::AlignLeft | Qt::AlignVCenter, band);

        // Lamp: the better of the two columns.
        const QColor lc = openingColour(best, t);
        const QPointF ctr(left + bandW + lampW / 2.0, y + rh / 2.0);
        if (best != ft8::Opening::None) {
            QRadialGradient g(ctr, 9);
            QColor a = lc;
            a.setAlpha(120);
            g.setColorAt(0, a);
            a.setAlpha(0);
            g.setColorAt(1, a);
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawEllipse(ctr, 9, 9);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(lc);
        p.drawEllipse(ctr, 4.5, 4.5);

        // Two columns: LED bar, then stations / distance / best SNR.
        for (int c = 0; c < 2; ++c) {
            const ft8::BandActivity& a = c == 0 ? heard_[i] : near_[i];
            const int x = colX0 + c * colW;
            const int segW = std::max(4, cw * 3 / 4), gap = 2;
            const int lit = segmentsFor(a.stations);
            const QColor on = openingColour(a.opening, t);
            p.setPen(Qt::NoPen);
            for (int s = 0; s < kSegments; ++s) {
                p.setBrush(s < lit ? on : QColor(0x22, 0x20, 0x1a));
                p.drawRect(QRectF(x + s * (segW + gap), y + rh * 0.3, segW, rh * 0.4));
            }
            const int tx = x + kSegments * (segW + gap) + cw;
            QString text;
            if (a.stations > 0) {
                text = tr("%1 áll.").arg(a.stations, 3);
                if (a.maxKm > 0)
                    text += "  " + kmText(a.maxKm).rightJustified(9);
                if (a.bestSnr)
                    text += QString("  %1 dB").arg(*a.bestSnr > 0 ? "+" + QString::number(*a.bestSnr)
                                                                   : QString::number(*a.bestSnr));
            } else {
                text = "—";
            }
            p.setPen(a.stations > 0 ? (a.opening == ft8::Opening::Good ? t.ok : t.lcdText) : t.lcdDim);
            p.drawText(QRect(tx, y, colW - (tx - x), rh), Qt::AlignLeft | Qt::AlignVCenter, text);
        }
    }
}

QString BandChart::tooltipFor(int row, int column) const
{
    const ft8::BandActivity& a = column == 0 ? heard_[static_cast<size_t>(row)] : near_[static_cast<size_t>(row)];
    QString s = "<b>" + QString::fromStdString(a.band) + "</b> – " + openingName(a.opening);
    if (a.stations == 0)
        return s + "<br>" + (column == 0 ? tr("Senki nem jelentett téged ezen a sávon.")
                                         : tr("A környékbeli vevők nem jelentettek senkit ezen a sávon."));
    s += "<br>" + (column == 0 ? tr("%1 vevő hallott, %2 jelentés").arg(a.stations).arg(a.reports)
                               : tr("%1 adó hallatszott, %2 jelentés").arg(a.stations).arg(a.reports));
    for (const auto& [call, km] : a.farthest)
        s += "<br>" + QString::fromStdString(call) + (km > 0 ? "  " + kmText(km) : QString());
    if (a.latest > 0)
        s += "<br>" + tr("Utolsó: %1 UTC").arg(QDateTime::fromSecsSinceEpoch(a.latest, Qt::UTC).toString("HH:mm"));
    s += "<br><i>" + tr("Dupla kattintás: átállás erre a sávra") + "</i>";
    return s;
}

bool BandChart::event(QEvent* e)
{
    if (e->type() == QEvent::ToolTip) {
        auto* he = static_cast<QHelpEvent*>(e);
        const int row = rowAt(he->pos().y());
        const int colX0 = 16 + QFontMetrics(font()).horizontalAdvance('0') * 9 + 22;
        if (row < 0 || he->pos().x() < colX0) {
            QToolTip::hideText();
            e->ignore();
            return true;
        }
        const int colW = (width() - colX0 - 16) / 2;
        QToolTip::showText(he->globalPos(), tooltipFor(row, he->pos().x() < colX0 + colW ? 0 : 1), this);
        return true;
    }
    return QWidget::event(e);
}

void BandChart::mouseDoubleClickEvent(QMouseEvent* e)
{
    const int row = rowAt(static_cast<int>(e->position().y()));
    if (row >= 0)
        emit bandActivated(QString::fromStdString(heard_[static_cast<size_t>(row)].band));
}

// ---- BandWatchWindow

BandWatchWindow::BandWatchWindow(BandWatch* watch, QWidget* parent) : QWidget(parent, Qt::Window), watch_(watch)
{
    setWindowTitle(tr("FT-8 Next – Sávfigyelő"));
    chart_ = new BandChart;

    enable_ = new QCheckBox(tr("Figyelés bekapcsolva"));
    enable_->setChecked(watch_->isEnabled());
    enable_->setToolTip(tr("Bekapcsolva a program legfeljebb 5 percenként lekérdezi a PSK Reportert, "
                           "akkor is, ha ez az ablak zárva van (a sávválasztó jelzőfényeihez)."));
    now_ = new QPushButton(tr("Frissítés"));
    now_->setToolTip(tr("A PSK Reporter kérésére két lekérdezés között legalább 5 percnek el kell telnie."));
    connect(enable_, &QCheckBox::toggled, this, [this](bool on) {
        watch_->setEnabled(on);
        QSettings().setValue("bandwatch/enabled", on);
        updateFooter();
    });
    connect(now_, &QPushButton::clicked, this, [this] {
        watch_->refreshSoon();
        updateFooter();
    });

    status_ = new QLabel;
    times_ = new QLabel;
    times_->setStyleSheet("color: gray");
    auto* legend = new QLabel(tr("Fény: zöld = jól nyitva · borostyán = nyitva · halvány = gyenge. "
                                 "Bal oszlop: kik jelentették a jeledet (adj CQ-t, és pár perc múlva látszik). "
                                 "Jobb oszlop: mit vesznek a lokátornégyzeted vevői, akkor is, ha te nem adsz."));
    legend->setWordWrap(true);
    legend->setStyleSheet("color: gray");

    auto* bar = new QHBoxLayout;
    bar->addWidget(enable_);
    bar->addWidget(now_);
    bar->addSpacing(12);
    bar->addWidget(status_, 1);
    bar->addWidget(times_);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(8, 8, 8, 8);
    lay->addLayout(bar);
    lay->addWidget(chart_, 1);
    lay->addWidget(legend);
    auto* credit = new QLabel(tr("Adatok: PSK Reporter (pskreporter.info)"));
    credit->setStyleSheet("color: gray");
    lay->addWidget(credit);

    connect(watch_, &BandWatch::updated, this, &BandWatchWindow::refresh);
    connect(watch_, &BandWatch::statusChanged, this, &BandWatchWindow::updateFooter);
    auto* tick = new QTimer(this);
    tick->setInterval(15000);
    connect(tick, &QTimer::timeout, this, &BandWatchWindow::updateFooter);
    tick->start();
    refresh();

    resize(chart_->sizeHint() + QSize(16, 120));
    restoreGeometry(QSettings().value("bandwatch/geometry").toByteArray());
}

void BandWatchWindow::refresh()
{
    chart_->setData(watch_->heardMe(), watch_->nearMe());
    updateFooter();
}

void BandWatchWindow::updateFooter()
{
    if (enable_->isChecked() != watch_->isEnabled()) {
        QSignalBlocker b(enable_);
        enable_->setChecked(watch_->isEnabled());
    }
    status_->setText(watch_->status());
    QStringList parts;
    if (watch_->heardMeTime().isValid())
        parts << tr("ki hall: %1").arg(watch_->heardMeTime().toString("HH:mm"));
    if (watch_->nearMeTime().isValid())
        parts << tr("környék: %1").arg(watch_->nearMeTime().toString("HH:mm"));
    const QDateTime next = watch_->nextQuery();
    if (next.isValid())
        parts << tr("következő: %1 UTC").arg(next.toString("HH:mm"));
    times_->setText(parts.join("  ·  "));
    now_->setEnabled(watch_->isEnabled() && !watch_->busy());
}

void BandWatchWindow::closeEvent(QCloseEvent* e)
{
    QSettings().setValue("bandwatch/geometry", saveGeometry());
    QWidget::closeEvent(e);
}
