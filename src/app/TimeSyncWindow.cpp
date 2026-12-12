// SPDX-License-Identifier: GPL-3.0-or-later
#include "TimeSyncWindow.h"

#include "Theme.h"
#include "TimeSync.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <cmath>

// DT medians of the last slots: a zero line, the ±0.5 s band where FT8 is
// comfortable, and one dot per slot.
class DtPlot : public QWidget {
public:
    explicit DtPlot(TimeSync* s, QWidget* parent = nullptr) : QWidget(parent), sync_(s)
    {
        setMinimumHeight(150);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
    QSize sizeHint() const override { return {460, 170}; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const Theme t = Theme::make();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), t.lcdBg);
        const auto& h = sync_->slotHistory();
        double range = 1.0;
        for (const auto& s : h)
            range = std::max(range, std::ceil(std::fabs(s.median) * 2.0 + 0.2) / 2.0);
        range = std::min(range, 3.0);
        const QFontMetrics fm(font());
        const QRectF area = QRectF(rect()).adjusted(fm.horizontalAdvance("+0.0 s") + 12, 10, -10, -10);
        auto yOf = [&](double dt) {
            return area.center().y() - std::clamp(dt, -range, range) / range * area.height() / 2;
        };
        // Comfortable band and grid.
        p.fillRect(QRectF(area.left(), yOf(0.5), area.width(), yOf(-0.5) - yOf(0.5)), t.okBg);
        p.setFont(font());
        for (double g = -range; g <= range + 1e-9; g += 0.5) {
            p.setPen(QPen(std::fabs(g) < 1e-9 ? t.muted : t.border, 1));
            p.drawLine(QPointF(area.left(), yOf(g)), QPointF(area.right(), yOf(g)));
            if (std::fmod(std::fabs(g) + 1e-9, 1.0) < 0.01 || range <= 1.0) {
                p.setPen(t.muted);
                p.drawText(QRectF(0, yOf(g) - fm.height() / 2.0, area.left() - 6, fm.height()),
                           Qt::AlignRight | Qt::AlignVCenter,
                           std::fabs(g) < 1e-9 ? QString("0 s") : QString::asprintf("%+.1f s", g));
            }
        }
        if (h.isEmpty()) {
            p.setPen(t.muted);
            p.drawText(area, Qt::AlignCenter, TimeSync::tr("Még nincs dekód"));
            return;
        }
        constexpr int kSlots = 40;
        const double step = area.width() / kSlots;
        QPainterPath line;
        for (int i = 0; i < h.size(); ++i) {
            const QPointF pt(area.right() - (h.size() - 1 - i) * step - step / 2, yOf(h[i].median));
            if (i == 0)
                line.moveTo(pt);
            else
                line.lineTo(pt);
        }
        p.setPen(QPen(t.lcdDim, 1.2));
        p.drawPath(line);
        for (int i = 0; i < h.size(); ++i) {
            const double a = std::fabs(h[i].median);
            const QColor c = a > 1.0 ? t.bad : a > 0.5 ? t.accent : t.ok;
            const QPointF pt(area.right() - (h.size() - 1 - i) * step - step / 2, yOf(h[i].median));
            const double r = 2.0 + std::min(4.0, std::sqrt(double(h[i].count)));
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(pt, r, r);
        }
    }

private:
    TimeSync* sync_;
};

