#include "SchematicView.hpp"
#include "GatePalette.hpp"
#include "Graph.hpp"

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFontMetricsF>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLineF>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRegularExpression>
#include <QWheelEvent>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

namespace {
const double kW = 58, kH = 38;      // gate symbol size (scene units)
const double kColW = 176;           // column spacing (generous to prevent label collision)
const double kRowH = 92;            // row spacing (generous for top name + bottom timing)
const double kMargin = 40;
const double kLegendH = 26;         // reserved bottom strip for corner legend
const double kPinHit = 11;
const double kGrid = 10.0;

// Industrial light drafting-sheet palette (all >= WCAG AA against #F7F5F0)
const QColor kCanvasBg("#F7F5F0");
const QColor kGridDot("#DDD8CC");
const QColor kGateFill("#FAF9F6");
const QColor kInk("#252722");
const QColor kInkMuted("#5C5E56");
const QColor kAccent("#1D5B8C");    // restrained blueprint steel (selection / input / Z)
const QColor kCritical("#B82924");  // crimson ink (critical path / X)
const QColor kLoop("#A85D00");      // amber ochre (combinational loop)
const QColor kPass("#1B6B46");      // industrial green (1 / output)
const QColor kLow("#4D544C");       // neutral dark slate-olive (0)
const QColor kWireIdle("#7D7F76");

QColor valColor(char v) {
    switch (v) {
        case '1': return kPass;
        case '0': return kLow;
        case 'Z': return kAccent;
        default:  return kCritical;  // X
    }
}

QColor gateBorderColor(int type) {
    switch (type) {
        case GATE_INPUT:  return kAccent;
        case GATE_OUTPUT: return kPass;
        case GATE_DFF:    return QColor("#8C4A08");
        case GATE_TRIBUF: return kAccent;
        default:          return kInk;
    }
}

bool isPort(int type) { return type == GATE_INPUT || type == GATE_OUTPUT; }

int basePinCount(int type) {
    if (type == GATE_INPUT) return 0;
    if (type == GATE_OUTPUT || type == GATE_NOT) return 1;
    return 2;
}

const char* typeKeyword(int type) {
    switch (type) {
        case GATE_NOT:    return "NOT";
        case GATE_AND:    return "AND";
        case GATE_OR:     return "OR";
        case GATE_XOR:    return "XOR";
        case GATE_NAND:   return "NAND";
        case GATE_DFF:    return "DFF";
        case GATE_TRIBUF: return "TRIBUF";
        default:          return "?";
    }
}

double distToSegment(const QPointF& p, const QPointF& a, const QPointF& b) {
    const double dx = b.x() - a.x(), dy = b.y() - a.y();
    const double len2 = dx * dx + dy * dy;
    double t = len2 > 0 ? ((p.x() - a.x()) * dx + (p.y() - a.y()) * dy) / len2 : 0;
    t = qBound(0.0, t, 1.0);
    return QLineF(p, QPointF(a.x() + t * dx, a.y() + t * dy)).length();
}

void drawSymbol(QPainter& p, int type) {
    const double w = kW, h = kH;
    switch (type) {
    case GATE_AND:
    case GATE_NAND: {
        const bool inv = (type == GATE_NAND);
        const double bw = inv ? w - 8 : w;
        QPainterPath path;
        path.moveTo(0, 0);
        path.lineTo(bw - h / 2, 0);
        path.arcTo(QRectF(bw - h, 0, h, h), 90, -180);
        path.lineTo(0, h);
        path.closeSubpath();
        p.drawPath(path);
        if (inv) p.drawEllipse(QPointF(bw + 4, h / 2), 3.6, 3.6);
        break;
    }
    case GATE_OR:
    case GATE_XOR: {
        const bool x = (type == GATE_XOR);
        const double off = x ? 7 : 0, bw = w - off;
        QPainterPath path;
        path.moveTo(off, 0);
        path.quadTo(off + bw * 0.55, 0, w, h / 2);
        path.quadTo(off + bw * 0.55, h, off, h);
        path.quadTo(off + bw * 0.25, h / 2, off, 0);
        path.closeSubpath();
        p.drawPath(path);
        if (x) {
            QPainterPath arc;
            arc.moveTo(0, 0);
            arc.quadTo(bw * 0.25, h / 2, 0, h);
            p.setBrush(Qt::NoBrush);
            p.drawPath(arc);
        }
        break;
    }
    case GATE_NOT: {
        const double bw = w - 8;
        QPolygonF tri;
        tri << QPointF(0, 0) << QPointF(bw, h / 2) << QPointF(0, h);
        p.drawPolygon(tri);
        p.drawEllipse(QPointF(bw + 4, h / 2), 3.6, 3.6);
        break;
    }
    case GATE_INPUT: {
        QPolygonF poly;
        poly << QPointF(0, h * 0.16) << QPointF(w * 0.72, h * 0.16) << QPointF(w, h / 2)
             << QPointF(w * 0.72, h * 0.84) << QPointF(0, h * 0.84);
        p.drawPolygon(poly);
        break;
    }
    case GATE_OUTPUT: {
        QPolygonF poly;
        poly << QPointF(0, h / 2) << QPointF(w * 0.28, h * 0.16) << QPointF(w, h * 0.16)
             << QPointF(w, h * 0.84) << QPointF(w * 0.28, h * 0.84);
        p.drawPolygon(poly);
        break;
    }
    case GATE_DFF: {
        p.drawRect(QRectF(0, 0, w, h));
        QPolygonF clkTri;
        clkTri << QPointF(0, h * 0.62) << QPointF(9, h * 0.74) << QPointF(0, h * 0.86);
        p.drawPolyline(clkTri);
        p.drawText(QRectF(5, h * 0.08, 16, 14), Qt::AlignLeft | Qt::AlignVCenter, "D");
        p.drawText(QRectF(w - 17, h * 0.28, 13, 16), Qt::AlignRight | Qt::AlignVCenter, "Q");
        break;
    }
    case GATE_TRIBUF: {
        QPolygonF tri;
        tri << QPointF(0, 0) << QPointF(w, h / 2) << QPointF(0, h);
        p.drawPolygon(tri);
        p.drawText(QRectF(4, h * 0.50, 22, 14), Qt::AlignLeft | Qt::AlignVCenter, "EN");
        break;
    }
    default:
        p.drawRect(QRectF(0, 0, w, h));
        p.drawText(QRectF(0, 0, w, h), Qt::AlignCenter, QString::fromLatin1(typeKeyword(type)));
        break;
    }
}

QFont makeMonoFont(double pixelSize, bool bold = false) {
    QFont f("IBM Plex Mono");
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    f.setPixelSize(int(pixelSize));
    f.setBold(bold);
    return f;
}

}  // namespace

