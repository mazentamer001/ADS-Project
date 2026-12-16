#include "MainWindow.hpp"
#include "CodeEditor.hpp"
#include "GatePalette.hpp"
#include "WaveformView.hpp"
#include "SchematicView.hpp"
#include "SimRunner.hpp"
#include "Graph.hpp"

#include <QAction>
#include <QButtonGroup>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {
const char* kFallbackNet =
    "# Full adder (1-bit). Format: TYPE name delay input1 [input2 ...]\n"
    "INPUT  a b cin\n"
    "OUTPUT sum cout\n"
    "\n"
    "XOR  x1   2  a b\n"
    "XOR  sum  2  x1 cin\n"
    "AND  a1   1  a b\n"
    "AND  a2   1  x1 cin\n"
    "OR   cout 1  a1 a2\n";

const char* kFallbackStim =
    "# <time> <input net> <value>\n"
    "0   a 0\n"
    "0   b 0\n"
    "0   cin 0\n"
    "20  cin 1\n"
    "40  b 1\n"
    "40  cin 0\n"
    "60  cin 1\n"
    "80  a 1\n"
    "80  b 0\n"
    "80  cin 0\n"
    "100 cin 1\n"
    "120 b 1\n"
    "120 cin 0\n"
    "140 cin 1\n";

struct PresetInfo {
    const char* label;
    const char* netRel;
    const char* stimRel;
};

const PresetInfo kPresets[] = {
    { "Full adder (1-bit)",               "tests/full_adder.net", "tests/full_adder.stim"     },
    { "4-bit binary counter (clock)",     "tests/counter4.net",   "tests/counter4.stim"       },
    { "1-bit toggle counter",             "tests/counter.net",    "tests/counter.stim"        },
    { "8-bit ripple-carry adder (dense)", "tests/ripple8.net",    "tests/ripple8.stim"        },
    { "8-bit carry-lookahead (dense)",    "tests/cla8.net",       "tests/cla8.stim"           },
    { "8-bit ripple-carry (sparse)",      "tests/ripple8.net",    "tests/ripple8_sparse.stim" },
    { "8-bit carry-lookahead (sparse)",   "tests/cla8.net",       "tests/cla8_sparse.stim"    },
    { "Glitch hazard demo",               "tests/glitch.net",     "tests/glitch.stim"         },
    { "Tri-state Z and 3-input AND",      "tests/tribuf.net",     "tests/tribuf.stim"         },
    { "Combinational loop error",         "tests/loop_error.net", ""                          },
    { "Blank sheet",                      "",                     ""                          }
};

QFrame* makeDivider(int marginV = 6) {
    auto* sep = new QFrame;
    sep->setFixedWidth(1);
    sep->setObjectName("HairlineV");
    sep->setContentsMargins(0, marginV, 0, marginV);
    return sep;
}

