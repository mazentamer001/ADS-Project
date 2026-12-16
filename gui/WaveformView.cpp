#include "WaveformView.hpp"

#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QtGlobal>
#include <cmath>

namespace {
const int kNameW = 160;   // signal-name gutter width
const int kTopH  = 26;    // time axis height
const int kRowH  = 30;    // compact industrial row height

// Industrial light drafting-sheet waveform palette (WCAG AA on #FAF9F6)
const QColor kWaveBg("#FAF9F6");
const QColor kWaveAlt("#F3F0E9");
const QColor kHeaderBg("#ECE9E1");
const QColor kGutterBg("#F1EFE9");
const QColor kHairline("#D4CFC4");
const QColor kGridLine("#E6E2D8");
const QColor kInk("#252722");
const QColor kInkMuted("#5C5E56");
const QColor kAccent("#1D5B8C");     // cursor / Z / input bar
const QColor kHigh("#1B6B46");       // logic 1 / output bar
const QColor kLow("#4D544C");        // logic 0
const QColor kUnknown("#B82924");    // logic X
const QColor kGlitch("#A85D00");     // glitch warning marker

QColor colorOf(char v) {
    switch (v) {
        case '1': return kHigh;
        case '0': return kLow;
        case 'Z': return kAccent;
        default:  return kUnknown;   // X
    }
}

QFont makeMonoFont(int pt, bool bold = false) {
    QFont f("IBM Plex Mono");
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    f.setPointSize(pt);
    f.setBold(bold);
    return f;
}
}  // namespace

WaveformView::WaveformView(QWidget* parent)
    : QWidget(parent), endTime_(0), t0_(0), scale_(1), autoFit_(true),
      hasCursor_(false), cursorT_(0), dragging_(false), dragX_(0), dragT0_(0) {
    setMouseTracking(true);
    setMinimumHeight(kTopH + kRowH);
    setFont(makeMonoFont(10));
}

void WaveformView::setData(const QVector<WaveSignal>& waves,
                           const QVector<WaveGlitch>& glitches,
                           int endTime) {
    waves_ = waves;
    glitches_ = glitches;
    endTime_ = endTime;
    setMinimumHeight(kTopH + qMax(1, waves_.size()) * kRowH + 4);
    zoomFit();
}

void WaveformView::clearData() {
    waves_.clear();
    glitches_.clear();
    endTime_ = 0;
    hasCursor_ = false;
    setMinimumHeight(kTopH + kRowH);
    update();
}

void WaveformView::setCursorTime(int t) {
    hasCursor_ = !waves_.isEmpty();
    cursorT_ = qBound(0, t, qMax(0, endTime_));
    update();
}

double WaveformView::xOf(double t) const { return kNameW + (t - t0_) * scale_; }
double WaveformView::tOf(double x) const { return t0_ + (x - kNameW) / scale_; }

void WaveformView::zoomFit() {
    autoFit_ = true;
    const double w = qMax(50, width() - kNameW - 20);
    scale_ = (endTime_ > 0) ? w / (endTime_ * 1.04) : 1.0;
    t0_ = 0;
    update();
}

void WaveformView::zoomAround(double factor, double anchorX) {
    autoFit_ = false;
    const double tm = tOf(anchorX);
    scale_ = qBound(0.02, scale_ * factor, 5000.0);
    t0_ = tm - (anchorX - kNameW) / scale_;
    update();
}

void WaveformView::zoomIn()  { zoomAround(1.5, kNameW + (width() - kNameW) / 2.0); }
void WaveformView::zoomOut() { zoomAround(1.0 / 1.5, kNameW + (width() - kNameW) / 2.0); }

void WaveformView::resizeEvent(QResizeEvent*) {
    if (autoFit_) zoomFit();
}

void WaveformView::wheelEvent(QWheelEvent* e) {
    if (e->angleDelta().y() == 0) return;
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    const double px = e->position().x();
#else
    const double px = e->pos().x();
#endif
    zoomAround(e->angleDelta().y() > 0 ? 1.25 : 0.8, px);
    e->accept();
}

void WaveformView::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && e->pos().x() >= kNameW) {
        dragging_ = true;
        dragX_ = e->pos().x();
        dragT0_ = t0_;
    }
}