SchematicView::SchematicView(QWidget* parent)
    : QWidget(parent), endTime_(0), time_(0), hasValues_(false),
      zoom_(1), panX_(0), panY_(0), autoFit_(true),
      mode_(None), selected_(-1), selectedEdge_(-1), wireFrom_(-1), moved_(false),
      hoverOutNode_(-1), hoverInNode_(-1), hoverInPin_(-1),
      dropPreview_(false), dropType_(GATE_AND) {
    setMinimumHeight(180);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setFont(makeMonoFont(11));
}

const SchemNode* SchematicView::selectedNode() const {
    if (selected_ >= 0 && selected_ < nodes_.size())
        return &nodes_[selected_];
    return nullptr;
}

bool SchematicView::selectedHasOutputProbe() const {
    if (selected_ < 0 || selected_ >= nodes_.size()) return false;
    for (int e = 0; e < edges_.size(); e++)
        if (edges_[e].from == selected_ && nodes_[edges_[e].to].type == GATE_OUTPUT)
            return true;
    return false;
}

QPointF SchematicView::snapToGrid(const QPointF& p) {
    return QPointF(std::round(p.x() / kGrid) * kGrid, std::round(p.y() / kGrid) * kGrid);
}

QString SchematicView::inPinLabel(int type, int pin) {
    if (type == GATE_DFF)    return (pin == 0) ? "D" : "CLK";
    if (type == GATE_TRIBUF) return (pin == 0) ? "DATA" : "EN";
    if (type == GATE_OUTPUT) return "OUT";
    if (type == GATE_NOT)    return "IN";
    return QString("in%1").arg(pin);
}

// ---------------------------------------------------------------- data in/out

void SchematicView::setData(const QVector<SchemNode>& nodes, const QVector<SchemEdge>& edges,
                            int endTime) {
    QString prevSelKey;
    if (selected_ >= 0 && selected_ < nodes_.size())
        prevSelKey = nodes_[selected_].name + (nodes_[selected_].type == GATE_OUTPUT ? "$out" : "");

    QVector<SchemNode> pendingOuts;
    QVector<QPointF>   pendingPos;
    for (int i = 0; i < nodes_.size(); i++) {
        if (nodes_[i].type == GATE_OUTPUT && (i >= driver_.size() || driver_[i] < 0)) {
            pendingOuts.append(nodes_[i]);
            pendingPos.append(pos_[i]);
        }
    }

    nodes_ = nodes;
    edges_ = edges;
    endTime_ = endTime;
    time_ = endTime;
    hasValues_ = false;
    for (int i = 0; i < nodes_.size(); i++)
        if (!nodes_[i].times.isEmpty()) { hasValues_ = true; break; }
    selected_ = -1;
    selectedEdge_ = -1;
    mode_ = None;

    layout();
    for (int i = 0; i < nodes_.size(); i++) {
        const QString key = nodes_[i].name + (nodes_[i].type == GATE_OUTPUT ? "$out" : "");
        if (manualPos_.contains(key)) pos_[i] = manualPos_.value(key);
    }

    for (int i = 0; i < pendingOuts.size(); i++) {
        SchemNode s = pendingOuts[i];
        s.id = nodes_.size();
        nodes_.append(s);
        pos_.append(pendingPos[i]);
        driver_.append(-1);
    }

    if (!prevSelKey.isEmpty()) {
        for (int i = 0; i < nodes_.size(); i++) {
            const QString key = nodes_[i].name + (nodes_[i].type == GATE_OUTPUT ? "$out" : "");
            if (key == prevSelKey) { selected_ = i; break; }
        }
    }

    if (autoFit_) fit(); else update();
    emit selectionChanged();
}

void SchematicView::clearData() {
    nodes_.clear();
    edges_.clear();
    pos_.clear();
    driver_.clear();
    manualPos_.clear();
    extraPins_.clear();
    hasValues_ = false;
    selected_ = selectedEdge_ = -1;
    mode_ = None;
    autoFit_ = true;
    update();
    emit selectionChanged();
}

void SchematicView::setTime(int t) {
    if (t == time_) return;
    time_ = t;
    update();
}

void SchematicView::autoLayout() {
    manualPos_.clear();
    layout();
    fit();
}