QFrame* makeStatusSep() {
    auto* sep = new QFrame;
    sep->setFixedSize(1, 14);
    sep->setObjectName("StatusSep");
    return sep;
}
}  // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), compactMode_(false), codePinned_(true), palettePinned_(true) {
    setWindowTitle("LogicSim — Event-driven logic simulator & timing analyzer");
    setMinimumSize(640, 480);
    applyIndustrialTheme();

    auto* root = new QWidget;
    auto* rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // =========================================================================
    // 1. Industrial Top Toolbar (only Run simulation is filled; rest are ghost)
    // =========================================================================
    auto* header = new QFrame;
    header->setObjectName("HeaderBar");
    header->setFixedHeight(40);
    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(8, 0, 8, 0);
    hl->setSpacing(4);

    auto* brand = new QLabel("LogicSim");
    brand->setObjectName("BrandTitle");
    hl->addWidget(brand);

    hl->addWidget(makeDivider());

    codeToggleBtn_ = new QPushButton("Code");
    codeToggleBtn_->setObjectName("GhostToggle");
    codeToggleBtn_->setCheckable(true);
    codeToggleBtn_->setChecked(true);
    codeToggleBtn_->setFixedHeight(26);
    codeToggleBtn_->setToolTip("Show or hide Netlist / Stimulus / Logs pane");
    connect(codeToggleBtn_, &QPushButton::toggled, this, &MainWindow::onCodeDrawerToggled);
    hl->addWidget(codeToggleBtn_);

    paletteToggleBtn_ = new QPushButton("Palette");
    paletteToggleBtn_->setObjectName("GhostToggle");
    paletteToggleBtn_->setCheckable(true);
    paletteToggleBtn_->setChecked(true);
    paletteToggleBtn_->setFixedHeight(26);
    paletteToggleBtn_->setToolTip("Show or hide component palette");
    connect(paletteToggleBtn_, &QPushButton::toggled, this, &MainWindow::onPaletteDrawerToggled);
    hl->addWidget(paletteToggleBtn_);

    hl->addWidget(makeDivider());

    presetBox_ = new QComboBox;
    presetBox_->setFixedHeight(26);
    presetBox_->setMinimumWidth(160);
    presetBox_->setMaximumWidth(230);
    for (const auto& pr : kPresets)
        presetBox_->addItem(pr.label);
    connect(presetBox_, QOverload<int>::of(&QComboBox::activated), this, &MainWindow::loadPreset);
    hl->addWidget(presetBox_);

    // File ghost menu button (keeps toolbar clean & unclipped down to 900px)
    auto* fileBtn = new QPushButton("File");
    fileBtn->setObjectName("GhostBtn");
    fileBtn->setFixedHeight(26);
    auto* fileMenu = new QMenu(fileBtn);
    fileMenu->addAction("Open netlist (.net)...",  this, &MainWindow::openNet);
    fileMenu->addAction("Open stimulus (.stim)...", this, &MainWindow::openStim);
    fileMenu->addSeparator();
    fileMenu->addAction("Save current tab...",     this, &MainWindow::saveCurrentTab);
    fileMenu->addAction("Export VCD waveform...",  this, &MainWindow::exportVcdFile);
    fileMenu->addSeparator();
    fileMenu->addAction("Clear sheet",             this, &MainWindow::clearWorkspace);
    fileBtn->setMenu(fileMenu);
    hl->addWidget(fileBtn);

    auto* vcdBtn = new QPushButton("Export VCD");
    vcdBtn->setObjectName("GhostBtn");
    vcdBtn->setFixedHeight(26);
    vcdBtn->setToolTip("Write GTKWave-compatible .vcd waveform file");
    connect(vcdBtn, &QPushButton::clicked, this, &MainWindow::exportVcdFile);
    hl->addWidget(vcdBtn);

    hl->addWidget(makeDivider());

    // Queue engine segmented mode toggle: Heap | Wheel O(1)
    auto* modeFrame = new QFrame;
    modeFrame->setObjectName("ModeSwitch");
    modeFrame->setFixedHeight(26);
    auto* mfl = new QHBoxLayout(modeFrame);
    mfl->setContentsMargins(2, 2, 2, 2);
    mfl->setSpacing(0);

    heapModeBtn_  = new QPushButton("Heap");
    wheelModeBtn_ = new QPushButton("Wheel O(1)");
    heapModeBtn_->setObjectName("SegmentBtn");
    wheelModeBtn_->setObjectName("SegmentBtn");
    heapModeBtn_->setCheckable(true);
    wheelModeBtn_->setCheckable(true);
    heapModeBtn_->setChecked(true);
    heapModeBtn_->setFixedHeight(20);
    wheelModeBtn_->setFixedHeight(20);
    heapModeBtn_->setToolTip("Binary min-heap event queue, O(log k)");
    wheelModeBtn_->setToolTip("Circular timing wheel event queue, O(1) near-term");

    queueModeGroup_ = new QButtonGroup(this);
    queueModeGroup_->setExclusive(true);
    queueModeGroup_->addButton(heapModeBtn_, 0);
    queueModeGroup_->addButton(wheelModeBtn_, 1);
    connect(queueModeGroup_, QOverload<int>::of(&QButtonGroup::idClicked),
            this, [this](int) { runSim(); });

    mfl->addWidget(heapModeBtn_);
    mfl->addWidget(wheelModeBtn_);
    hl->addWidget(modeFrame);

    faultBtn_ = new QPushButton("Fault sim");
    faultBtn_->setObjectName("GhostToggle");
    faultBtn_->setCheckable(true);
    faultBtn_->setFixedHeight(26);
    faultBtn_->setToolTip("Run single stuck-at (SA0/SA1) fault coverage analysis");
    connect(faultBtn_, &QPushButton::toggled, this, &MainWindow::runSim);
    hl->addWidget(faultBtn_);

    hl->addStretch(1);

    // ONLY filled button in the application
    runBtn_ = new QPushButton("Run simulation");
    runBtn_->setObjectName("PrimaryBtn");
    runBtn_->setFixedHeight(26);
    runBtn_->setToolTip("Parse, analyze timing, and simulate (F5)");
    connect(runBtn_, &QPushButton::clicked, this, &MainWindow::runSim);
    hl->addWidget(runBtn_);

    auto* f5 = new QShortcut(QKeySequence("F5"), this);
    connect(f5, &QShortcut::activated, this, &MainWindow::runSim);

    rootLayout->addWidget(header);

    // =========================================================================
    // 2. Single Slim Status Bar (replaces 5 stat cards; hides empty values)
    // =========================================================================
    auto* statusStrip = new QFrame;
    statusStrip->setObjectName("StatusStrip");
    statusStrip->setFixedHeight(26);
    auto* sl = new QHBoxLayout(statusStrip);
    sl->setContentsMargins(10, 0, 10, 0);
    sl->setSpacing(8);

    stStatus_      = new QLabel("Ready");
    stDivTiming_   = makeStatusSep();
    stTiming_      = new QLabel;
    stDivEvals_    = makeStatusSep();
    stEvals_       = new QLabel;
    stDivGlitches_ = makeStatusSep();
    stGlitches_    = new QLabel;
    stDivFaults_   = makeStatusSep();
    stFaults_      = new QLabel;

    stStatus_->setObjectName("StatusText");
    stTiming_->setObjectName("StatusMono");
    stEvals_->setObjectName("StatusMono");
    stGlitches_->setObjectName("StatusMono");
    stFaults_->setObjectName("StatusMono");

    sl->addWidget(stStatus_);
    sl->addWidget(stDivTiming_);
    sl->addWidget(stTiming_);
    sl->addWidget(stDivEvals_);
    sl->addWidget(stEvals_);
    sl->addWidget(stDivGlitches_);
    sl->addWidget(stGlitches_);
    sl->addWidget(stDivFaults_);
    sl->addWidget(stFaults_);
    sl->addStretch(1);

    rootLayout->addWidget(statusStrip);

    // =========================================================================
    // 3. Main Workspace (hosted in workspaceHost_ to support <900px drawers)
    // =========================================================================
    workspaceHost_ = new QWidget;
    auto* hostLayout = new QVBoxLayout(workspaceHost_);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(0);

    // ---- Left Pane: Code & Report Tabs + Error Banner ----
    leftPane_ = new QWidget;
    leftPane_->setObjectName("LeftPane");
    auto* leftLayout = new QVBoxLayout(leftPane_);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(0);

    netEdit_  = new CodeEditor(CodeEditor::Netlist);
    stimEdit_ = new CodeEditor(CodeEditor::Stimulus);
    log_      = new CodeEditor(CodeEditor::Plain);
    log_->setReadOnly(true);
    log_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    netEdit_->setPlaceholderText("INPUT a b\nOUTPUT y\nAND y 1 a b");
    stimEdit_->setPlaceholderText("0 a 0\n0 b 1\n20 a 1\n# or CLOCK clk 20 8");

    codeTabs_ = new QTabWidget;
    codeTabs_->setDocumentMode(true);
    codeTabs_->tabBar()->setExpanding(false);
    codeTabs_->tabBar()->setUsesScrollButtons(false);
    codeTabs_->addTab(netEdit_,  "Netlist");
    codeTabs_->addTab(stimEdit_, "Stimulus");

    // Dedicated always-visible console / report output pane below the code editors
    auto* consoleWrap = new QWidget;
    auto* consoleVL = new QVBoxLayout(consoleWrap);
    consoleVL->setContentsMargins(0, 0, 0, 0);
    consoleVL->setSpacing(0);

    auto* consoleHeader = new QFrame;
    consoleHeader->setObjectName("SubBar");
    consoleHeader->setFixedHeight(26);
    auto* chl = new QHBoxLayout(consoleHeader);
    chl->setContentsMargins(8, 0, 8, 0);
    chl->setSpacing(4);
    auto* consoleLbl = new QLabel("Console & report");
    consoleLbl->setObjectName("SubBarLabel");
    chl->addWidget(consoleLbl);
    chl->addStretch(1);

    consoleVL->addWidget(consoleHeader);
    consoleVL->addWidget(log_, 1);

    leftSplit_ = new QSplitter(Qt::Vertical);
    leftSplit_->setHandleWidth(1);
    leftSplit_->addWidget(codeTabs_);
    leftSplit_->addWidget(consoleWrap);
    leftSplit_->setSizes(QList<int>() << 440 << 320);

    leftLayout->addWidget(leftSplit_, 1);

    errorBanner_ = new QLabel;
    errorBanner_->setObjectName("ErrorBanner");
    errorBanner_->setWordWrap(true);
    errorBanner_->hide();
    leftLayout->addWidget(errorBanner_);

    // ---- Right Top: GatePalette + Schematic Editor ----
    palette_ = new GatePalette;
    schem_   = new SchematicView;
    connect(palette_, &GatePalette::gateQuickAdd, schem_, &SchematicView::quickAddGate);
    connect(schem_, &SchematicView::netlistEdited,    this, &MainWindow::onSchematicEdited);
    connect(schem_, &SchematicView::nodeRenamed,      this, &MainWindow::onNodeRenamed);
    connect(schem_, &SchematicView::selectionChanged, this, &MainWindow::onSelectionChanged);

    auto* schemWrap = new QWidget;
    auto* schemVL = new QVBoxLayout(schemWrap);
    schemVL->setContentsMargins(0, 0, 0, 0);
    schemVL->setSpacing(0);

    auto* schemBar = new QFrame;
    schemBar->setObjectName("SubBar");
    schemBar->setFixedHeight(28);
    auto* sbl = new QHBoxLayout(schemBar);
    sbl->setContentsMargins(8, 0, 8, 0);
    sbl->setSpacing(4);

    inspLabel_ = new QLabel("Schematic");
    inspLabel_->setObjectName("SubBarLabel");
    sbl->addWidget(inspLabel_);

    inspRenameBtn_ = new QPushButton("Rename");
    inspDelayBtn_  = new QPushButton("Delay");
    inspAddPinBtn_ = new QPushButton("+ Pin");
    inspOutBtn_    = new QPushButton("Output");
    inspDelBtn_    = new QPushButton("Delete");

    for (QPushButton* b : {inspRenameBtn_, inspDelayBtn_, inspAddPinBtn_, inspOutBtn_}) {
        b->setObjectName("GhostBtnSm");
        b->setFixedHeight(22);
    }
    inspDelBtn_->setObjectName("DangerGhostSm");
    inspDelBtn_->setFixedHeight(22);

    connect(inspRenameBtn_, &QPushButton::clicked, schem_, &SchematicView::editSelectedRename);
    connect(inspDelayBtn_,  &QPushButton::clicked, schem_, &SchematicView::editSelectedDelay);
    connect(inspAddPinBtn_, &QPushButton::clicked, schem_, &SchematicView::addPinToSelected);
    connect(inspOutBtn_,    &QPushButton::clicked, schem_, &SchematicView::toggleSelectedOutput);
    connect(inspDelBtn_,    &QPushButton::clicked, schem_, &SchematicView::deleteSelected);

    sbl->addWidget(inspRenameBtn_);
    sbl->addWidget(inspDelayBtn_);
    sbl->addWidget(inspAddPinBtn_);
    sbl->addWidget(inspOutBtn_);
    sbl->addWidget(inspDelBtn_);

    sbl->addStretch(1);

    auto* autoLayBtn = new QPushButton("Auto layout");
    auto* fitSchBtn  = new QPushButton("Fit");
    auto* clearBtn   = new QPushButton("Clear");
    for (QPushButton* b : {autoLayBtn, fitSchBtn, clearBtn}) {
        b->setObjectName("GhostBtnSm");
        b->setFixedHeight(22);
    }
    connect(autoLayBtn, &QPushButton::clicked, schem_, &SchematicView::autoLayout);
    connect(fitSchBtn,  &QPushButton::clicked, schem_, &SchematicView::fit);
    connect(clearBtn,   &QPushButton::clicked, this,   &MainWindow::clearWorkspace);
    sbl->addWidget(autoLayBtn);
    sbl->addWidget(fitSchBtn);
    sbl->addWidget(clearBtn);

    schemVL->addWidget(schemBar);
    schemVL->addWidget(schem_, 1);

    auto* designRow = new QWidget;
    auto* designHL = new QHBoxLayout(designRow);
    designHL->setContentsMargins(0, 0, 0, 0);
    designHL->setSpacing(0);
    designHL->addWidget(palette_);
    palBorder_ = new QFrame;
    palBorder_->setFixedWidth(1);
    palBorder_->setObjectName("HairlineV");
    designHL->addWidget(palBorder_);
    designHL->addWidget(schemWrap, 1);

    // ---- Right Bottom: Waveform Header + Time Scrubber + WaveformView ----
    wave_ = new WaveformView;
    connect(wave_, &WaveformView::cursorTimeChanged, this, &MainWindow::onWaveCursorChanged);

    auto* waveWrap = new QWidget;
    auto* waveVL = new QVBoxLayout(waveWrap);
    waveVL->setContentsMargins(0, 0, 0, 0);
    waveVL->setSpacing(0);

    auto* waveBar = new QFrame;
    waveBar->setObjectName("SubBar");
    waveBar->setFixedHeight(28);
    auto* wbl = new QHBoxLayout(waveBar);
    wbl->setContentsMargins(10, 0, 8, 0);
    wbl->setSpacing(6);

    auto* waveTitle = new QLabel("Waveforms");
    waveTitle->setObjectName("SubBarLabel");
    wbl->addWidget(waveTitle);

    wbl->addWidget(makeStatusSep());

    auto* scrubLbl = new QLabel("Cursor:");
    scrubLbl->setStyleSheet("color: #5C5E56; font-size: 11px; background: transparent;");
    wbl->addWidget(scrubLbl);

    timeSlider_ = new QSlider(Qt::Horizontal);
    timeSlider_->setRange(0, 0);
    timeSlider_->setMinimumWidth(140);
    timeSlider_->setMaximumWidth(280);
    timeSlider_->setStyleSheet("background: transparent;");
    connect(timeSlider_, &QSlider::valueChanged, this, &MainWindow::onTimeSliderChanged);
    wbl->addWidget(timeSlider_);

    timeReadout_ = new QLabel("0 ns");
    timeReadout_->setObjectName("StatusMono");
    timeReadout_->setMinimumWidth(48);
    wbl->addWidget(timeReadout_);

    wbl->addStretch(1);

    auto* zOutBtn = new QPushButton("Zoom -");
    auto* zInBtn  = new QPushButton("Zoom +");
    auto* zFitBtn = new QPushButton("Fit");
    for (QPushButton* b : {zOutBtn, zInBtn, zFitBtn}) {
        b->setObjectName("GhostBtnSm");
        b->setFixedHeight(22);
    }
    connect(zOutBtn, &QPushButton::clicked, wave_, &WaveformView::zoomOut);
    connect(zInBtn,  &QPushButton::clicked, wave_, &WaveformView::zoomIn);
    connect(zFitBtn, &QPushButton::clicked, wave_, &WaveformView::zoomFit);
    wbl->addWidget(zOutBtn);
    wbl->addWidget(zInBtn);
    wbl->addWidget(zFitBtn);

    auto* waveScroll = new QScrollArea;
    waveScroll->setWidgetResizable(true);
    waveScroll->setFrameShape(QFrame::NoFrame);
    waveScroll->setWidget(wave_);

    waveVL->addWidget(waveBar);
    waveVL->addWidget(waveScroll, 1);

    rightSplit_ = new QSplitter(Qt::Vertical);
    rightSplit_->setHandleWidth(1);
    rightSplit_->addWidget(designRow);
    rightSplit_->addWidget(waveWrap);
    rightSplit_->setSizes(QList<int>() << 490 << 270);

    mainSplit_ = new QSplitter(Qt::Horizontal);
    mainSplit_->setHandleWidth(1);
    mainSplit_->addWidget(leftPane_);
    mainSplit_->addWidget(rightSplit_);
    mainSplit_->setSizes(QList<int>() << 330 << 1110);

    hostLayout->addWidget(mainSplit_, 1);
    rootLayout->addWidget(workspaceHost_, 1);
    setCentralWidget(root);

    onSelectionChanged();
    loadPreset(0);
    schem_->setFocus();
    QTimer::singleShot(0, this, &MainWindow::runSim);
}

