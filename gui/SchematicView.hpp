// =============================================================================
// SchematicView.hpp -- Modern drag-and-drop interactive circuit schematic.
//   Drag components from GatePalette onto the canvas, snap to grid, drag from
//   right pin to left pin to wire, hover pins for tooltips, double-click gates
//   to edit, right-click for menu, Del to remove.
// =============================================================================
#ifndef SCHEMATICVIEW_HPP
#define SCHEMATICVIEW_HPP

#include "SimRunner.hpp"
#include <QHash>
#include <QPointF>
#include <QString>
#include <QWidget>

class SchematicView : public QWidget {
    Q_OBJECT
public:
    explicit SchematicView(QWidget* parent = nullptr);

    void setData(const QVector<SchemNode>& nodes, const QVector<SchemEdge>& edges, int endTime);
    void clearData();

    int selectedNodeId() const { return selected_; }
    const SchemNode* selectedNode() const;
    bool selectedHasOutputProbe() const;

signals:
    void netlistEdited(const QString& netlistText);
    void nodeRenamed(const QString& oldName, const QString& newName);
    void selectionChanged();

public slots:
    void setTime(int t);
    void fit();
    void autoLayout();
    void quickAddGate(int gateType);
    void editSelectedRename();
    void editSelectedDelay();
    void changeSelectedType(int newType);
    void toggleSelectedOutput();
    void addPinToSelected();
    void deleteSelected();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void wheelEvent(QWheelEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dragLeaveEvent(QDragLeaveEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    enum Mode { None, Panning, Moving, Wiring };

    // view helpers
    void layout();
    char valueAt(int nodeId, int t) const;
    QPointF outPin(int id) const;
    QPointF inPin(int id, int pin) const;
    int nodePinCount(int id) const;
    QVector<QPointF> wirePoints(int e) const;
    QPointF toScene(const QPointF& screen) const;
    static QPointF snapToGrid(const QPointF& p);
    static QString inPinLabel(int type, int pin);

    // hit testing (scene coordinates)
    int  gateAt(const QPointF& s) const;
    int  outPinAt(const QPointF& s) const;
    bool inPinAt(const QPointF& s, int& node, int& pin) const;
    int  edgeAt(const QPointF& s) const;

    // editing
    void rebuildDrivers();
    void refreshOutputNames();
    void clearSimData();
    void freezePositions();
    void commitEdit();
    QString generateNetlist() const;
    QString uniqueName(const QString& prefix) const;
    void addNode(int type, const QPointF& scenePos);
    void deleteNode(int id);
    void deleteEdge(int e);
    void connectPins(int from, int to, int pin);
    void renameNode(int id);
    void setDelay(int id);
    void changeType(int id, int newType);
    void toggleOutput(int id);

    QVector<SchemNode> nodes_;
    QVector<SchemEdge> edges_;
    QVector<QPointF>   pos_;
    QVector<int>       driver_;
    QHash<QString, QPointF> manualPos_;
    QHash<QString, int>     extraPins_;

    int    endTime_;
    int    time_;
    bool   hasValues_;
    double zoom_, panX_, panY_;
    bool   autoFit_;

    Mode    mode_;
    int     selected_;
    int     selectedEdge_;
    int     wireFrom_;
    QPointF wireEnd_;
    QPointF grab_;
    bool    moved_;
    QPointF dragStart_, dragPan_;

    // hover feedback
    int hoverOutNode_;
    int hoverInNode_;
    int hoverInPin_;

    // external drag-and-drop preview from GatePalette
    bool    dropPreview_;
    int     dropType_;
    QPointF dropScenePos_;
};

#endif