TimeSyncWindow::TimeSyncWindow(TimeSync* sync, QWidget* parent) : QWidget(parent, Qt::Window), sync_(sync)
{
    setWindowTitle(tr("FT-8 Next – Időszinkron"));
    verdict_ = new QLabel;
    QFont vf = font();
    vf.setPointSizeF(vf.pointSizeF() * 1.35);
    vf.setBold(true);
    verdict_->setFont(vf);
    explain_ = new QLabel;
    explain_->setWordWrap(true);

    auto value = [] {
        auto* l = new QLabel;
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return l;
    };
    daemon_ = value();
    chrony_ = value();
    ntp_ = value();
    ntp_->setWordWrap(true);
    dtMedian_ = value();
    dtMean_ = value();
    dtCount_ = value();

    auto* sys = new QGroupBox(tr("Rendszeróra"));
    auto* sf = new QFormLayout(sys);
#ifdef Q_OS_WIN
    // timedatectl and chrony are Linux tools; on Windows the own NTP measurement below tells.
    daemon_->hide();
    chrony_->hide();
#else
    sf->addRow(tr("Rendszer szinkron:"), daemon_);
    sf->addRow(tr("chrony szerint:"), chrony_);
#endif
    sf->addRow(tr("Saját NTP mérés:"), ntp_);

    auto* dt = new QGroupBox(tr("Vett jelek időeltérése (DT)"));
    auto* dv = new QVBoxLayout(dt);
    auto* df = new QFormLayout;
    df->addRow(tr("Medián:"), dtMedian_);
    df->addRow(tr("Átlag:"), dtMean_);
    df->addRow(tr("Minta:"), dtCount_);
    dv->addLayout(df);
    plot_ = new DtPlot(sync);
    plot_->setToolTip(tr("Szeletenként a dekódok DT-mediánja (utolsó 40 szelet). A zöld sáv a ±0,5 s."));
    dv->addWidget(plot_, 1);
    auto* dtNote = new QLabel(tr("A DT a rádió és a hangkártya késését is tartalmazza, és a többi állomás órája "
                                 "sem pontos, ezért 0,1–0,2 s eltérés jó órával is előfordul. Ha a DT tartósan "
                                 "minden állomásnál ugyanannyi, az a te órád eltérése."));
    dtNote->setWordWrap(true);
    dtNote->setObjectName("caption");
    dv->addWidget(dtNote);

    tips_ = new QLabel;
    tips_->setWordWrap(true);
    tips_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    measure_ = new QPushButton(tr("Mérés most"));
    auto* clear = new QPushButton(tr("DT törlése"));
    clear->setToolTip(tr("Óraállítás után: a régi DT értékek már nem érvényesek."));
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->addButton(measure_, QDialogButtonBox::ActionRole);
    buttons->addButton(clear, QDialogButtonBox::ResetRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QWidget::close);
    connect(measure_, &QPushButton::clicked, sync_, &TimeSync::check);
    connect(clear, &QPushButton::clicked, sync_, &TimeSync::clearDt);

    auto* v = new QVBoxLayout(this);
    v->addWidget(verdict_);
    v->addWidget(explain_);
    v->addWidget(sys);
    v->addWidget(dt, 1);
    v->addWidget(tips_);
    v->addWidget(buttons);

    connect(sync_, &TimeSync::changed, this, &TimeSyncWindow::refresh);
    refresh();
    resize(560, 640);
}