void SchematicView::layout() {
    const int n = nodes_.size();
    pos_ = QVector<QPointF>(n);
    driver_ = QVector<int>(n, -1);

    QVector<QVector<int> > drivers(n);
    for (int e = 0; e < edges_.size(); e++) {
        drivers[edges_[e].to].append(edges_[e].from);
        if (driver_[edges_[e].to] < 0) driver_[edges_[e].to] = edges_[e].from;
    }

    int maxLevel = 0;
    for (int i = 0; i < n; i++) maxLevel = qMax(maxLevel, nodes_[i].level);
    QVector<QVector<int> > cols(maxLevel + 1);
    for (int i = 0; i < n; i++) cols[nodes_[i].level].append(i);
    int maxRows = 0;
    for (int L = 0; L <= maxLevel; L++) maxRows = qMax(maxRows, int(cols[L].size()));

    QVector<char> placed(n, 0);
    QVector<double> key(n, 0.0);
    for (int L = 0; L <= maxLevel; L++) {
        QVector<int>& col = cols[L];
        for (int k = 0; k < col.size(); k++) {
            const int id = col[k];
            double sum = 0;
            int cnt = 0;
            for (int d = 0; d < drivers[id].size(); d++) {
                const int src = drivers[id][d];
                if (placed[src]) { sum += pos_[src].y(); cnt++; }
            }
            key[id] = cnt ? sum / cnt : 1e9 + id;
        }
        std::sort(col.begin(), col.end(), [&](int a, int b) {
            if (key[a] != key[b]) return key[a] < key[b];
            return a < b;
        });
        const double off = (maxRows - col.size()) / 2.0;
        for (int k = 0; k < col.size(); k++) {
            pos_[col[k]] = snapToGrid(QPointF(L * kColW, (k + off) * kRowH));
            placed[col[k]] = 1;
        }
    }
}

void SchematicView::fit() {
    autoFit_ = true;
    if (pos_.isEmpty()) {
        zoom_ = 1.0;
        panX_ = width() / 2.0;
        panY_ = height() / 2.0;
        update();
        return;
    }
    double minX = pos_[0].x(), minY = pos_[0].y(), maxX = minX, maxY = minY;
    for (int i = 1; i < pos_.size(); i++) {
        minX = qMin(minX, pos_[i].x());
        minY = qMin(minY, pos_[i].y());
        maxX = qMax(maxX, pos_[i].x());
        maxY = qMax(maxY, pos_[i].y());
    }
    // Include generous padding for top net labels, bottom timing labels, and corner legend
    const double padTop = 26.0;
    const double padBot = 26.0;
    const double sceneW = maxX - minX + kW + 2 * kMargin;
    const double sceneH = maxY - minY + kH + padTop + padBot + 2 * kMargin;
    const double availW = qMax(120.0, double(width()));
    const double availH = qMax(100.0, double(height()) - kLegendH);
    zoom_ = qMin(qMin(availW / sceneW, availH / sceneH), 1.35);
    panX_ = (availW - sceneW * zoom_) / 2.0 + (kMargin - minX) * zoom_;
    panY_ = (availH - sceneH * zoom_) / 2.0 + (kMargin + padTop - minY) * zoom_;
    update();
}

void SchematicView::resizeEvent(QResizeEvent*) {
    if (autoFit_) fit();
}

// ---------------------------------------------------------------- geometry

QPointF SchematicView::toScene(const QPointF& s) const {
    return QPointF((s.x() - panX_) / zoom_, (s.y() - panY_) / zoom_);
}

char SchematicView::valueAt(int nodeId, int t) const {
    int id = nodeId;
    if (nodes_[id].type == GATE_OUTPUT && id < driver_.size() && driver_[id] >= 0) id = driver_[id];
    const SchemNode& s = nodes_[id];
    char v = 'X';
    for (int k = 0; k < s.times.size(); k++) {
        if (s.times[k] <= t) v = s.values[k];
        else break;
    }
    return v;
}

QPointF SchematicView::outPin(int id) const {
    return pos_[id] + QPointF(kW, kH / 2);
}

int SchematicView::nodePinCount(int id) const {
    int np = basePinCount(nodes_[id].type);
    for (int e = 0; e < edges_.size(); e++) {
        if (edges_[e].to == id && edges_[e].pin + 1 > np)
            np = edges_[e].pin + 1;
    }
    const int extra = extraPins_.value(nodes_[id].name, 0);
    if (extra > np) np = extra;
    return np;
}

QPointF SchematicView::inPin(int id, int pin) const {
    const int np = nodePinCount(id);
    const double y = (np <= 1) ? kH / 2
                               : kH * (0.20 + 0.60 * double(pin) / double(np - 1));
    return pos_[id] + QPointF(0, y);
}

QVector<QPointF> SchematicView::wirePoints(int e) const {
    const SchemEdge& ed = edges_[e];
    const QPointF a = outPin(ed.from);
    const QPointF b = inPin(ed.to, ed.pin);
    QVector<QPointF> pts;
    if (b.x() > a.x() + 28) {
        // Stagger vertical trunk slightly per driver/pin so parallel wires stay legible
        const double frac = 0.40 + 0.24 * double((ed.from * 3 + ed.pin) % 4) / 3.0;
        const double xm = a.x() + (b.x() - a.x()) * frac;
        pts << a << QPointF(xm, a.y()) << QPointF(xm, b.y()) << b;
    } else {
        const double r = a.x() + 18;
        const double l = b.x() - 18;
        const double ym = (a.y() <= b.y()) ? qMin(a.y(), b.y()) - 38 : qMax(a.y(), b.y()) + 38;
        pts << a << QPointF(r, a.y()) << QPointF(r, ym) << QPointF(l, ym) << QPointF(l, b.y()) << b;
    }
    return pts;
}

int SchematicView::gateAt(const QPointF& s) const {
    for (int i = pos_.size() - 1; i >= 0; i--)
        if (QRectF(pos_[i], QSizeF(kW, kH)).contains(s)) return i;
    return -1;
}

int SchematicView::outPinAt(const QPointF& s) const {
    for (int i = 0; i < nodes_.size(); i++)
        if (nodes_[i].type != GATE_OUTPUT && QLineF(outPin(i), s).length() <= kPinHit) return i;
    return -1;
}