void MainWindow::selectPreset(int index) {
    presetBox_->setCurrentIndex(index);
    loadPreset(index);
}

void MainWindow::applyIndustrialTheme() {
    setStyleSheet(R"(
        QMainWindow, QWidget {
            background-color: #F7F5F0;
            color: #252722;
            font-family: "IBM Plex Sans", -apple-system, BlinkMacSystemFont, "Helvetica Neue", sans-serif;
            font-size: 12px;
        }
        #HeaderBar {
            background-color: #ECE9E1;
            border-bottom: 1px solid #D4CFC4;
        }
        #BrandTitle {
            color: #252722;
            font-size: 13px;
            font-weight: 700;
            padding: 0 4px;
            background: transparent;
        }
        #HairlineV {
            background-color: #D4CFC4;
            border: none;
        }
        #StatusStrip {
            background-color: #F1EFE9;
            border-bottom: 1px solid #D4CFC4;
        }
        #StatusSep {
            background-color: #D4CFC4;
            border: none;
        }
        #StatusText {
            color: #252722;
            font-size: 11px;
            font-weight: 600;
            background: transparent;
        }
        #StatusMono {
            color: #252722;
            font-family: "IBM Plex Mono", "SF Mono", "Menlo", monospace;
            font-size: 11px;
            background: transparent;
        }
        #SubBar {
            background-color: #ECE9E1;
            border-bottom: 1px solid #D4CFC4;
        }
        #SubBarLabel {
            color: #252722;
            font-size: 11px;
            font-weight: 600;
            background: transparent;
        }
        #PaneHeader {
            background-color: #ECE9E1;
            color: #252722;
            font-size: 11px;
            font-weight: 600;
            padding: 0 8px;
            border-bottom: 1px solid #D4CFC4;
        }
        #PaletteSectionBtn {
            background: transparent;
            color: #5C5E56;
            border: none;
            text-align: left;
            font-size: 10px;
            font-weight: 700;
            letter-spacing: 0.6px;
            text-transform: uppercase;
            padding: 0 2px;
        }
        #PaletteSectionBtn:hover {
            color: #252722;
        }
        #PaletteSectionBtn:focus {
            outline: none;
            border: 1px solid #1D5B8C;
        }
        #ErrorBanner {
            background-color: #F7E3E2;
            color: #8C1D18;
            border-top: 1px solid #B82924;
            padding: 6px 8px;
            font-family: "IBM Plex Mono", "SF Mono", "Menlo", monospace;
            font-size: 11px;
        }

        /* Primary filled button (ONLY filled button in the UI) */
        #PrimaryBtn {
            background-color: #1D5B8C;
            color: #FFFFFF;
            border: 1px solid #1D5B8C;
            border-radius: 3px;
            padding: 0 12px;
            font-weight: 600;
        }
        #PrimaryBtn:hover {
            background-color: #16476E;
            border-color: #16476E;
        }
        #PrimaryBtn:pressed {
            background-color: #113756;
        }
        #PrimaryBtn:focus {
            border: 1px solid #252722;
        }
        #PrimaryBtn:disabled {
            background-color: #C7C3B8;
            border-color: #C7C3B8;
            color: #FAF9F6;
        }

        /* Ghost / text buttons */
        #GhostBtn, #GhostToggle, #GhostBtnSm, #DangerGhostSm {
            background-color: transparent;
            color: #252722;
            border: 1px solid transparent;
            border-radius: 3px;
            padding: 0 8px;
            font-weight: 500;
        }
        #GhostBtnSm, #DangerGhostSm {
            padding: 0 6px;
            font-size: 11px;
        }
        #GhostBtn:hover, #GhostToggle:hover, #GhostBtnSm:hover {
            background-color: #E2DED4;
            border-color: #CFCAC0;
        }
        #GhostBtn:pressed, #GhostToggle:pressed, #GhostBtnSm:pressed {
            background-color: #D7D2C6;
        }
        #GhostBtn:focus, #GhostToggle:focus, #GhostBtnSm:focus, #DangerGhostSm:focus {
            border: 1px solid #1D5B8C;
        }
        #GhostBtn:disabled, #GhostToggle:disabled, #GhostBtnSm:disabled {
            color: #9A9B93;
        }
        #GhostToggle:checked {
            background-color: #DFDCD3;
            color: #1D5B8C;
            border: 1px solid #B5B0A4;
            font-weight: 600;
        }
        #GhostBtn::menu-indicator {
            subcontrol-position: right center;
            width: 8px;
            padding-right: 2px;
        }
        #DangerGhostSm {
            color: #B82924;
        }
        #DangerGhostSm:hover {
            background-color: #F7E3E2;
            border-color: #DFB5B3;
        }
        #DangerGhostSm:pressed {
            background-color: #EED0CE;
        }

        /* Segmented mode toggle (Heap | Wheel O(1)) */
        #ModeSwitch {
            background-color: #E2DED4;
            border: 1px solid #CFCAC0;
            border-radius: 3px;
        }
        #SegmentBtn {
            background-color: transparent;
            color: #5C5E56;
            border: 1px solid transparent;
            border-radius: 2px;
            padding: 0 8px;
            font-size: 11px;
            font-weight: 500;
        }
        #SegmentBtn:hover:!checked {
            color: #252722;
            background-color: #EAE7DF;
        }
        #SegmentBtn:checked {
            background-color: #FAF9F6;
            color: #1D5B8C;
            border: 1px solid #C6C1B5;
            font-weight: 600;
        }
        #SegmentBtn:focus {
            border: 1px solid #1D5B8C;
        }

        QComboBox {
            background-color: #FAF9F6;
            color: #252722;
            border: 1px solid #CFCAC0;
            border-radius: 3px;
            padding: 0 8px;
        }
        QComboBox:hover {
            border-color: #9C998E;
        }
        QComboBox:focus {
            border: 1px solid #1D5B8C;
        }
        QComboBox QAbstractItemView {
            background-color: #FAF9F6;
            color: #252722;
            selection-background-color: #DCE8F2;
            selection-color: #1D5B8C;
            border: 1px solid #B5B0A4;
        }

        /* Code & Report Tabs */
        QTabWidget::pane {
            border: none;
            background-color: #FAF9F6;
        }
        QTabBar {
            background-color: #ECE9E1;
            border-bottom: 1px solid #D4CFC4;
        }
        QTabBar::tab {
            background-color: #ECE9E1;
            color: #5C5E56;
            padding: 0 10px;
            height: 27px;
            border: none;
            border-right: 1px solid #DFDBD0;
            border-bottom: 2px solid transparent;
            font-size: 11px;
            font-weight: 500;
        }
        QTabBar::tab:selected {
            background-color: #FAF9F6;
            color: #252722;
            border-bottom: 2px solid #1D5B8C;
            font-weight: 600;
        }
        QTabBar::tab:hover:!selected {
            color: #252722;
            background-color: #E4E0D6;
        }
        QTabBar::tab:focus {
            border-top: 1px solid #1D5B8C;
        }

        QPlainTextEdit {
            background-color: #FAF9F6;
            color: #252722;
            border: none;
            selection-background-color: #CFE2F1;
            selection-color: #252722;
        }

        QSplitter::handle {
            background-color: #D4CFC4;
        }
        QSplitter::handle:hover {
            background-color: #1D5B8C;
        }

        QSlider::groove:horizontal {
            height: 3px;
            background: #D4CFC4;
        }
        QSlider::sub-page:horizontal {
            background: #1D5B8C;
        }
        QSlider::handle:horizontal {
            background: #252722;
            width: 10px;
            height: 14px;
            margin: -6px 0;
            border-radius: 2px;
        }
        QSlider::handle:horizontal:hover {
            background: #1D5B8C;
        }

        QScrollBar:vertical, QScrollBar:horizontal {
            background: #F1EFE9;
            width: 8px;
            height: 8px;
            margin: 0;
        }
        QScrollBar::handle:vertical, QScrollBar::handle:horizontal {
            background: #C6C1B5;
            min-height: 24px;
            min-width: 24px;
        }
        QScrollBar::handle:hover {
            background: #9C998E;
        }
        QScrollBar::add-line, QScrollBar::sub-line {
            width: 0;
            height: 0;
        }

        QMenu {
            background-color: #FAF9F6;
            color: #252722;
            border: 1px solid #B5B0A4;
            padding: 3px;
        }
        QMenu::item {
            padding: 5px 16px;
        }
        QMenu::item:selected {
            background-color: #DCE8F2;
            color: #1D5B8C;
        }
        QMenu::separator {
            height: 1px;
            background: #E2DED4;
            margin: 3px 6px;
        }
    )");
}