void WaveformView::mouseMoveEvent(QMouseEvent* e) {
    if (dragging_) {
        autoFit_ = false;
        t0_ = dragT0_ - (e->pos().x() - dragX_) / scale_;
    }
    hasCursor_ = !waves_.isEmpty() && e->pos().x() >= kNameW;
    cursorT_ = qMax(0, int(std::lround(tOf(e->pos().x()))));
    update();
    if (hasCursor_) emit cursorTimeChanged(cursorT_);
}

void WaveformView::mouseReleaseEvent(QMouseEvent*) { dragging_ = false; }

void WaveformView::leaveEvent(QEvent*) {
    update();
}

char WaveformView::valueAt(const WaveSignal& s, int t) {
    char v = 'X';
    for (int k = 0; k < s.times.size(); k++) {
        if (s.times[k] <= t) v = s.values[k];
        else break;
    }
    return v;
}

void WaveformView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(rect(), kWaveBg);

    const QFont axisFont = makeMonoFont(9);
    const QFont nameFont = makeMonoFont(10);
    const QFont valFont  = makeMonoFont(10, true);

    // ---- wave area ----
    p.save();
    p.setClipRect(kNameW, 0, width() - kNameW, height());

    p.fillRect(kNameW, 0, width() - kNameW, kTopH, kHeaderBg);

    for (int i = 0; i < waves_.size(); i++) {
        const int y0 = kTopH + i * kRowH;
        if (i % 2 == 1)
            p.fillRect(kNameW, y0, width() - kNameW, kRowH, kWaveAlt);
    }

    // Time axis ticks & vertical gridlines
    static const double mult[3] = {1, 2, 5};
    double base = 1;
    int mi = 0;
    double step = 1;
    while (step * scale_ < 68) {
        if (++mi == 3) { mi = 0; base *= 10; }
        step = base * mult[mi];
    }
    const double tEnd = tOf(width());
    double tick = std::floor(qMax(0.0, t0_) / step) * step;
    p.setFont(axisFont);
    for (; tick <= tEnd; tick += step) {
        const int x = qRound(xOf(tick));
        p.setPen(kGridLine);
        p.drawLine(x, kTopH, x, height());
        p.setPen(kInkMuted);
        p.drawText(x + 4, 17, QString::number(tick, 'f', 0) + "ns");
    }
    p.setPen(kHairline);
    p.drawLine(kNameW, kTopH, width(), kTopH);

    // Glitch hazard bands
    for (int g = 0; g < glitches_.size(); g++) {
        const WaveGlitch& wg = glitches_[g];
        if (wg.waveIndex < 0 || wg.waveIndex >= waves_.size()) continue;
        const int y0 = kTopH + wg.waveIndex * kRowH;
        const double xs = xOf(wg.startTime);
        const double xe = qMax(xOf(wg.endTime), xs + 5.0);
        if (xe < kNameW || xs > width()) continue;
        p.fillRect(QRectF(xs - 1, y0 + 1, (xe - xs) + 2, kRowH - 2), QColor("#F5E2B8"));
        p.setPen(QPen(kGlitch, 2));
        p.drawLine(QPointF(xs - 1, y0 + 2), QPointF(xe + 1, y0 + 2));
    }

    // Signal traces
    for (int i = 0; i < waves_.size(); i++) {
        const WaveSignal& s = waves_[i];
        const int y0 = kTopH + i * kRowH;
        const int hi = y0 + 6, lo = y0 + kRowH - 6, mid = (hi + lo) / 2;
        p.setPen(kGridLine);
        p.drawLine(kNameW, y0 + kRowH, width(), y0 + kRowH);

        QVector<int> ts;
        QVector<char> vs;
        ts.append(0);
        vs.append('X');
        for (int k = 0; k < s.times.size(); k++) {
            ts.append(s.times[k]);
            vs.append(s.values[k]);
        }

        double prevY = -1;
        for (int k = 0; k < ts.size(); k++) {
            const double xs = xOf(ts[k]);
            double xe = xOf(k + 1 < ts.size() ? ts[k + 1] : endTime_);
            if (xe < xs) xe = xs;
            const char v = vs[k];
            const double y = (v == '1') ? hi : (v == '0') ? lo : mid;

            if (xe >= kNameW && xs <= width()) {
                if (v == '1') {
                    p.fillRect(QRectF(xs, hi, xe - xs, lo - hi), QColor(27, 107, 70, 22));
                }
                const QColor c = colorOf(v);
                p.setPen(QPen(c, (v == '1') ? 1.8 : 1.5));
                if (prevY >= 0 && prevY != y) p.drawLine(QPointF(xs, prevY), QPointF(xs, y));
                if (v == 'X') {
                    p.fillRect(QRectF(xs, hi, xe - xs, lo - hi), QColor(184, 41, 36, 26));
                    p.drawLine(QPointF(xs, hi), QPointF(xe, hi));
                    p.drawLine(QPointF(xs, lo), QPointF(xe, lo));
                } else if (v == 'Z') {
                    p.setPen(QPen(c, 1.6, Qt::DashLine));
                    p.drawLine(QPointF(xs, mid), QPointF(xe, mid));
                } else {
                    p.drawLine(QPointF(xs, y), QPointF(xe, y));
                }
            }
            prevY = y;
        }
    }

    // Cursor hairline + square time flag in header
    if (hasCursor_) {
        const int x = qRound(xOf(cursorT_));
        p.setPen(QPen(kAccent, 1));
        p.drawLine(x, kTopH, x, height());

        const QString tag = QString("%1ns").arg(cursorT_);
        const int tw = qMax(36, tag.length() * 7 + 8);
        const QRect tagRect(x - tw / 2, 4, tw, kTopH - 8);
        p.fillRect(tagRect, kAccent);
        p.setFont(makeMonoFont(9, true));
        p.setPen(Qt::white);
        p.drawText(tagRect, Qt::AlignCenter, tag);
    }
    p.restore();

    // ---- signal-name gutter ----
    p.fillRect(0, 0, kNameW, height(), kGutterBg);
    p.fillRect(0, 0, kNameW, kTopH, kHeaderBg);
    p.setPen(kHairline);
    p.drawLine(kNameW - 1, 0, kNameW - 1, height());
    p.drawLine(0, kTopH, kNameW, kTopH);

    QFont hf("IBM Plex Sans");
    hf.setPointSize(10);
    hf.setBold(true);
    p.setFont(hf);
    p.setPen(kInkMuted);
    p.drawText(QRect(10, 0, kNameW - 16, kTopH), Qt::AlignVCenter | Qt::AlignLeft, "Signal");

    for (int i = 0; i < waves_.size(); i++) {
        const WaveSignal& s = waves_[i];
        const int y0 = kTopH + i * kRowH;
        p.setPen(kGridLine);
        p.drawLine(0, y0 + kRowH, kNameW - 1, y0 + kRowH);

        // 3px semantic bar on left edge: steel = input, green = output, muted = internal
        const QColor bar = (s.kind == 0) ? kAccent
                         : (s.kind == 1) ? kHigh
                                         : QColor("#B4B0A4");
        p.fillRect(0, y0 + 4, 3, kRowH - 8, bar);

        p.setFont(nameFont);
        p.setPen(s.kind == 1 ? kInk : kInkMuted);
        p.drawText(QRect(10, y0, kNameW - 36, kRowH), Qt::AlignVCenter | Qt::AlignLeft, s.name);

        if (hasCursor_) {
            const char v = valueAt(s, cursorT_);
            p.setFont(valFont);
            p.setPen(colorOf(v));
            p.drawText(QRect(kNameW - 26, y0, 18, kRowH), Qt::AlignCenter, QString(QChar(v)));
        }
    }

    if (waves_.isEmpty()) {
        QFont ef("IBM Plex Sans");
        ef.setPointSize(11);
        p.setFont(ef);
        p.setPen(kInkMuted);
        p.drawText(QRect(kNameW + 16, kTopH, width() - kNameW - 32, height() - kTopH),
                   Qt::AlignCenter,
                   "No waveform data. Select a preset circuit or add stimulus events, then click Run simulation.");
    }
}