bool SchematicView::inPinAt(const QPointF& s, int& node, int& pin) const {
    for (int i = 0; i < nodes_.size(); i++) {
        const int np = nodePinCount(i);
        for (int k = 0; k < np; k++) {
            if (QLineF(inPin(i, k), s).length() <= kPinHit) {
                node = i;
                pin = k;
                return true;
            }
        }
    }
    return false;
}

int SchematicView::edgeAt(const QPointF& s) const {
    for (int e = edges_.size() - 1; e >= 0; e--) {
        const QVector<QPointF> pts = wirePoints(e);
        for (int k = 0; k + 1 < pts.size(); k++)
            if (distToSegment(s, pts[k], pts[k + 1]) <= 6) return e;
    }
    return -1;
}

// ---------------------------------------------------------------- drag & drop

void SchematicView::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasFormat(GatePalette::mimeType())) {
        dropType_ = e->mimeData()->data(GatePalette::mimeType()).toInt();
        dropPreview_ = true;
        dropScenePos_ = snapToGrid(toScene(e->pos()) - QPointF(kW / 2, kH / 2));
        e->acceptProposedAction();
        update();
    }
}

void SchematicView::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasFormat(GatePalette::mimeType())) {
        dropScenePos_ = snapToGrid(toScene(e->pos()) - QPointF(kW / 2, kH / 2));
        e->acceptProposedAction();
        update();
    }
}

void SchematicView::dragLeaveEvent(QDragLeaveEvent*) {
    dropPreview_ = false;
    update();
}

void SchematicView::dropEvent(QDropEvent* e) {
    dropPreview_ = false;
    if (e->mimeData()->hasFormat(GatePalette::mimeType())) {
        const int type = e->mimeData()->data(GatePalette::mimeType()).toInt();
        const QPointF sceneCenter = snapToGrid(toScene(e->pos()));
        e->acceptProposedAction();
        autoFit_ = false;
        addNode(type, sceneCenter);
    }
    update();
}

void SchematicView::quickAddGate(int gateType) {
    autoFit_ = false;
    QPointF center = toScene(QPointF(width() / 2.0, height() / 2.0));
    for (int tries = 0; tries < 12; tries++) {
        bool overlap = false;
        for (int i = 0; i < pos_.size(); i++) {
            if (QLineF(pos_[i] + QPointF(kW / 2, kH / 2), center).length() < 48) {
                overlap = true;
                break;
            }
        }
        if (!overlap) break;
        center += QPointF(30, 30);
    }
    addNode(gateType, snapToGrid(center));
}

// ---------------------------------------------------------------- mouse / keys

void SchematicView::wheelEvent(QWheelEvent* e) {
    if (e->angleDelta().y() == 0) return;
    autoFit_ = false;
    const double f = e->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    const QPointF a = e->position();
#else
    const QPointF a = e->pos();
#endif
    const QPointF scene = toScene(a);
    zoom_ = qBound(0.15, zoom_ * f, 5.0);
    panX_ = a.x() - scene.x() * zoom_;
    panY_ = a.y() - scene.y() * zoom_;
    update();
    e->accept();
}

void SchematicView::mousePressEvent(QMouseEvent* e) {
    setFocus();
    if (e->button() != Qt::LeftButton) return;
    const QPointF s = toScene(e->pos());
    selectedEdge_ = -1;

    int g = outPinAt(s);
    if (g >= 0) {
        mode_ = Wiring;
        wireFrom_ = g;
        wireEnd_ = s;
        update();
        return;
    }
    g = gateAt(s);
    if (g >= 0) {
        mode_ = Moving;
        selected_ = g;
        grab_ = s - pos_[g];
        moved_ = false;
        update();
        emit selectionChanged();
        return;
    }
    selected_ = -1;
    const int ed = edgeAt(s);
    if (ed >= 0) {
        selectedEdge_ = ed;
        update();
        emit selectionChanged();
        return;
    }
    mode_ = Panning;
    dragStart_ = e->pos();
    dragPan_ = QPointF(panX_, panY_);
    update();
    emit selectionChanged();
}

void SchematicView::mouseMoveEvent(QMouseEvent* e) {
    const QPointF s = toScene(e->pos());
    if (mode_ == Panning) {
        autoFit_ = false;
        panX_ = dragPan_.x() + (e->pos().x() - dragStart_.x());
        panY_ = dragPan_.y() + (e->pos().y() - dragStart_.y());
        update();
        return;
    }
    if (mode_ == Moving && selected_ >= 0) {
        pos_[selected_] = snapToGrid(s - grab_);
        moved_ = true;
        update();
        return;
    }
    if (mode_ == Wiring) {
        wireEnd_ = s;
        int tn = -1, tp = -1;
        hoverInNode_ = inPinAt(s, tn, tp) ? tn : -1;
        hoverInPin_ = tp;
        update();
        return;
    }

    const int oldOut = hoverOutNode_, oldIn = hoverInNode_, oldPin = hoverInPin_;
    hoverOutNode_ = outPinAt(s);
    int tn = -1, tp = -1;
    if (hoverOutNode_ < 0 && inPinAt(s, tn, tp)) {
        hoverInNode_ = tn;
        hoverInPin_ = tp;
    } else {
        hoverInNode_ = -1;
        hoverInPin_ = -1;
    }
    if (hoverOutNode_ >= 0 || hoverInNode_ >= 0) setCursor(Qt::CrossCursor);
    else if (gateAt(s) >= 0) setCursor(Qt::OpenHandCursor);
    else setCursor(Qt::ArrowCursor);

    if (oldOut != hoverOutNode_ || oldIn != hoverInNode_ || oldPin != hoverInPin_)
        update();
}