// =============================================================================
// Responsive drawer collapse below 900px
// =============================================================================

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    updateResponsiveLayout();
    positionDrawers();
}

void MainWindow::updateResponsiveLayout() {
    const bool wantCompact = (width() < 900);
    if (wantCompact == compactMode_) {
        // Keep side pane width sensible at 1024 / 900px while docked
        if (!compactMode_ && leftPane_->isVisible()) {
            const int targetLeft = (width() >= 1280) ? 330 : (width() >= 1000 ? 260 : 220);
            const QList<int> cur = mainSplit_->sizes();
            if (cur.size() == 2 && cur[0] > targetLeft + 60)
                mainSplit_->setSizes(QList<int>() << targetLeft << (width() - targetLeft));
        }
        return;
    }

    compactMode_ = wantCompact;
    if (compactMode_) {
        // Collapse side panes into overlay drawers below 900px
        leftPane_->setParent(workspaceHost_);
        leftPane_->setStyleSheet("#LeftPane { background: #FAF9F6; border-right: 1px solid #9C998E; }");
        leftPane_->hide();

        palette_->setParent(workspaceHost_);
        palette_->setStyleSheet("#GatePalette { background: #F1EFE9; border-right: 1px solid #9C998E; }");
        palette_->hide();
        palBorder_->hide();

        codeToggleBtn_->blockSignals(true);
        codeToggleBtn_->setChecked(false);
        codeToggleBtn_->blockSignals(false);
        paletteToggleBtn_->blockSignals(true);
        paletteToggleBtn_->setChecked(false);
        paletteToggleBtn_->blockSignals(false);
    } else {
        // Re-dock panes inline >= 900px
        leftPane_->setStyleSheet("");
        mainSplit_->insertWidget(0, leftPane_);
        leftPane_->setVisible(codePinned_);

        palette_->setStyleSheet("");
        auto* designRow = qobject_cast<QWidget*>(palBorder_->parentWidget());
        if (designRow && designRow->layout()) {
            auto* hl = qobject_cast<QHBoxLayout*>(designRow->layout());
            if (hl) hl->insertWidget(0, palette_);
        }
        palette_->setVisible(palettePinned_);
        palBorder_->setVisible(palettePinned_);

        codeToggleBtn_->blockSignals(true);
        codeToggleBtn_->setChecked(codePinned_);
        codeToggleBtn_->blockSignals(false);
        paletteToggleBtn_->blockSignals(true);
        paletteToggleBtn_->setChecked(palettePinned_);
        paletteToggleBtn_->blockSignals(false);

        const int targetLeft = (width() >= 1280) ? 330 : (width() >= 1000 ? 260 : 220);
        mainSplit_->setSizes(QList<int>() << targetLeft << qMax(400, width() - targetLeft));
    }
}

