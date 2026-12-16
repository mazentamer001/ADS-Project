#ifndef MAINWINDOW_HPP
#define MAINWINDOW_HPP

#include <QMainWindow>
#include <QString>

class QButtonGroup;
class QComboBox;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSplitter;
class QTabWidget;
class CodeEditor;
class GatePalette;
class WaveformView;
class SchematicView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    void selectPreset(int index);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void openNet();
    void openStim();
    void saveCurrentTab();
    void exportVcdFile();
    void loadPreset(int index);
    void runSim();
    void clearWorkspace();
    void onSchematicEdited(const QString& netlistText);
    void onNodeRenamed(const QString& oldName, const QString& newName);
    void onSelectionChanged();
    void onTimeSliderChanged(int t);
    void onWaveCursorChanged(int t);
    void onCodeDrawerToggled(bool checked);
    void onPaletteDrawerToggled(bool checked);

private:
    QString resolveTestFile(const QString& relPath) const;
    bool readInto(QPlainTextEdit* edit, const QString& path);
    bool writeFrom(const QPlainTextEdit* edit, const QString& path);
    void applyIndustrialTheme();
    void updateResponsiveLayout();
    void positionDrawers();

    // Header controls
    QPushButton*    codeToggleBtn_;
    QPushButton*    paletteToggleBtn_;
    QComboBox*      presetBox_;
    QPushButton*    heapModeBtn_;
    QPushButton*    wheelModeBtn_;
    QButtonGroup*   queueModeGroup_;
    QPushButton*    faultBtn_;
    QPushButton*    runBtn_;

    // Slim inline status strip (replaces stat card row)
    QLabel*         stStatus_;
    QFrame*         stDivTiming_;
    QLabel*         stTiming_;
    QFrame*         stDivEvals_;
    QLabel*         stEvals_;
    QFrame*         stDivGlitches_;
    QLabel*         stGlitches_;
    QFrame*         stDivFaults_;
    QLabel*         stFaults_;

    // Main workspace & drawers
    QWidget*        workspaceHost_;
    QSplitter*      mainSplit_;
    QSplitter*      leftSplit_;
    QSplitter*      rightSplit_;
    QWidget*        leftPane_;
    QFrame*         palBorder_;

    // Code & report tabs
    QTabWidget*     codeTabs_;
    CodeEditor*     netEdit_;
    CodeEditor*     stimEdit_;
    CodeEditor*     log_;
    QLabel*         errorBanner_;

    // Schematic + palette + inline inspector
    GatePalette*    palette_;
    SchematicView*  schem_;
    QLabel*         inspLabel_;
    QPushButton*    inspRenameBtn_;
    QPushButton*    inspDelayBtn_;
    QPushButton*    inspAddPinBtn_;
    QPushButton*    inspOutBtn_;
    QPushButton*    inspDelBtn_;

    // Waveform + time scrubber
    WaveformView*   wave_;
    QSlider*        timeSlider_;
    QLabel*         timeReadout_;

    bool            compactMode_;
    bool            codePinned_;
    bool            palettePinned_;
    QString         netPath_;
    QString         stimPath_;
};

#endif