void SchematicView::mouseReleaseEvent(QMouseEvent*) {
    const Mode m = mode_;
    mode_ = None;
    if (m == Wiring) {
        int t = -1, pin = -1;
        const int from = wireFrom_;
        wireFrom_ = -1;
        hoverInNode_ = -1;
        hoverInPin_ = -1;
        if (inPinAt(wireEnd_, t, pin)) {
            connectPins(from, t, pin);
            return;
        }
    } else if (m == Moving && moved_) {
        freezePositions();
    }
    update();
}

void SchematicView::mouseDoubleClickEvent(QMouseEvent* e) {
    const QPointF s = toScene(e->pos());
    const int g = gateAt(s);
    if (g >= 0) {
        selected_ = g;
        emit selectionChanged();
        if (nodes_[g].type == GATE_INPUT) renameNode(g);
        else if (nodes_[g].type != GATE_OUTPUT) setDelay(g);
        return;
    }
    fit();
}

void SchematicView::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
        deleteSelected();
        return;
    }
    QWidget::keyPressEvent(e);
}

void SchematicView::contextMenuEvent(QContextMenuEvent* e) {
    const QPointF s = toScene(e->pos());
    QMenu menu;

    const int g = gateAt(s);
    if (g >= 0) {
        selected_ = g;
        selectedEdge_ = -1;
        update();
        emit selectionChanged();
        const int type = nodes_[g].type;

        QAction* aRename = nullptr;
        QAction* aDelay = nullptr;
        QAction* aAddPin = nullptr;
        QAction* aOut = nullptr;
        QAction* aDelete = nullptr;
        QHash<QAction*, int> typeActions;

        if (type != GATE_OUTPUT) aRename = menu.addAction("Rename...");
        if (!isPort(type)) aDelay = menu.addAction("Set delay...");
        if (type == GATE_AND || type == GATE_OR || type == GATE_XOR || type == GATE_NAND) {
            aAddPin = menu.addAction("Add input pin");
            QMenu* tm = menu.addMenu("Change type");
            const int types[4] = {GATE_AND, GATE_OR, GATE_XOR, GATE_NAND};
            for (int i = 0; i < 4; i++) {
                QAction* a = tm->addAction(typeKeyword(types[i]));
                a->setEnabled(types[i] != type);
                typeActions.insert(a, types[i]);
            }
        }
        if (type != GATE_OUTPUT) {
            bool hasOut = false;
            for (int k = 0; k < edges_.size(); k++)
                if (edges_[k].from == g && nodes_[edges_[k].to].type == GATE_OUTPUT) hasOut = true;
            aOut = menu.addAction(hasOut ? "Remove output probe" : "Mark as output");
        }
        menu.addSeparator();
        aDelete = menu.addAction(type == GATE_OUTPUT ? "Delete output probe" : "Delete gate");

        QAction* c = menu.exec(e->globalPos());
        if (!c) return;
        if (c == aRename) renameNode(g);
        else if (c == aDelay) setDelay(g);
        else if (c == aAddPin) addPinToSelected();
        else if (c == aOut) toggleOutput(g);
        else if (c == aDelete) deleteNode(g);
        else if (typeActions.contains(c)) changeType(g, typeActions.value(c));
        return;
    }

    const int ed = edgeAt(s);
    if (ed >= 0) {
        selectedEdge_ = ed;
        selected_ = -1;
        update();
        emit selectionChanged();
        QAction* aDel = menu.addAction("Delete wire");
        if (menu.exec(e->globalPos()) == aDel) deleteEdge(ed);
        return;
    }

    QHash<QAction*, int> addActions;
    QMenu* am = menu.addMenu("Add component");
    const int types[9] = {GATE_INPUT, GATE_OUTPUT, GATE_AND, GATE_OR, GATE_XOR, GATE_NAND, GATE_NOT, GATE_DFF, GATE_TRIBUF};
    const char* labels[9] = {"INPUT", "OUTPUT", "AND", "OR", "XOR", "NAND", "NOT", "DFF", "TRIBUF"};
    for (int i = 0; i < 9; i++) addActions.insert(am->addAction(labels[i]), types[i]);
    menu.addSeparator();
    QAction* aAuto = menu.addAction("Auto layout");
    QAction* aFit = menu.addAction("Fit to canvas");

    QAction* c = menu.exec(e->globalPos());
    if (!c) return;
    if (c == aAuto) autoLayout();
    else if (c == aFit) fit();
    else if (addActions.contains(c)) addNode(addActions.value(c), snapToGrid(s));
}

// ---------------------------------------------------------------- inspector slots

void SchematicView::editSelectedRename() {
    if (selected_ >= 0 && selected_ < nodes_.size() && nodes_[selected_].type != GATE_OUTPUT)
        renameNode(selected_);
}

void SchematicView::editSelectedDelay() {
    if (selected_ >= 0 && selected_ < nodes_.size() && !isPort(nodes_[selected_].type))
        setDelay(selected_);
}

void SchematicView::changeSelectedType(int newType) {
    if (selected_ >= 0 && selected_ < nodes_.size())
        changeType(selected_, newType);
}

void SchematicView::toggleSelectedOutput() {
    if (selected_ >= 0 && selected_ < nodes_.size() && nodes_[selected_].type != GATE_OUTPUT)
        toggleOutput(selected_);
}

void SchematicView::addPinToSelected() {
    if (selected_ < 0 || selected_ >= nodes_.size()) return;
    const int t = nodes_[selected_].type;
    if (t != GATE_AND && t != GATE_OR && t != GATE_XOR && t != GATE_NAND) return;
    const int cur = nodePinCount(selected_);
    extraPins_.insert(nodes_[selected_].name, cur + 1);
    update();
}

void SchematicView::deleteSelected() {
    if (selectedEdge_ >= 0) { deleteEdge(selectedEdge_); return; }
    if (selected_ >= 0)     { deleteNode(selected_);     return; }
}

// ---------------------------------------------------------------- editing