void MainWindow::positionDrawers() {
    if (!compactMode_) return;
    const int h = workspaceHost_->height();
    if (leftPane_->isVisible()) {
        const int dw = qMin(310, qMax(230, workspaceHost_->width() - 60));
        leftPane_->setGeometry(0, 0, dw, h);
        leftPane_->raise();
    }
    if (palette_->isVisible()) {
        palette_->setGeometry(0, 0, palette_->width(), h);
        palette_->raise();
    }
}

void MainWindow::onCodeDrawerToggled(bool checked) {
    if (compactMode_) {
        if (checked && paletteToggleBtn_->isChecked()) {
            paletteToggleBtn_->blockSignals(true);
            paletteToggleBtn_->setChecked(false);
            paletteToggleBtn_->blockSignals(false);
            palette_->hide();
        }
        leftPane_->setVisible(checked);
        positionDrawers();
    } else {
        codePinned_ = checked;
        leftPane_->setVisible(checked);
    }
}

void MainWindow::onPaletteDrawerToggled(bool checked) {
    if (compactMode_) {
        if (checked && codeToggleBtn_->isChecked()) {
            codeToggleBtn_->blockSignals(true);
            codeToggleBtn_->setChecked(false);
            codeToggleBtn_->blockSignals(false);
            leftPane_->hide();
        }
        palette_->setVisible(checked);
        positionDrawers();
    } else {
        palettePinned_ = checked;
        palette_->setVisible(checked);
        palBorder_->setVisible(checked);
    }
}