void TimeSyncWindow::refresh()
{
    using L = ft8::ClockLevel;
    using R = ft8::ClockVerdict::Reason;
    const auto v = sync_->verdict();
    const auto& in = sync_->inputs();
    const Theme t = Theme::make();

    QString head;
    QColor col = t.muted;
    switch (v.level) {
    case L::Unknown: head = tr("Még nincs mérés"); break;
    case L::Ok: head = tr("Az óra rendben"); col = t.ok; break;
    case L::Warn: head = tr("Kis eltérés, érdemes ellenőrizni"); col = t.accent; break;
    case L::Bad: head = tr("Az óra eltér: FT8-hoz javítani kell!"); col = t.bad; break;
    }
    verdict_->setText(head);
    verdict_->setStyleSheet(QString("color: %1").arg(col.name()));

    QString ex;
    if (v.clockErrorMs) {
        const double e = *v.clockErrorMs;
        if (std::fabs(e) < 1)
            ex = tr("A gép órája pontos (1 ms-on belül).");
        else
            ex = (e > 0 ? tr("A gép órája %1 ms-ot siet.") : tr("A gép órája %1 ms-ot késik."))
                     .arg(QString::number(std::fabs(e), 'f', 0));
    } else if (in.dt.count > 0) {
        ex = tr("Óraeltérést nem sikerült mérni, csak a vett jelek DT-je alapján ítélek.");
    }
    if (v.reason == R::Dt)
        ex += (ex.isEmpty() ? "" : " ") +
              tr("A vett jelek DT-je tartósan nagy: lehet, hogy a hangkártya késik, vagy az óra tér el.");
    if (v.reason == R::NotSynced)
        ex += (ex.isEmpty() ? "" : " ") + tr("A rendszer nem szinkronizálja az órát, így az el fog csúszni.");
    explain_->setText(ex);
    explain_->setVisible(!ex.isEmpty());

    daemon_->setText(!in.daemonSynced ? tr("ismeretlen (nincs timedatectl)")
                     : *in.daemonSynced ? tr("igen, NTP-vel szinkronizált")
                                        : tr("NEM szinkronizált"));
    chrony_->setText(in.daemonOffsetMs ? TimeSync::formatMs(-*in.daemonOffsetMs) + " " +
                                             (*in.daemonOffsetMs > 0 ? tr("(késik)") : tr("(siet)"))
                                       : tr("— (nincs chrony)"));
    if (sync_->ntpServer().isEmpty()) {
        ntp_->setText(tr("kikapcsolva (Beállítások → Hálózat)"));
    } else if (in.ntpOffsetMs) {
        const qint64 ago = sync_->ntpTime().secsTo(QDateTime::currentDateTimeUtc());
        const QString when = ago < 60 ? tr("az imént") : tr("%1 perce").arg(ago / 60);
        QString txt = tr("%1: óra %2, oda-vissza %3 ms, stratum %4 (%5)")
                          .arg(sync_->ntpServer(), TimeSync::formatMs(-*in.ntpOffsetMs))
                          .arg(sync_->ntpDelayMs(), 0, 'f', 0)
                          .arg(sync_->ntpStratum())
                          .arg(when);
        if (!sync_->ntpError().isEmpty())
            txt += "\n" + sync_->ntpError();
        ntp_->setText(txt);
    } else {
        ntp_->setText(sync_->ntpError().isEmpty() ? tr("%1: mérés folyamatban…").arg(sync_->ntpServer())
                                                  : sync_->ntpError());
    }

    if (in.dt.count > 0) {
        dtMedian_->setText(QString::asprintf("%+.2f s", in.dt.median));
        dtMean_->setText(QString::asprintf("%+.2f s", in.dt.mean) + "   " +
                         tr("(szórás ±%1 s)").arg(QString::number(in.dt.spread, 'f', 2)));
        dtCount_->setText(tr("%1 dekód, %2 szelet").arg(in.dt.count).arg(sync_->slotHistory().size()));
    } else {
        dtMedian_->setText("—");
        dtMean_->setText("—");
        dtCount_->setText(tr("még nincs dekód"));
    }

    const bool fix = v.level == L::Warn || v.level == L::Bad;
#ifdef Q_OS_WIN
    tips_->setText(fix ? tr("<b>Javítás:</b> Gépház → Idő és nyelv → Dátum és idő → „Szinkronizálás most”, vagy "
                            "rendszergazdai parancssorban: <tt>w32tm /resync</tt>. A Windows ritkán szinkronizál: "
                            "FT8-hoz érdemes egy NTP-kliens (pl. Meinberg NTP). Utána nyomd meg a "
                            "„DT törlése”, majd a „Mérés most” gombot.")
                       : QString());
#else
    tips_->setText(fix ? tr("<b>Javítás:</b> kapcsold be az időszinkront: <tt>sudo timedatectl set-ntp true</tt>. "
                            "chrony esetén azonnali állítás: <tt>sudo chronyc makestep</tt>. Utána nyomd meg a "
                            "„DT törlése”, majd a „Mérés most” gombot.")
                       : QString());
#endif
    tips_->setVisible(fix);
    plot_->update();
}