void SchematicView::rebuildDrivers() {
    driver_ = QVector<int>(nodes_.size(), -1);
    for (int e = 0; e < edges_.size(); e++)
        if (driver_[edges_[e].to] < 0) driver_[edges_[e].to] = edges_[e].from;
}

void SchematicView::refreshOutputNames() {
    rebuildDrivers();
    for (int i = 0; i < nodes_.size(); i++)
        if (nodes_[i].type == GATE_OUTPUT && driver_[i] >= 0)
            nodes_[i].name = nodes_[driver_[i]].name;
}

void SchematicView::clearSimData() {
    for (int i = 0; i < nodes_.size(); i++) {
        nodes_[i].times.clear();
        nodes_[i].values.clear();
        nodes_[i].arrival = -1;
        nodes_[i].onCritical = false;
        nodes_[i].onLoop = false;
    }
    for (int e = 0; e < edges_.size(); e++) {
        edges_[e].critical = false;
        edges_[e].loop = false;
    }
    hasValues_ = false;
}

void SchematicView::freezePositions() {
    for (int i = 0; i < nodes_.size(); i++) {
        const QString key = nodes_[i].name + (nodes_[i].type == GATE_OUTPUT ? "$out" : "");
        manualPos_.insert(key, pos_[i]);
    }
}

void SchematicView::commitEdit() {
    refreshOutputNames();
    clearSimData();
    freezePositions();
    selectedEdge_ = -1;
    update();
    emit selectionChanged();
    emit netlistEdited(generateNetlist());
}

QString SchematicView::generateNetlist() const {
    QStringList inputs, outputs, gates;
    for (int i = 0; i < nodes_.size(); i++) {
        const SchemNode& n = nodes_[i];
        if (n.type == GATE_INPUT) {
            inputs << n.name;
        } else if (n.type == GATE_OUTPUT) {
            if (i < driver_.size() && driver_[i] >= 0) outputs << nodes_[driver_[i]].name;
        } else {
            QString line = QString("%1 %2 %3").arg(typeKeyword(n.type)).arg(n.name).arg(n.delay);
            const int np = nodePinCount(i);
            for (int p = 0; p < np; p++) {
                int src = -1;
                for (int e = 0; e < edges_.size(); e++)
                    if (edges_[e].to == i && edges_[e].pin == p) { src = edges_[e].from; break; }
                if (src < 0) break;
                line += " " + nodes_[src].name;
            }
            gates << line;
        }
    }
    QString text = "# Generated from schematic editor\n";
    if (!inputs.isEmpty())  text += "INPUT  " + inputs.join(" ") + "\n";
    if (!outputs.isEmpty()) text += "OUTPUT " + outputs.join(" ") + "\n";
    text += "\n" + gates.join("\n") + "\n";
    return text;
}

QString SchematicView::uniqueName(const QString& prefix) const {
    for (int k = 1;; k++) {
        const QString name = prefix + QString::number(k);
        bool used = false;
        for (int i = 0; i < nodes_.size(); i++)
            if (nodes_[i].type != GATE_OUTPUT && nodes_[i].name == name) { used = true; break; }
        if (!used) return name;
    }
}

void SchematicView::addNode(int type, const QPointF& scenePos) {
    SchemNode s;
    s.id = nodes_.size();
    s.type = type;
    s.delay = isPort(type) ? 0 : 1;
    if (type == GATE_INPUT)       s.name = uniqueName("in");
    else if (type == GATE_OUTPUT) s.name = uniqueName("out");
    else if (type == GATE_DFF)    s.name = uniqueName("q");
    else                          s.name = uniqueName("g");

    nodes_.append(s);
    pos_.append(snapToGrid(scenePos - QPointF(kW / 2, kH / 2)));
    driver_.append(-1);
    selected_ = s.id;
    selectedEdge_ = -1;

    if (type == GATE_OUTPUT) {
        freezePositions();
        update();
        emit selectionChanged();
        return;
    }
    commitEdit();
}

void SchematicView::deleteNode(int id) {
    if (id < 0 || id >= nodes_.size()) return;
    const int n = nodes_.size();
    QVector<char> kill(n, 0);
    kill[id] = 1;
    for (int e = 0; e < edges_.size(); e++)
        if (edges_[e].from == id && nodes_[edges_[e].to].type == GATE_OUTPUT) kill[edges_[e].to] = 1;

    QVector<int> remap(n, -1);
    int cnt = 0;
    for (int i = 0; i < n; i++)
        if (!kill[i]) remap[i] = cnt++;

    QVector<SchemNode> nn;
    QVector<QPointF> np;
    for (int i = 0; i < n; i++) {
        if (remap[i] < 0) continue;
        SchemNode s = nodes_[i];
        s.id = remap[i];
        nn.append(s);
        np.append(pos_[i]);
    }
    QVector<SchemEdge> ne;
    for (int e = 0; e < edges_.size(); e++) {
        SchemEdge ed = edges_[e];
        if (remap[ed.from] < 0 || remap[ed.to] < 0) continue;
        ed.from = remap[ed.from];
        ed.to = remap[ed.to];
        ne.append(ed);
    }
    nodes_ = nn;
    pos_ = np;
    edges_ = ne;
    selected_ = -1;
    commitEdit();
}

void SchematicView::deleteEdge(int e) {
    if (e < 0 || e >= edges_.size()) return;
    edges_.remove(e);
    commitEdit();
}

void SchematicView::connectPins(int from, int to, int pin) {
    if (from < 0 || to < 0 || from >= nodes_.size() || to >= nodes_.size()) return;
    if (nodes_[from].type == GATE_OUTPUT) return;
    if (pin >= nodePinCount(to)) return;
    for (int e = edges_.size() - 1; e >= 0; e--)
        if (edges_[e].to == to && edges_[e].pin == pin) edges_.remove(e);
    SchemEdge ed;
    ed.from = from;
    ed.to = to;
    ed.pin = pin;
    edges_.append(ed);
    commitEdit();
}