// =============================================================================
// File & simulation logic
// =============================================================================

QString MainWindow::resolveTestFile(const QString& relPath) const {
    if (relPath.isEmpty()) return QString();
    if (QFileInfo::exists(relPath)) return relPath;
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(relPath),
        QDir(appDir).filePath("../" + relPath),
        QDir(appDir).filePath("../../" + relPath)
    };
    for (const QString& c : candidates)
        if (QFileInfo::exists(c)) return c;
    return QString();
}

bool MainWindow::readInto(QPlainTextEdit* edit, const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Open file", "Cannot open " + path);
        return false;
    }
    edit->setPlainText(QString::fromUtf8(f.readAll()));
    return true;
}

bool MainWindow::writeFrom(const QPlainTextEdit* edit, const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, "Save file", "Cannot write " + path);
        return false;
    }
    f.write(edit->toPlainText().toUtf8());
    f.write("\n");
    return true;
}

void MainWindow::openNet() {
    QString path = QFileDialog::getOpenFileName(this, "Open netlist", QString(),
                                                "Netlist (*.net);;All files (*)");
    if (path.isEmpty()) return;
    if (readInto(netEdit_, path)) {
        netPath_ = path;
        schem_->clearData();
        runSim();
    }
}

void MainWindow::openStim() {
    QString path = QFileDialog::getOpenFileName(this, "Open stimulus", QString(),
                                                "Stimulus (*.stim);;All files (*)");
    if (path.isEmpty()) return;
    if (readInto(stimEdit_, path)) {
        stimPath_ = path;
        runSim();
    }
}

void MainWindow::saveCurrentTab() {
    if (codeTabs_->currentIndex() == 1) {
        if (stimPath_.isEmpty())
            stimPath_ = QFileDialog::getSaveFileName(this, "Save stimulus", "input.stim",
                                                     "Stimulus (*.stim);;All files (*)");
        if (!stimPath_.isEmpty()) writeFrom(stimEdit_, stimPath_);
    } else {
        if (netPath_.isEmpty())
            netPath_ = QFileDialog::getSaveFileName(this, "Save netlist", "circuit.net",
                                                    "Netlist (*.net);;All files (*)");
        if (!netPath_.isEmpty()) writeFrom(netEdit_, netPath_);
    }
}

void MainWindow::exportVcdFile() {
    QString path = QFileDialog::getSaveFileName(this, "Export VCD waveform", "waves.vcd",
                                                "VCD Waveform (*.vcd);;All files (*)");
    if (path.isEmpty()) return;
    QString err;
    if (exportVcd(netEdit_->toPlainText(), stimEdit_->toPlainText(),
                  path, wheelModeBtn_->isChecked(), err)) {
        stStatus_->setText("Exported VCD");
        stStatus_->setStyleSheet("color: #1B6B46; font-weight: 600;");
    } else {
        QMessageBox::warning(this, "Export VCD", err);
    }
}

void MainWindow::clearWorkspace() {
    netEdit_->clear();
    stimEdit_->clear();
    log_->clear();
    errorBanner_->hide();
    netPath_.clear();
    stimPath_.clear();
    schem_->clearData();
    wave_->clearData();
    timeSlider_->setRange(0, 0);
    timeReadout_->setText("0 ns");

    stStatus_->setText("Blank sheet");
    stStatus_->setStyleSheet("color: #5C5E56; font-weight: 600;");
    stDivTiming_->hide();   stTiming_->hide();
    stDivEvals_->hide();    stEvals_->hide();
    stDivGlitches_->hide(); stGlitches_->hide();
    stDivFaults_->hide();   stFaults_->hide();
}

void MainWindow::loadPreset(int index) {
    const int nPresets = int(sizeof(kPresets) / sizeof(kPresets[0]));
    if (index < 0 || index >= nPresets) return;
    const PresetInfo& pr = kPresets[index];

    if (pr.netRel[0] == '\0') {
        clearWorkspace();
        return;
    }

    const QString netFull  = resolveTestFile(pr.netRel);
    const QString stimFull = resolveTestFile(pr.stimRel);

    schem_->clearData();
    if (!netFull.isEmpty()) {
        readInto(netEdit_, netFull);
        netPath_ = netFull;
    } else if (index == 0) {
        netEdit_->setPlainText(kFallbackNet);
        netPath_.clear();
    } else {
        QMessageBox::warning(this, "Preset", QString("Could not find %1").arg(pr.netRel));
        return;
    }

    if (!stimFull.isEmpty()) {
        readInto(stimEdit_, stimFull);
        stimPath_ = stimFull;
    } else if (index == 0 && pr.stimRel[0] != '\0') {
        stimEdit_->setPlainText(kFallbackStim);
        stimPath_.clear();
    } else {
        stimEdit_->clear();
        stimPath_.clear();
    }
    runSim();
}