void SchematicView::renameNode(int id) {
    const QString old = nodes_[id].name;
    bool ok = false;
    const QString nn = QInputDialog::getText(this, "Rename net",
        "New name (letters, digits, underscore; max 27 chars):",
        QLineEdit::Normal, old, &ok).trimmed();
    if (!ok || nn == old) return;
    static const QRegularExpression re("^[A-Za-z_][A-Za-z0-9_]{0,26}$");
    if (!re.match(nn).hasMatch()) {
        QMessageBox::warning(this, "Rename", "Invalid net name: " + nn);
        return;
    }
    for (int i = 0; i < nodes_.size(); i++) {
        if (i != id && nodes_[i].type != GATE_OUTPUT && nodes_[i].name == nn) {
            QMessageBox::warning(this, "Rename", "A gate named " + nn + " already exists.");
            return;
        }
    }
    if (extraPins_.contains(old))
        extraPins_.insert(nn, extraPins_.take(old));
    nodes_[id].name = nn;
    emit nodeRenamed(old, nn);
    commitEdit();
}

void SchematicView::setDelay(int id) {
    bool ok = false;
    const int d = QInputDialog::getInt(this, "Propagation delay",
        "Delay for " + nodes_[id].name + " (ns):", nodes_[id].delay, 0, 1000, 1, &ok);
    if (!ok || d == nodes_[id].delay) return;
    nodes_[id].delay = d;
    commitEdit();
}

void SchematicView::changeType(int id, int newType) {
    if (nodes_[id].type == newType) return;
    nodes_[id].type = newType;
    commitEdit();
}

void SchematicView::toggleOutput(int id) {
    for (int e = 0; e < edges_.size(); e++) {
        if (edges_[e].from == id && nodes_[edges_[e].to].type == GATE_OUTPUT) {
            deleteNode(edges_[e].to);
            return;
        }
    }
    SchemNode s;
    s.id = nodes_.size();
    s.type = GATE_OUTPUT;
    s.name = nodes_[id].name;
    s.delay = 0;
    nodes_.append(s);
    pos_.append(snapToGrid(pos_[id] + QPointF(kColW * 0.85, 0)));
    SchemEdge ed;
    ed.from = id;
    ed.to = s.id;
    ed.pin = 0;
    edges_.append(ed);
    commitEdit();
}

// ---------------------------------------------------------------- painting