void MainWindow::runSim() {
    RunOptions opts;
    opts.useTimingWheel = wheelModeBtn_->isChecked();
    opts.runFaultSim    = faultBtn_->isChecked();
    RunResult r = runSimulation(netEdit_->toPlainText(), stimEdit_->toPlainText(), opts);

    QString text;
    if (!r.errors.isEmpty()) text += r.errors + "\n\n";
    text += r.report;
    log_->setPlainText(text.trimmed());

    if (!r.errors.isEmpty()) {
        errorBanner_->setText(r.errors);
        errorBanner_->show();
    } else {
        errorBanner_->hide();
    }

    if (!r.nodes.isEmpty()) schem_->setData(r.nodes, r.edges, r.endTime);

    // Slim status bar: show only items with real data; hide empty fields
    if (r.ok) {
        stStatus_->setText(r.hasSim ? "Pass: simulated" : "Pass: parsed");
        stStatus_->setStyleSheet("color: #1B6B46; font-weight: 600;");
    } else {
        stStatus_->setText(r.errors.contains("loop") ? "Fail: combinational loop" : "Fail: syntax error");
        stStatus_->setStyleSheet("color: #B82924; font-weight: 600;");
    }

    const bool showTiming = (r.criticalDelay >= 0);
    stDivTiming_->setVisible(showTiming);
    stTiming_->setVisible(showTiming);
    if (showTiming) {
        stTiming_->setText(QString("Critical path: %1 ns%2")
                               .arg(r.criticalDelay)
                               .arg(r.criticalIsRegToReg ? " (reg->reg)" : ""));
    }

    const bool showEvals = r.hasSim;
    stDivEvals_->setVisible(showEvals);
    stEvals_->setVisible(showEvals);
    if (showEvals) {
        stEvals_->setText(QString("Evals: %1 levelized / %2 event (%3)")
                              .arg(r.levelizedEvals).arg(r.eventEvals)
                              .arg(r.usedTimingWheel ? "wheel" : "heap"));
    }

    const bool showGlitches = r.hasSim;
    stDivGlitches_->setVisible(showGlitches);
    stGlitches_->setVisible(showGlitches);
    if (showGlitches) {
        stGlitches_->setText(QString("Glitches: %1").arg(r.glitchCount));
        stGlitches_->setStyleSheet(r.glitchCount > 0
                                       ? "color: #A85D00; font-weight: 600;"
                                       : "color: #1B6B46;");
    }

    const bool showFaults = (r.hasSim && r.faultRan && r.faultsTotal > 0);
    stDivFaults_->setVisible(showFaults);
    stFaults_->setVisible(showFaults);
    if (showFaults) {
        const double pct = (100.0 * r.faultsDetected) / r.faultsTotal;
        stFaults_->setText(QString("Faults: %1% (%2/%3)")
                               .arg(QString::number(pct, 'f', 1))
                               .arg(r.faultsDetected).arg(r.faultsTotal));
        stFaults_->setStyleSheet("color: #1D5B8C; font-weight: 600;");
    }

    if (r.ok && r.hasSim) {
        wave_->setData(r.waves, r.glitches, r.endTime);
        timeSlider_->blockSignals(true);
        timeSlider_->setRange(0, qMax(0, r.endTime));
        timeSlider_->setValue(r.endTime);
        timeSlider_->blockSignals(false);
        timeReadout_->setText(QString("%1 ns").arg(r.endTime));
    } else {
        wave_->clearData();
        timeSlider_->blockSignals(true);
        timeSlider_->setRange(0, 0);
        timeSlider_->setValue(0);
        timeSlider_->blockSignals(false);
        timeReadout_->setText("0 ns");
    }
}

void MainWindow::onSchematicEdited(const QString& netlistText) {
    netEdit_->setPlainText(netlistText);
    runSim();
}

void MainWindow::onNodeRenamed(const QString& oldName, const QString& newName) {
    const QString esc = QRegularExpression::escape(oldName);
    const QRegularExpression re("^(\\s*(?:\\d+|CLOCK|INIT)\\s+)" + esc + "(?=\\s|$)",
                                QRegularExpression::CaseInsensitiveOption);
    QStringList lines = stimEdit_->toPlainText().split("\n");
    for (int i = 0; i < lines.size(); i++) lines[i].replace(re, "\\1" + newName);
    stimEdit_->setPlainText(lines.join("\n"));
}

void MainWindow::onSelectionChanged() {
    const SchemNode* node = schem_->selectedNode();
    if (!node) {
        inspLabel_->setText("Schematic");
        inspRenameBtn_->hide();
        inspDelayBtn_->hide();
        inspAddPinBtn_->hide();
        inspOutBtn_->hide();
        inspDelBtn_->hide();
        return;
    }

    const bool isIn  = (node->type == GATE_INPUT);
    const bool isOut = (node->type == GATE_OUTPUT);
    const bool isVar = (node->type == GATE_AND || node->type == GATE_OR ||
                        node->type == GATE_XOR || node->type == GATE_NAND);

    inspLabel_->setText(QString("%1 · %2%3")
                            .arg(node->name)
                            .arg(gateTypeName(static_cast<GateType>(node->type)))
                            .arg((!isIn && !isOut) ? QString(" (%1 ns)").arg(node->delay) : QString()));
    inspRenameBtn_->setVisible(!isOut);
    inspDelayBtn_->setVisible(!isIn && !isOut);
    inspAddPinBtn_->setVisible(isVar);
    inspOutBtn_->setVisible(!isOut);
    inspOutBtn_->setText(schem_->selectedHasOutputProbe() ? "Remove output" : "Mark output");
    inspDelBtn_->setVisible(true);
}

void MainWindow::onTimeSliderChanged(int t) {
    timeReadout_->setText(QString("%1 ns").arg(t));
    schem_->setTime(t);
    wave_->setCursorTime(t);
}

void MainWindow::onWaveCursorChanged(int t) {
    timeSlider_->blockSignals(true);
    timeSlider_->setValue(qBound(timeSlider_->minimum(), t, timeSlider_->maximum()));
    timeSlider_->blockSignals(false);
    timeReadout_->setText(QString("%1 ns").arg(t));
    schem_->setTime(t);
}