void SchematicView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), kCanvasBg);

    // ---- subtle drafting-sheet dot grid ----
    {
        const double step = (zoom_ < 0.45) ? 40.0 : 20.0;
        const QPointF tl = toScene(QPointF(0, 0));
        const QPointF br = toScene(QPointF(width(), height()));
        const double x0 = std::floor(tl.x() / step) * step;
        const double y0 = std::floor(tl.y() / step) * step;
        p.setPen(QPen(kGridDot, 1.3));
        for (double x = x0; x <= br.x(); x += step) {
            const double sx = x * zoom_ + panX_;
            for (double y = y0; y <= br.y(); y += step) {
                const double sy = y * zoom_ + panY_;
                p.drawPoint(QPointF(sx, sy));
            }
        }
    }

    if (nodes_.isEmpty() && !dropPreview_) {
        p.setPen(kInkMuted);
        QFont ef("IBM Plex Sans");
        ef.setPointSize(11);
        p.setFont(ef);
        p.drawText(rect(), Qt::AlignCenter,
                   "Drag components from the sidebar onto this sheet, or select a circuit preset.");
        return;
    }

    p.save();
    p.translate(panX_, panY_);
    p.scale(zoom_, zoom_);

    const QFont fLabel = makeMonoFont(11, true);
    const QFont fMeta  = makeMonoFont(10, false);
    const QFont fPin   = makeMonoFont(9, false);
    const QFontMetricsF fmLabel(fLabel);
    const QFontMetricsF fmMeta(fMeta);

    // ---- wires ----
    for (int e = 0; e < edges_.size(); e++) {
        const SchemEdge& ed = edges_[e];
        const QVector<QPointF> pts = wirePoints(e);
        QPainterPath wire;
        wire.moveTo(pts[0]);
        for (int k = 1; k < pts.size(); k++) wire.lineTo(pts[k]);

        p.setBrush(Qt::NoBrush);
        if (e == selectedEdge_) {
            p.setPen(QPen(kAccent, 4.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            p.drawPath(wire);
        } else if (ed.loop) {
            p.setPen(QPen(kLoop, 2.2, Qt::DashLine, Qt::FlatCap, Qt::MiterJoin));
            p.drawPath(wire);
        } else if (ed.critical) {
            p.setPen(QPen(kCritical, 2.4, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
            p.drawPath(wire);
        } else {
            const char v = hasValues_ ? valueAt(ed.from, time_) : '?';
            const QColor c = hasValues_ ? valColor(v) : kWireIdle;
            const Qt::PenStyle st = (hasValues_ && v == 'Z') ? Qt::DashLine : Qt::SolidLine;
            p.setPen(QPen(c, 1.6, st, Qt::FlatCap, Qt::MiterJoin));
            p.drawPath(wire);
        }
    }

    // ---- gates ----
    for (int id = 0; id < nodes_.size(); id++) {
        const SchemNode& s = nodes_[id];
        p.save();
        p.translate(pos_[id]);

        const bool unconnectedOut = (s.type == GATE_OUTPUT && (id >= driver_.size() || driver_[id] < 0));
        QColor outline = gateBorderColor(s.type);
        double lw = 1.5;
        if (s.onLoop)          { outline = kLoop;     lw = 2.2; }
        else if (s.onCritical) { outline = kCritical; lw = 2.2; }

        p.setFont(fPin);
        p.setPen(QPen(outline, lw, unconnectedOut ? Qt::DashLine : Qt::SolidLine));
        p.setBrush(kGateFill);
        drawSymbol(p, s.type);

        // Port live logic value inside badge
        if (isPort(s.type) && hasValues_ && !unconnectedOut) {
            const char v = valueAt(id, time_);
            p.setFont(fLabel);
            p.setPen(valColor(v));
            p.drawText(QRectF(0, 0, kW, kH), Qt::AlignCenter, QString(QChar(v)));
        }

        // Net name above with crisp drafting-paper cutout so wires never collide with text
        if (zoom_ >= 0.35) {
            p.setFont(fLabel);
            const double tw = fmLabel.horizontalAdvance(s.name) + 6.0;
            const QRectF nameRect((kW - tw) / 2.0, -17.0, tw, 14.0);
            p.fillRect(nameRect, kCanvasBg);
            p.setPen(s.onCritical ? kCritical : kInk);
            p.drawText(nameRect, Qt::AlignCenter, s.name);
        }

        // Delay & arrival below (hidden when zoomed way out on huge circuits to avoid crowding)
        if (zoom_ >= 0.55 && (!isPort(s.type) || s.onCritical)) {
            QString info;
            if (!isPort(s.type)) info = QString("%1ns").arg(s.delay);
            if (s.arrival >= 0) info += (info.isEmpty() ? "@" : " @") + QString::number(s.arrival);
            if (!info.isEmpty()) {
                p.setFont(fMeta);
                const double tw = fmMeta.horizontalAdvance(info) + 6.0;
                const QRectF infoRect((kW - tw) / 2.0, kH + 3.0, tw, 13.0);
                p.fillRect(infoRect, kCanvasBg);
                p.setPen(s.onCritical ? kCritical : kInkMuted);
                p.drawText(infoRect, Qt::AlignCenter, info);
            }
        }
        p.restore();
    }

    // ---- pins ----
    p.setFont(fPin);
    for (int id = 0; id < nodes_.size(); id++) {
        const int np = nodePinCount(id);
        for (int k = 0; k < np; k++) {
            const bool hov = (hoverInNode_ == id && hoverInPin_ == k);
            const QPointF pt = inPin(id, k);
            p.setPen(QPen(hov ? kAccent : kInkMuted, hov ? 1.8 : 1.1));
            p.setBrush(hov ? kAccent : kGateFill);
            p.drawEllipse(pt, hov ? 4.8 : 2.8, hov ? 4.8 : 2.8);
            if (hov) {
                const QString lbl = inPinLabel(nodes_[id].type, k);
                const QRectF r(pt.x() - 38, pt.y() - 8, 32, 16);
                p.fillRect(r, kCanvasBg);
                p.setPen(kAccent);
                p.drawText(r, Qt::AlignRight | Qt::AlignVCenter, lbl);
            }
        }
        if (nodes_[id].type != GATE_OUTPUT) {
            const bool hov = (hoverOutNode_ == id);
            const QPointF pt = outPin(id);
            p.setPen(QPen(hov ? kAccent : kInk, hov ? 1.8 : 1.1));
            p.setBrush(hov ? kAccent : kInk);
            p.drawEllipse(pt, hov ? 4.8 : 2.8, hov ? 4.8 : 2.8);
        }
    }

    // ---- selection outline ----
    if (selected_ >= 0 && selected_ < pos_.size()) {
        p.setPen(QPen(kAccent, 1.4, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(pos_[selected_] - QPointF(6, 6), QSizeF(kW + 12, kH + 12)));
    }

    // ---- active wire preview ----
    if (mode_ == Wiring && wireFrom_ >= 0) {
        p.setPen(QPen(kAccent, 1.8, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawLine(outPin(wireFrom_), wireEnd_);
        if (hoverInNode_ >= 0 && hoverInPin_ >= 0) {
            p.setPen(QPen(kAccent, 1.8));
            p.drawEllipse(inPin(hoverInNode_, hoverInPin_), 6.5, 6.5);
        }
    }

    // ---- drag-and-drop ghost preview ----
    if (dropPreview_) {
        p.save();
        p.translate(dropScenePos_);
        p.setPen(QPen(kAccent, 1.6, Qt::DashLine));
        p.setBrush(QColor(29, 91, 140, 22));
        drawSymbol(p, dropType_);
        p.restore();
    }

    p.restore();

    // ---- integrated canvas-corner legend (no pill, no box, directly on drafting sheet) ----
    {
        const double y = height() - 12.0;
        double x = 12.0;
        QFont lf = makeMonoFont(10, false);
        p.setFont(lf);
        const QFontMetricsF fm(lf);

        auto drawItem = [&](const QColor& c, Qt::PenStyle style, const QString& text) {
            p.setPen(QPen(c, 2.0, style));
            p.drawLine(QPointF(x, y - 3.5), QPointF(x + 12, y - 3.5));
            x += 16;
            p.setPen(kInkMuted);
            p.drawText(QPointF(x, y), text);
            x += fm.horizontalAdvance(text) + 14;
        };

        drawItem(kCritical, Qt::SolidLine, "Critical path");
        drawItem(kLoop,     Qt::DashLine,  "Loop");
        drawItem(kPass,     Qt::SolidLine, "1");
        drawItem(kLow,      Qt::SolidLine, "0");
        drawItem(kCritical, Qt::SolidLine, "X");
        drawItem(kAccent,   Qt::DashLine,  "Z");

        if (hasValues_) {
            const QString tLabel = QString("t = %1 ns").arg(time_);
            const double tw = fm.horizontalAdvance(tLabel);
            if (x + tw + 16 < width()) {
                p.setPen(kInk);
                p.drawText(QPointF(width() - tw - 12.0, y), tLabel);
            }
        }
    }
}
