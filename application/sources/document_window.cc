#include "document_window.h"
#include "about_widget.h"
#include "animation_manage_widget.h"
#include "bone_manage_widget.h"
#include "cut_face_manage_widget.h"
#include "cut_face_preview.h"
#include "document.h"
#include "document_saver.h"
#include "export_animation_worker.h"
#include "export_progress_widget.h"
#include "fbx_file.h"
#include "float_number_widget.h"
#include "flow_layout.h"
#include "glb_file.h"
#include "glb_forever.h"
#include "horizontal_line_widget.h"
#include "human_head_template.h"
#include "image_forever.h"
#include "inspector_widget.h"
#include "log_browser.h"
#include "node_property_widget.h"
#include "part_manage_widget.h"
#include "preferences.h"
#include "preview_overlay_controller.h"
#include "skeleton_graphics_widget.h"
#include "spinnable_toolbar_icon.h"
#include "steps_replay_window.h"
#include "theme.h"
#include "turnaround_image_editor_dialog.h"
#include "turnaround_overlay_widget.h"
#if defined(Q_OS_ANDROID)
#include <android/log.h>
#endif
#include "uv_map_generator.h"
#include "version.h"
#include "world_widget.h"
#include <QAbstractSpinBox>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QChildEvent>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QtCore/qbuffer.h>
#include <cstdlib>
#include <dust3d/animation/animation_generator.h>
#include <dust3d/animation/sound_event_detector.h>
#include <dust3d/animation/sound_generator.h>
#include <dust3d/base/debug.h>
#include <dust3d/base/ds3_file.h>
#include <dust3d/base/snapshot.h>
#include <dust3d/base/snapshot_xml.h>
#include <map>
#include <unordered_map>
#include <unordered_set>

LogBrowser* g_logBrowser = nullptr;
std::map<DocumentWindow*, dust3d::Uuid> g_documentWindows;
QTextBrowser* g_acknowlegementsWidget = nullptr;
AboutWidget* g_aboutWidget = nullptr;
QTextBrowser* g_contributorsWidget = nullptr;
QTextBrowser* g_supportersWidget = nullptr;

// Intentionally left blank. The overlay does not accept drops so the canvas can receive them directly.

void outputMessage(QtMsgType type, const QMessageLogContext& context, const QString& msg)
{
#if defined(Q_OS_ANDROID)
    int priority = ANDROID_LOG_DEBUG;
    if (type == QtWarningMsg)
        priority = ANDROID_LOG_WARN;
    else if (type == QtCriticalMsg)
        priority = ANDROID_LOG_ERROR;
    else if (type == QtFatalMsg)
        priority = ANDROID_LOG_FATAL;
    __android_log_print(priority, "Dust3D", "%s (%s:%d)", msg.toUtf8().constData(), context.file ? context.file : "", context.line);
#endif
    if (g_logBrowser)
        g_logBrowser->outputMessage(type, msg, context.file, context.line);
}

void DocumentWindow::ensureFileExtension(QString* filename, const QString& extension)
{
    if (!filename->endsWith(extension)) {
        filename->append(extension);
    }
}

QString DocumentWindow::exportedFilename(const QString& filename, const QString& extension)
{
    QString finalName = filename;
    if (!finalName.endsWith(extension))
        finalName += extension;
    if (finalName == extension)
        finalName = "Untitled" + finalName;
    return finalName;
}

const std::map<DocumentWindow*, dust3d::Uuid>& DocumentWindow::documentWindows()
{
    return g_documentWindows;
}

Document* DocumentWindow::document()
{
    return m_document;
}

void DocumentWindow::showAcknowlegements()
{
    if (!g_acknowlegementsWidget) {
        g_acknowlegementsWidget = new QTextBrowser;
        g_acknowlegementsWidget->setWindowTitle(applicationTitle(tr("Acknowlegements")));
        g_acknowlegementsWidget->setMinimumSize(QSize(600, 300));
        QFile file(":/ACKNOWLEDGEMENTS.html");
        file.open(QFile::ReadOnly | QFile::Text);
        QTextStream stream(&file);
        g_acknowlegementsWidget->setHtml(stream.readAll());
    }
    g_acknowlegementsWidget->show();
    g_acknowlegementsWidget->activateWindow();
    g_acknowlegementsWidget->raise();
}

void DocumentWindow::showContributors()
{
    if (!g_contributorsWidget) {
        g_contributorsWidget = new QTextBrowser;
        g_contributorsWidget->setWindowTitle(applicationTitle(tr("Contributors")));
        g_contributorsWidget->setMinimumSize(QSize(600, 300));
        QFile authors(":/AUTHORS");
        authors.open(QFile::ReadOnly | QFile::Text);
        QFile contributors(":/CONTRIBUTORS");
        contributors.open(QFile::ReadOnly | QFile::Text);
        g_contributorsWidget->setHtml("<h1>AUTHORS</h1><pre>" + authors.readAll() + "</pre><h1>CONTRIBUTORS</h1><pre>" + contributors.readAll() + "</pre>");
    }
    g_contributorsWidget->show();
    g_contributorsWidget->activateWindow();
    g_contributorsWidget->raise();
}

void DocumentWindow::showSupporters()
{
    if (!g_supportersWidget) {
        g_supportersWidget = new QTextBrowser;
        g_supportersWidget->setWindowTitle(applicationTitle(tr("Supporters")));
        g_supportersWidget->setMinimumSize(QSize(600, 300));
        QFile supporters(":/SUPPORTERS");
        supporters.open(QFile::ReadOnly | QFile::Text);
        g_supportersWidget->setHtml("<h1>SUPPORTERS</h1><pre>" + supporters.readAll() + "</pre>");
    }
    g_supportersWidget->show();
    g_supportersWidget->activateWindow();
    g_supportersWidget->raise();
}

void DocumentWindow::showAbout()
{
    if (!g_aboutWidget) {
        g_aboutWidget = new AboutWidget;
    }
    g_aboutWidget->show();
    g_aboutWidget->activateWindow();
    g_aboutWidget->raise();
}

size_t DocumentWindow::total()
{
    return g_documentWindows.size();
}

DocumentWindow::DocumentWindow()
{
#if defined(Q_OS_WASM)
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
#endif

    if (!g_logBrowser) {
        g_logBrowser = new LogBrowser;
        qInstallMessageHandler(&outputMessage);
    }

    g_documentWindows.insert({ this, dust3d::Uuid::createUuid() });

    setAcceptDrops(true);

    m_document = new Document;

    m_frontCanvasWidget = new SkeletonGraphicsWidget(m_document);
    m_frontCanvasWidget->setViewPlane(SkeletonGraphicsWidget::ViewPlane::Front);
    m_sideCanvasWidget = new SkeletonGraphicsWidget(m_document);
    m_sideCanvasWidget->setViewPlane(SkeletonGraphicsWidget::ViewPlane::Side);
    m_topCanvasWidget = new SkeletonGraphicsWidget(m_document);
    m_topCanvasWidget->setViewPlane(SkeletonGraphicsWidget::ViewPlane::Top);
    m_cutFaceCanvasWidget = new SkeletonGraphicsWidget(m_document);
    m_cutFaceCanvasWidget->setViewPlane(SkeletonGraphicsWidget::ViewPlane::CutFace);
    m_allCanvasWidgets = { m_frontCanvasWidget, m_sideCanvasWidget, m_topCanvasWidget, m_cutFaceCanvasWidget };
    m_canvasGraphicsWidget = m_frontCanvasWidget;

    QVBoxLayout* toolButtonLayout = new QVBoxLayout;
    toolButtonLayout->setSpacing(6);
    toolButtonLayout->setContentsMargins(6, 10, 6, 8);
    toolButtonLayout->setAlignment(Qt::AlignHCenter);

    m_addModeButton = new ToolbarButton(":/resources/toolbar_add_red.svg");
    m_addModeButton->setCheckable(true);
    m_addModeButton->setToolTip(tr("Add node to active viewport (A)"));

    m_selectModeButton = new ToolbarButton(":/resources/toolbar_pointer.svg");
    m_selectModeButton->setCheckable(true);
    m_selectModeButton->setToolTip(tr("Select / move nodes (S)"));

    m_xLockButton = new ToolbarButton();
    m_xLockButton->setToolTip(tr("X axis locker (X)"));
    updateXlockButtonState();

    m_yLockButton = new ToolbarButton();
    m_yLockButton->setToolTip(tr("Y axis locker (Y)"));
    updateYlockButtonState();

    m_zLockButton = new ToolbarButton();
    m_zLockButton->setToolTip(tr("Z axis locker (Z)"));
    updateZlockButtonState();

    m_radiusLockButton = new ToolbarButton();
    m_radiusLockButton->setToolTip(tr("Node radius locker"));
    updateRadiusLockButtonState();

    m_inprogressIndicator = new SpinnableToolbarIcon();
    updateInprogressIndicator();

    connect(m_document, &Document::meshGenerating, this, &DocumentWindow::updateInprogressIndicator);
    connect(m_document, &Document::rigGenerating, this, &DocumentWindow::updateInprogressIndicator);
    connect(m_document, &Document::resultMeshChanged, this, [=]() {
        m_isLastMeshGenerationSucceed = m_document->isMeshGenerationSucceed();
        updateInprogressIndicator();
    });
    connect(m_document, &Document::resultRigChanged, this, &DocumentWindow::updateInprogressIndicator);
    connect(m_document, &Document::resultComponentPreviewMeshesChanged, this, &DocumentWindow::generateComponentPreviewImages);
    connect(m_document, &Document::textureChanged, this, &DocumentWindow::generateComponentPreviewImages);
    connect(m_document, &Document::textureGenerating, this, &DocumentWindow::updateInprogressIndicator);
    connect(m_document, &Document::resultTextureChanged, this, &DocumentWindow::updateInprogressIndicator);

    toolButtonLayout->addWidget(m_addModeButton);
    toolButtonLayout->addWidget(m_selectModeButton);
    toolButtonLayout->addSpacing(14);
    toolButtonLayout->addWidget(m_xLockButton);
    toolButtonLayout->addWidget(m_yLockButton);
    toolButtonLayout->addWidget(m_zLockButton);
    toolButtonLayout->addWidget(m_radiusLockButton);
    toolButtonLayout->addSpacing(14);
    toolButtonLayout->addWidget(m_inprogressIndicator);

    QLabel* verticalLogoLabel = new QLabel;
    QImage verticalLogoImage;
    verticalLogoImage.load(":/resources/dust3d-vertical.png");
    verticalLogoLabel->setPixmap(QPixmap::fromImage(verticalLogoImage));

    QHBoxLayout* logoLayout = new QHBoxLayout;
    logoLayout->setAlignment(Qt::AlignHCenter);
    logoLayout->addWidget(verticalLogoLabel);
    logoLayout->setContentsMargins(0, 0, 0, 0);

    QVBoxLayout* mainLeftLayout = new QVBoxLayout;
    mainLeftLayout->setSpacing(0);
    mainLeftLayout->setContentsMargins(0, 0, 0, 0);
    mainLeftLayout->addLayout(toolButtonLayout);
    mainLeftLayout->addStretch();
    mainLeftLayout->addLayout(logoLayout);
    mainLeftLayout->addSpacing(10);

    m_turnaroundShortcutsOverlay = new TurnaroundOverlayWidget(this, this);
    m_turnaroundShortcutsOverlay->setVisible(false);

    m_modelRenderWidget = new ModelWidget;
    m_modelRenderWidget->setMoveAndZoomByWindow(false);
    m_modelRenderWidget->setAttribute(Qt::WA_TransparentForMouseEvents, false);
    m_modelRenderWidget->setAttribute(Qt::WA_AlwaysStackOnTop, false);
    m_modelRenderWidget->setNotGraphics(true);
    m_modelRenderWidget->enableMove(true);
    m_modelRenderWidget->enableZoom(true);
    m_modelRenderWidget->toggleWireframe();
    m_modelRenderWidget->disableCullFace();
    m_modelRenderWidget->setEyePosition(QVector3D(0.0, 0.0, -2.8));
    m_modelRenderWidget->setMoveToPosition(QVector3D(0.0, 0.0, 0.0));

    auto makeViewportFrame = [this](const QString& title, QWidget* content, SkeletonGraphicsWidget* canvasWidget, bool allowMaximize, const std::function<void()>& onReset = nullptr, const QString& resetTip = QString()) -> QFrame* {
        QFrame* frame = new QFrame;
        frame->setObjectName("viewportFrame");
        frame->setMinimumSize(140, 140);
        frame->setStyleSheet("QFrame#viewportFrame { background: #1e1e1e; border: 1px solid #383838; }");

        QWidget* header = new QWidget;
        header->setFixedHeight(30);
        header->setFocusPolicy(Qt::NoFocus);
        header->setStyleSheet("QWidget { background: #242424; border-bottom: 1px solid #323232; }");
        QHBoxLayout* headerLayout = new QHBoxLayout(header);
        headerLayout->setContentsMargins(10, 0, 6, 0);
        headerLayout->setSpacing(4);
        QLabel* titleLabel = new QLabel(title);
        titleLabel->setStyleSheet("QLabel { color: #cccccc; font-size: 12px; font-weight: 600; border: none; background: transparent; }");
        headerLayout->addWidget(titleLabel);
        headerLayout->addStretch();

        if (onReset) {
            QToolButton* resetBtn = new QToolButton;
            resetBtn->setIcon(Theme::awesome()->icon(fa::crosshairs));
            resetBtn->setIconSize(QSize(14, 14));
            resetBtn->setFixedSize(26, 26);
            resetBtn->setStyleSheet("QToolButton { padding: 0px; min-height: 0px; border-radius: 4px; }");
            resetBtn->setFocusPolicy(Qt::NoFocus);
            resetBtn->setAutoRaise(true);
            resetBtn->setToolTip(resetTip);
            connect(resetBtn, &QToolButton::clicked, this, onReset);
            headerLayout->addWidget(resetBtn);
        }

        if (allowMaximize) {
            QToolButton* maxBtn = new QToolButton;
            maxBtn->setIcon(Theme::awesome()->icon(fa::expand));
            maxBtn->setIconSize(QSize(14, 14));
            maxBtn->setFixedSize(26, 26);
            maxBtn->setStyleSheet("QToolButton { padding: 0px; min-height: 0px; border-radius: 4px; }");
            maxBtn->setFocusPolicy(Qt::NoFocus);
            maxBtn->setAutoRaise(true);
            maxBtn->setToolTip(tr("Maximize / Restore Viewport (Tab)"));
            connect(maxBtn, &QToolButton::clicked, this, [this, frame]() {
                toggleMaximizeViewport(frame);
            });
            headerLayout->addWidget(maxBtn);
            m_viewportMaxButtons[frame] = maxBtn;
        }

        QVBoxLayout* frameLayout = new QVBoxLayout(frame);
        frameLayout->setContentsMargins(1, 1, 1, 1);
        frameLayout->setSpacing(0);
        frameLayout->addWidget(header);
        frameLayout->addWidget(content, 1);

        if (nullptr != canvasWidget)
            m_viewportFrames[canvasWidget] = frame;
        return frame;
    };

    m_frontFrame = makeViewportFrame(
        tr("Front (XY)"), m_frontCanvasWidget, m_frontCanvasWidget, true,
        [this]() { m_frontCanvasWidget->resetViewTransform(); }, tr("Reset View (Home)"));
    m_sideFrame = makeViewportFrame(
        tr("Side (ZY)"), m_sideCanvasWidget, m_sideCanvasWidget, true,
        [this]() { m_sideCanvasWidget->resetViewTransform(); }, tr("Reset View (Home)"));
    m_topFrame = makeViewportFrame(
        tr("Top (XZ)"), m_topCanvasWidget, m_topCanvasWidget, true,
        [this]() { m_topCanvasWidget->resetViewTransform(); }, tr("Reset View (Home)"));
    m_perspectiveFrame = makeViewportFrame(
        tr("3D View"), m_modelRenderWidget, nullptr, true,
        [this]() {
            m_modelRenderWidget->setXRotation(ModelWidget::m_defaultXRotation);
            m_modelRenderWidget->setYRotation(ModelWidget::m_defaultYRotation);
            m_modelRenderWidget->setZRotation(ModelWidget::m_defaultZRotation);
            m_modelRenderWidget->setEyePosition(QVector3D(0.0, 0.0, -2.8));
            m_modelRenderWidget->setMoveToPosition(QVector3D(0.0, 0.0, 0.0));
        },
        tr("Reset 3D View"));
    QFrame* cutFaceFrame = makeViewportFrame(
        tr("Cut Face (2D)"), m_cutFaceCanvasWidget, m_cutFaceCanvasWidget, false,
        [this]() { m_cutFaceCanvasWidget->resetViewTransform(); }, tr("Reset View (Home)"));

    m_topRowSplitter = new QSplitter(Qt::Horizontal);
    m_topRowSplitter->setChildrenCollapsible(false);
    m_topRowSplitter->addWidget(m_frontFrame);
    m_topRowSplitter->addWidget(m_sideFrame);
    m_topRowSplitter->setSizes({ 500, 500 });

    m_bottomRowSplitter = new QSplitter(Qt::Horizontal);
    m_bottomRowSplitter->setChildrenCollapsible(false);
    m_bottomRowSplitter->addWidget(m_topFrame);
    m_bottomRowSplitter->addWidget(m_perspectiveFrame);
    m_bottomRowSplitter->setSizes({ 500, 500 });

    connect(m_topRowSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (m_syncingSplitters)
            return;
        m_syncingSplitters = true;
        m_bottomRowSplitter->setSizes(m_topRowSplitter->sizes());
        m_syncingSplitters = false;
    });
    connect(m_bottomRowSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (m_syncingSplitters)
            return;
        m_syncingSplitters = true;
        m_topRowSplitter->setSizes(m_bottomRowSplitter->sizes());
        m_syncingSplitters = false;
    });

    m_quadVerticalSplitter = new QSplitter(Qt::Vertical);
    m_quadVerticalSplitter->setChildrenCollapsible(false);
    m_quadVerticalSplitter->addWidget(m_topRowSplitter);
    m_quadVerticalSplitter->addWidget(m_bottomRowSplitter);
    m_quadVerticalSplitter->setSizes({ 500, 500 });

    m_workspaceStack = new QStackedWidget;
    m_workspaceStack->addWidget(m_quadVerticalSplitter);
    m_workspaceStack->addWidget(cutFaceFrame);
    m_workspaceStack->setCurrentIndex(0);

    for (SkeletonGraphicsWidget* canvas : m_allCanvasWidgets)
        canvas->setModelWidget(m_modelRenderWidget);

    m_partManageWidget = new PartManageWidget(m_document);
    m_cutFaceManageWidget = new CutFaceManageWidget(m_document);
    m_boneManageWidget = new BoneManageWidget(m_document);
    m_boneManageWidget->setSkeletonGraphicsWidget(m_canvasGraphicsWidget);
    m_animationManageWidget = new AnimationManageWidget(m_document);
    m_inspectorWidget = new InspectorWidget(m_document);

    // Connect bone selection changes to animation widget for bone weight visualization
    connect(m_boneManageWidget, &BoneManageWidget::boneSelectionChanged,
        m_animationManageWidget, &AnimationManageWidget::onSelectedBoneChanged);

    m_sidebarTabWidget = new QTabWidget;
    m_sidebarTabWidget->setDocumentMode(true);
    m_sidebarTabWidget->setTabPosition(QTabWidget::North);
    m_sidebarTabWidget->setElideMode(Qt::ElideRight);
    m_sidebarTabWidget->setMinimumHeight(120);
    m_sidebarTabWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_sidebarTabWidget->tabBar()->setExpanding(true);
    m_sidebarTabWidget->tabBar()->setUsesScrollButtons(false);
    m_sidebarTabWidget->addTab(m_partManageWidget, tr("Parts"));
    m_sidebarTabWidget->addTab(m_cutFaceManageWidget, tr("Cut Faces"));
    m_sidebarTabWidget->addTab(m_boneManageWidget, tr("Bones"));
    m_sidebarTabWidget->addTab(m_animationManageWidget, tr("Anim"));

    QWidget* inspectorHeader = new QWidget;
    inspectorHeader->setFixedHeight(30);
    inspectorHeader->setFocusPolicy(Qt::NoFocus);
    inspectorHeader->setStyleSheet("QWidget { background: #262626; border-top: 1px solid #353535; border-bottom: 1px solid #353535; }");
    QHBoxLayout* inspectorHeaderLayout = new QHBoxLayout(inspectorHeader);
    inspectorHeaderLayout->setContentsMargins(10, 0, 10, 0);
    QLabel* inspectorTitle = new QLabel(tr("Properties"));
    inspectorTitle->setStyleSheet("QLabel { color: #e0e0e0; font-size: 12px; font-weight: 600; border: none; background: transparent; }");
    inspectorHeaderLayout->addWidget(inspectorTitle);
    inspectorHeaderLayout->addStretch();

    QWidget* inspectorPanel = new QWidget;
    inspectorPanel->setMinimumHeight(120);
    inspectorPanel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    QVBoxLayout* inspectorPanelLayout = new QVBoxLayout(inspectorPanel);
    inspectorPanelLayout->setContentsMargins(0, 0, 0, 0);
    inspectorPanelLayout->setSpacing(0);
    inspectorPanelLayout->addWidget(inspectorHeader);
    inspectorPanelLayout->addWidget(m_inspectorWidget, 1);

    QSplitter* sidebarVerticalSplitter = new QSplitter(Qt::Vertical);
    sidebarVerticalSplitter->setChildrenCollapsible(false);
    sidebarVerticalSplitter->setHandleWidth(6);
    sidebarVerticalSplitter->addWidget(m_sidebarTabWidget);
    sidebarVerticalSplitter->addWidget(inspectorPanel);
    sidebarVerticalSplitter->setStretchFactor(0, 1);
    sidebarVerticalSplitter->setStretchFactor(1, 1);
    sidebarVerticalSplitter->setSizes({ 360, 360 });

    m_unifiedSidebar = new QWidget;
    m_unifiedSidebar->setObjectName("unifiedSidebar");
    m_unifiedSidebar->setMinimumWidth(320);
    m_unifiedSidebar->setStyleSheet("QWidget#unifiedSidebar { background: #232323; border-left: 1px solid #383838; }");
    QVBoxLayout* sidebarLayout = new QVBoxLayout(m_unifiedSidebar);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    sidebarLayout->setSpacing(0);
    sidebarLayout->addWidget(sidebarVerticalSplitter);

    connect(m_sidebarTabWidget, &QTabWidget::currentChanged, this, [this](int index) {
        onCutFacesDockerVisibilityChanged(index == 1);
        onBonesDockerVisibilityChanged(index == 2);
        onAnimationsDockerVisibilityChanged(index == 3);
    });

    // Compact Viewport Toolbar
    QWidget* viewportToolbar = new QWidget;
    viewportToolbar->setMinimumHeight(42);
    viewportToolbar->setStyleSheet("QWidget { background: #262626; border-bottom: 1px solid #383838; }");
    QHBoxLayout* viewportToolbarLayout = new QHBoxLayout(viewportToolbar);
    viewportToolbarLayout->setContentsMargins(8, 5, 8, 5);
    viewportToolbarLayout->setSpacing(6);

    auto createViewportToolButton = [](const QString& text, bool checkable, const QString& tip) {
        QToolButton* btn = new QToolButton;
        btn->setText(text);
        btn->setCheckable(checkable);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(tip);
        return btn;
    };

    m_toolbarQuadViewButton = createViewportToolButton(tr("Quad"), true, tr("Show all 4 viewports"));
    m_toolbarFrontViewButton = createViewportToolButton(tr("Front"), true, tr("Focus Front (XY) viewport"));
    m_toolbarSideViewButton = createViewportToolButton(tr("Side"), true, tr("Focus Side (ZY) viewport"));
    m_toolbarTopViewButton = createViewportToolButton(tr("Top"), true, tr("Focus Top (XZ) viewport"));
    m_toolbar3dViewButton = createViewportToolButton(tr("3D"), true, tr("Focus 3D viewport"));

    QFrame* toolbarSep1 = new QFrame;
    toolbarSep1->setFrameShape(QFrame::VLine);
    toolbarSep1->setFixedWidth(1);
    toolbarSep1->setStyleSheet("QFrame { background: #3f3f3f; }");

    m_toolbarWireframeButton = createViewportToolButton(tr("Wire"), true, tr("Toggle 3D Wireframe (W)"));
    m_toolbarColorButton = createViewportToolButton(tr("Color"), true, tr("Toggle Color / Shading"));
    m_toolbarSnapGridButton = createViewportToolButton(tr("Snap"), true, tr("Snap to Grid (Shift+Tab; hold Ctrl to toggle temporarily)"));

    m_toolbarSidebarButton = createViewportToolButton(tr("Sidebar"), true, tr("Show / Hide Inspector & Panels"));
    m_toolbarSidebarButton->setChecked(true);

    viewportToolbarLayout->addWidget(m_toolbarQuadViewButton);
    viewportToolbarLayout->addWidget(m_toolbarFrontViewButton);
    viewportToolbarLayout->addWidget(m_toolbarSideViewButton);
    viewportToolbarLayout->addWidget(m_toolbarTopViewButton);
    viewportToolbarLayout->addWidget(m_toolbar3dViewButton);
    viewportToolbarLayout->addSpacing(2);
    viewportToolbarLayout->addWidget(toolbarSep1);
    viewportToolbarLayout->addSpacing(2);
    viewportToolbarLayout->addWidget(m_toolbarWireframeButton);
    viewportToolbarLayout->addWidget(m_toolbarColorButton);
    viewportToolbarLayout->addWidget(m_toolbarSnapGridButton);
    viewportToolbarLayout->addStretch();
    viewportToolbarLayout->addWidget(m_toolbarSidebarButton);

    connect(m_toolbarQuadViewButton, &QToolButton::clicked, this, [this]() {
        setSoleViewport(nullptr);
    });
    connect(m_toolbarFrontViewButton, &QToolButton::clicked, this, [this]() {
        setSoleViewport(m_frontFrame);
    });
    connect(m_toolbarSideViewButton, &QToolButton::clicked, this, [this]() {
        setSoleViewport(m_sideFrame);
    });
    connect(m_toolbarTopViewButton, &QToolButton::clicked, this, [this]() {
        setSoleViewport(m_topFrame);
    });
    connect(m_toolbar3dViewButton, &QToolButton::clicked, this, [this]() {
        setSoleViewport(m_perspectiveFrame);
    });
    connect(m_toolbarWireframeButton, &QToolButton::clicked, this, [this]() {
        m_modelRenderWidget->toggleWireframe();
        m_boneManageWidget->setWireframeVisible(m_modelRenderWidget->isWireframeVisible());
        updateViewportToolbarState();
    });
    connect(m_toolbarColorButton, &QToolButton::clicked, this, [this]() {
        toggleRenderColor();
        updateViewportToolbarState();
    });
    connect(m_toolbarSnapGridButton, &QToolButton::clicked, this, [this](bool checked) {
        setSnapToGrid(checked);
    });
    connect(m_toolbarSidebarButton, &QToolButton::clicked, this, [this](bool checked) {
        if (m_unifiedSidebar)
            m_unifiedSidebar->setVisible(checked);
        updateViewportToolbarState();
    });

    // Cut Face Editing Mode Top Banner
    m_cutFaceBanner = new QWidget;
    m_cutFaceBanner->setStyleSheet("QWidget { background: #2d2623; border-left: 3px solid #fc6621; border-bottom: 1px solid #3f3835; }");
    QHBoxLayout* bannerLayout = new QHBoxLayout(m_cutFaceBanner);
    bannerLayout->setContentsMargins(10, 4, 10, 4);
    bannerLayout->setSpacing(12);

    m_cutFaceBannerLabel = new QLabel(tr("Editing Cut Face"));
    m_cutFaceBannerLabel->setStyleSheet("QLabel { font-weight: 600; color: #f6ede8; border: none; background: transparent; }");
    QPushButton* cutFaceBannerBackButton = new QPushButton(tr("Back to Model"));
    cutFaceBannerBackButton->setFocusPolicy(Qt::NoFocus);
    cutFaceBannerBackButton->setStyleSheet("QPushButton { background: #3e3531; border: 1px solid #594b45; border-radius: 3px; padding: 3px 10px; } QPushButton:hover { background: #4d413b; }");

    bannerLayout->addWidget(m_cutFaceBannerLabel);
    bannerLayout->addStretch();
    bannerLayout->addWidget(cutFaceBannerBackButton);
    m_cutFaceBanner->hide();

    connect(cutFaceBannerBackButton, &QPushButton::clicked, this, [this]() {
        if (m_sidebarTabWidget)
            m_sidebarTabWidget->setCurrentIndex(0);
        m_document->setCutFaceEditMode(false);
    });

    QWidget* centerWorkspace = new QWidget;
    QVBoxLayout* canvasLayout = new QVBoxLayout(centerWorkspace);
    canvasLayout->setSpacing(0);
    canvasLayout->setContentsMargins(0, 0, 0, 0);
    canvasLayout->addWidget(viewportToolbar);
    canvasLayout->addWidget(m_cutFaceBanner);
    canvasLayout->addWidget(m_workspaceStack, 1);

    m_mainHorizontalSplitter = new QSplitter(Qt::Horizontal);
    m_mainHorizontalSplitter->setChildrenCollapsible(false);
    m_mainHorizontalSplitter->addWidget(centerWorkspace);
    m_mainHorizontalSplitter->addWidget(m_unifiedSidebar);
    m_mainHorizontalSplitter->setStretchFactor(0, 1);
    m_mainHorizontalSplitter->setStretchFactor(1, 0);
    m_mainHorizontalSplitter->setSizes({ 920, 360 });

    // Bottom Status Bar
    m_statusSelectionLabel = new QLabel;
    m_statusSelectionLabel->setStyleSheet("QLabel { padding: 0 6px; color: #c8c8c8; }");
    m_statusMeshLabel = new QLabel;
    m_statusMeshLabel->setStyleSheet("QLabel { padding: 0 8px; color: #a8c4a8; }");
    statusBar()->setSizeGripEnabled(false);
    statusBar()->addWidget(m_statusSelectionLabel, 1);
    statusBar()->addPermanentWidget(m_statusMeshLabel);

    QWidget* leftToolPanel = new QWidget;
    leftToolPanel->setObjectName("leftToolShelf");
    leftToolPanel->setStyleSheet(
        "QWidget#leftToolShelf { background: #222222; border-right: 1px solid #353535; }"
        "QWidget#leftToolShelf QPushButton { border: none; border-radius: 6px; padding: 0px; min-height: 0px; min-width: 0px; background: transparent; }"
        "QWidget#leftToolShelf QPushButton:hover { background: #323232; }"
        "QWidget#leftToolShelf QPushButton:checked { background: #3b2d26; border-left: 3px solid #fc6621; }");
    leftToolPanel->setLayout(mainLeftLayout);
    m_leftToolPanel = leftToolPanel;

    QHBoxLayout* mainLayout = new QHBoxLayout;
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->addWidget(leftToolPanel);
    mainLayout->addWidget(m_mainHorizontalSplitter, 1);

    QWidget* centralWidget = new QWidget;
    centralWidget->setLayout(mainLayout);

    setCentralWidget(centralWidget);
    setWindowTitle(APP_NAME);

    m_fileMenu = menuBar()->addMenu(tr("&File"));

    m_newDocumentAction = m_fileMenu->addAction(tr("&New Window"),
        this, &DocumentWindow::newWindow,
        QKeySequence::New);

    m_openAction = m_fileMenu->addAction(tr("&Open..."),
        this, &DocumentWindow::open,
        QKeySequence::Open);

#if !defined(Q_OS_WASM)
    // another document into this one, as a group: a head on a body, a weapon in a hand, a
    // hairstyle on a head
    m_fileMenu->addAction(tr("Import Document..."), this, &DocumentWindow::importDocument);
#endif

    m_saveAction = m_fileMenu->addAction(tr("&Save"),
        this, &DocumentWindow::save,
        QKeySequence::Save);

#if defined(Q_OS_WASM)
#else
    m_saveAsAction = new QAction(tr("Save As..."), this);
    connect(m_saveAsAction, &QAction::triggered, this, &DocumentWindow::saveAs, Qt::QueuedConnection);
    m_fileMenu->addAction(m_saveAsAction);

    m_saveAllAction = new QAction(tr("Save All"), this);
    connect(m_saveAllAction, &QAction::triggered, this, &DocumentWindow::saveAll, Qt::QueuedConnection);
    m_fileMenu->addAction(m_saveAllAction);
#endif

    m_fileMenu->addSeparator();

    m_exportAsObjAction = new QAction(tr("Export as OBJ..."), this);
    connect(m_exportAsObjAction, &QAction::triggered, this, &DocumentWindow::exportObjResult, Qt::QueuedConnection);
    m_fileMenu->addAction(m_exportAsObjAction);

    m_exportAsGlbAction = new QAction(tr("Export as GLB..."), this);
    connect(m_exportAsGlbAction, &QAction::triggered, this, &DocumentWindow::exportGlbResult, Qt::QueuedConnection);
    m_fileMenu->addAction(m_exportAsGlbAction);

#if defined(Q_OS_WASM)
#else
    m_exportAsFbxAction = new QAction(tr("Export as FBX..."), this);
    connect(m_exportAsFbxAction, &QAction::triggered, this, &DocumentWindow::exportFbxResult, Qt::QueuedConnection);
    m_fileMenu->addAction(m_exportAsFbxAction);
#endif

    m_fileMenu->addSeparator();

    m_exportAsGlbAndWavsAction = new QAction(tr("Export as GLB and WAVs..."), this);
    connect(m_exportAsGlbAndWavsAction, &QAction::triggered, this, &DocumentWindow::exportGlbAndWavsResult, Qt::QueuedConnection);
    m_fileMenu->addAction(m_exportAsGlbAndWavsAction);

#if defined(Q_OS_WASM)
#else
    m_exportAsFbxAndWavsAction = new QAction(tr("Export as FBX and WAVs..."), this);
    connect(m_exportAsFbxAndWavsAction, &QAction::triggered, this, &DocumentWindow::exportFbxAndWavsResult, Qt::QueuedConnection);
    m_fileMenu->addAction(m_exportAsFbxAndWavsAction);
#endif

    m_fileMenu->addSeparator();

    m_changeTurnaroundAction = new QAction(tr("Change Background Image..."), this);
    connect(m_changeTurnaroundAction, &QAction::triggered, this, &DocumentWindow::changeTurnaround, Qt::QueuedConnection);
    m_fileMenu->addAction(m_changeTurnaroundAction);

    m_eraseTurnaroundAction = new QAction(tr("Erase Background Image"), this);
    connect(m_eraseTurnaroundAction, &QAction::triggered, this, &DocumentWindow::eraseTurnaround, Qt::QueuedConnection);
    m_fileMenu->addAction(m_eraseTurnaroundAction);

    m_fileMenu->addSeparator();

#if defined(Q_OS_WASM)
#else
    for (int i = 0; i < Preferences::instance().maxRecentFiles(); ++i) {
        QAction* action = new QAction(this);
        action->setVisible(false);
        connect(action, &QAction::triggered, this, &DocumentWindow::openRecentFile, Qt::QueuedConnection);
        m_recentFileActions.push_back(action);
        m_fileMenu->addAction(action);
    }
    m_clearRecentFilesAction = new QAction(tr("Clear Recent Files"), this);
    connect(m_clearRecentFilesAction, &QAction::triggered, this, [=]() {
        Preferences::instance().clearRecentFileList();
        updateRecentFileActions();
    });
    m_fileMenu->addAction(m_clearRecentFilesAction);
    m_recentFileSeparatorAction = m_fileMenu->addSeparator();
    m_recentFileSeparatorAction->setVisible(false);
    updateRecentFileActions();

    m_quitAction = m_fileMenu->addAction(tr("&Quit"),
        this, &DocumentWindow::close,
        QKeySequence::Quit);
#endif

    connect(m_fileMenu, &QMenu::aboutToShow, [=]() {
        m_exportAsObjAction->setEnabled(m_canvasGraphicsWidget->hasItems());
        m_exportAsGlbAction->setEnabled(m_canvasGraphicsWidget->hasItems() && m_document->isExportReady());
        m_exportAsFbxAction->setEnabled(m_canvasGraphicsWidget->hasItems() && m_document->isExportReady());
    });

    m_editMenu = menuBar()->addMenu(tr("&Edit"));

    m_undoAction = new QAction(tr("&Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setShortcutContext(Qt::WidgetShortcut); // shortcut handled by QShortcut below
    connect(m_undoAction, &QAction::triggered, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutUndo();
    });
    m_editMenu->addAction(m_undoAction);

    m_redoAction = new QAction(tr("&Redo"), this);
    m_redoAction->setShortcuts({ QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::Key_Y) });
    m_redoAction->setShortcutContext(Qt::WidgetShortcut); // shortcut handled by QShortcut below
    connect(m_redoAction, &QAction::triggered, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutRedo();
    });
    m_editMenu->addAction(m_redoAction);

    m_editMenu->addSeparator();

    m_cutAction = new QAction(tr("Cu&t"), this);
    m_cutAction->setShortcut(QKeySequence::Cut);
    m_cutAction->setShortcutContext(Qt::WidgetShortcut); // shortcut handled by QShortcut below
    connect(m_cutAction, &QAction::triggered, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutCut();
    });
    m_editMenu->addAction(m_cutAction);

    m_copyAction = new QAction(tr("&Copy"), this);
    m_copyAction->setShortcut(QKeySequence::Copy);
    m_copyAction->setShortcutContext(Qt::WidgetShortcut); // shortcut handled by QShortcut below
    connect(m_copyAction, &QAction::triggered, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutCopy();
    });
    m_editMenu->addAction(m_copyAction);

    m_pasteAction = new QAction(tr("&Paste"), this);
    m_pasteAction->setShortcut(QKeySequence::Paste);
    m_pasteAction->setShortcutContext(Qt::WidgetShortcut); // shortcut handled by QShortcut below
    connect(m_pasteAction, &QAction::triggered, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutPaste();
    });
    m_editMenu->addAction(m_pasteAction);

    m_deleteAction = new QAction(tr("&Delete"), this);
    m_deleteAction->setShortcut(QKeySequence::Delete);
    m_deleteAction->setShortcutContext(Qt::WidgetShortcut); // shortcut handled by QShortcut below
    connect(m_deleteAction, &QAction::triggered, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutDelete();
    });
    m_editMenu->addAction(m_deleteAction);

    m_editMenu->addSeparator();

    m_editMenu->addAction(tr("Add Human Head"), this, &DocumentWindow::addHumanHead);

    m_editMenu->addSeparator();

    m_selectAllAction = new QAction(tr("Select &All"), this);
    m_selectAllAction->setShortcut(QKeySequence::SelectAll);
    m_selectAllAction->setShortcutContext(Qt::WidgetShortcut); // shortcut handled by QShortcut below
    connect(m_selectAllAction, &QAction::triggered, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutSelectAll();
    });
    m_editMenu->addAction(m_selectAllAction);

    // The QAction shortcuts above are set to WidgetShortcut so the action's
    // enabled state does not gate the key binding.  Always-active QShortcut
    // objects are registered in initializeShortcuts() to own the actual
    // keyboard handling for the Edit menu commands.

    connect(m_editMenu, &QMenu::aboutToShow, [=]() {
        m_undoAction->setEnabled(m_document->undoable());
        m_redoAction->setEnabled(m_document->redoable());
        m_cutAction->setEnabled(m_canvasGraphicsWidget->hasSelection());
        m_copyAction->setEnabled(m_canvasGraphicsWidget->hasNodeSelection());
        m_pasteAction->setEnabled(m_document->hasPastableNodesInClipboard());
        m_deleteAction->setEnabled(m_canvasGraphicsWidget->hasSelection());
        m_selectAllAction->setEnabled(m_canvasGraphicsWidget->hasItems());
    });

    m_viewMenu = menuBar()->addMenu(tr("&View"));

    m_toggleWireframeAction = new QAction(tr("Toggle Wireframe"), this);
    m_toggleWireframeAction->setShortcut(Qt::Key_W);
    connect(m_toggleWireframeAction, &QAction::triggered, [=]() {
        m_modelRenderWidget->toggleWireframe();
        m_boneManageWidget->setWireframeVisible(m_modelRenderWidget->isWireframeVisible());
        updateViewportToolbarState();
    });
    m_viewMenu->addAction(m_toggleWireframeAction);

    m_toggleColorAction = new QAction(tr("Toggle Color"), this);
    connect(m_toggleColorAction, &QAction::triggered, this, [=]() {
        toggleRenderColor();
        updateViewportToolbarState();
    });
    m_viewMenu->addAction(m_toggleColorAction);

    m_toggleSnapToGridAction = new QAction(tr("Snap to Grid"), this);
    m_toggleSnapToGridAction->setCheckable(true);
    m_toggleSnapToGridAction->setChecked(m_snapToGrid);
    connect(m_toggleSnapToGridAction, &QAction::triggered, this, [this](bool checked) {
        setSnapToGrid(checked);
    });
    m_viewMenu->addAction(m_toggleSnapToGridAction);

    // The atlas of the document: its size, and the soft light painted into its colour
    {
        QMenu* sizeMenu = m_viewMenu->addMenu(tr("Texture Size"));
        QActionGroup* sizeGroup = new QActionGroup(this);
        std::vector<std::pair<QAction*, int>> sizeActions;
        for (int size : { 0, 256, 512, 1024, 2048, 4096 }) {
            QAction* action = sizeMenu->addAction(0 == size ? tr("Default") : QString("%1 x %1").arg(size));
            action->setCheckable(true);
            sizeGroup->addAction(action);
            connect(action, &QAction::triggered, this, [=]() {
                m_document->setTextureSize(size);
                m_document->saveSnapshot();
            });
            sizeActions.push_back({ action, size });
        }
        QMenu* shadingMenu = m_viewMenu->addMenu(tr("Painted Shading"));
        shadingMenu->setToolTipsVisible(true);
        QActionGroup* shadingGroup = new QActionGroup(this);
        std::vector<std::pair<QAction*, float>> shadingActions;
        const std::pair<QString, float> levels[] = { { tr("Off"), 0.0f }, { tr("Light"), 0.4f }, { tr("Medium"), 0.7f }, { tr("Strong"), 1.0f } };
        for (const auto& level : levels) {
            QAction* action = shadingMenu->addAction(level.first);
            action->setCheckable(true);
            action->setToolTip(tr("Soft light painted into the colour texture, as on a hand painted low poly model:\ncreases and undersides darker, what faces up lighter"));
            shadingGroup->addAction(action);
            float amount = level.second;
            connect(action, &QAction::triggered, this, [=]() {
                m_document->setTextureShading(amount);
                m_document->saveSnapshot();
            });
            shadingActions.push_back({ action, amount });
        }
        auto showSettings = [=]() {
            for (const auto& it : sizeActions)
                it.first->setChecked(it.second == m_document->textureSize());
            const QAction* nearest = nullptr;
            float nearestDistance = 10.0f;
            for (const auto& it : shadingActions) {
                float distance = std::abs(it.second - m_document->textureShading());
                if (distance < nearestDistance) {
                    nearestDistance = distance;
                    nearest = it.first;
                }
            }
            for (const auto& it : shadingActions)
                it.first->setChecked(it.first == nearest);
        };
        connect(m_document, &Document::textureSettingsChanged, this, showSettings);
        showSettings();
    }

    m_viewMenu->addSeparator();
    {
        QMenu* languageMenu = m_viewMenu->addMenu(tr("Language"));
        QActionGroup* languageGroup = new QActionGroup(this);
        const std::pair<QString, QString> languages[] = {
            { tr("System Default"), QString() },
            { QStringLiteral("English"), QStringLiteral("en") },
            { QStringLiteral("简体中文"), QStringLiteral("zh_CN") },
        };
        QString currentLanguage = Preferences::instance().language();
        for (const auto& entry : languages) {
            QAction* action = languageMenu->addAction(entry.first);
            action->setCheckable(true);
            action->setChecked(currentLanguage == entry.second);
            languageGroup->addAction(action);
            QString langCode = entry.second;
            connect(action, &QAction::triggered, this, [this, langCode]() {
                Preferences::instance().setLanguage(langCode);
                Preferences::instance().sync();
                QMessageBox::information(this, tr("Language"),
                    tr("Language preference saved. Please restart Dust3D for the change to take effect."));
            });
        }
    }

    m_windowMenu = menuBar()->addMenu(tr("&Window"));

    m_showPartsListAction = new QAction(tr("Parts"), this);
    connect(m_showPartsListAction, &QAction::triggered, [=]() {
        if (m_unifiedSidebar)
            m_unifiedSidebar->show();
        if (m_sidebarTabWidget)
            m_sidebarTabWidget->setCurrentIndex(0);
        updateViewportToolbarState();
    });
    m_windowMenu->addAction(m_showPartsListAction);

    m_showPropertiesAction = new QAction(tr("Properties"), this);
    connect(m_showPropertiesAction, &QAction::triggered, [=]() {
        if (m_unifiedSidebar)
            m_unifiedSidebar->show();
        updateViewportToolbarState();
    });
    m_windowMenu->addAction(m_showPropertiesAction);

    m_showCutFacesListAction = new QAction(tr("Cut Faces"), this);
    connect(m_showCutFacesListAction, &QAction::triggered, [=]() {
        if (m_unifiedSidebar)
            m_unifiedSidebar->show();
        if (m_sidebarTabWidget)
            m_sidebarTabWidget->setCurrentIndex(1);
        updateViewportToolbarState();
    });
    m_windowMenu->addAction(m_showCutFacesListAction);

    m_showBonesListAction = new QAction(tr("Bones"), this);
    connect(m_showBonesListAction, &QAction::triggered, [=]() {
        if (m_unifiedSidebar)
            m_unifiedSidebar->show();
        if (m_sidebarTabWidget)
            m_sidebarTabWidget->setCurrentIndex(2);
        updateViewportToolbarState();
    });
    m_windowMenu->addAction(m_showBonesListAction);

    m_showAnimationsListAction = new QAction(tr("Animations"), this);
    connect(m_showAnimationsListAction, &QAction::triggered, [=]() {
        if (m_unifiedSidebar)
            m_unifiedSidebar->show();
        if (m_sidebarTabWidget)
            m_sidebarTabWidget->setCurrentIndex(3);
        updateViewportToolbarState();
    });
    m_windowMenu->addAction(m_showAnimationsListAction);

    QMenu* dialogsMenu = m_windowMenu->addMenu(tr("Dialogs"));
    connect(dialogsMenu, &QMenu::aboutToShow, [=]() {
        dialogsMenu->clear();
        if (this->m_dialogs.empty()) {
            QAction* action = dialogsMenu->addAction(tr("None"));
            action->setEnabled(false);
            return;
        }
        for (const auto& dialog : this->m_dialogs) {
            QAction* action = dialogsMenu->addAction(dialog->windowTitle());
            connect(action, &QAction::triggered, [=]() {
                dialog->show();
                dialog->raise();
            });
        }
    });

    m_showDebugDialogAction = new QAction(tr("Debug"), this);
    connect(m_showDebugDialogAction, &QAction::triggered, g_logBrowser, &LogBrowser::showDialog);
    m_windowMenu->addAction(m_showDebugDialogAction);

    m_windowMenu->addSeparator();

    m_workflowReplayAction = new QAction(tr("Replay Steps"), this);
    m_workflowReplayAction->setEnabled(false);
    connect(m_workflowReplayAction, &QAction::triggered, this, [=]() {
        StepsReplayWindow* demoFlow = new StepsReplayWindow(m_document, this);
        demoFlow->setAttribute(Qt::WA_DeleteOnClose);
        demoFlow->show();
    });
    m_windowMenu->addAction(m_workflowReplayAction);

    m_helpMenu = menuBar()->addMenu(tr("&Help"));

    m_gotoHomepageAction = new QAction(tr("Dust3D Homepage"), this);
    connect(m_gotoHomepageAction, &QAction::triggered, this, &DocumentWindow::gotoHomepage);
    m_helpMenu->addAction(m_gotoHomepageAction);

    m_aboutAction = new QAction(tr("About"), this);
    connect(m_aboutAction, &QAction::triggered, this, &DocumentWindow::about);
    m_helpMenu->addAction(m_aboutAction);

    m_reportIssuesAction = new QAction(tr("Report Issues"), this);
    connect(m_reportIssuesAction, &QAction::triggered, this, &DocumentWindow::reportIssues);
    m_helpMenu->addAction(m_reportIssuesAction);

    QAction* donateHelpAction = new QAction(tr("Donate"), this);
    connect(donateHelpAction, &QAction::triggered, this, [=]() {
        QDesktopServices::openUrl(QUrl("https://fund.dust3d.org"));
    });
    m_helpMenu->addAction(donateHelpAction);

    m_helpMenu->addSeparator();

    m_seeContributorsAction = new QAction(tr("Contributors"), this);
    connect(m_seeContributorsAction, &QAction::triggered, this, &DocumentWindow::seeContributors);
    m_helpMenu->addAction(m_seeContributorsAction);

    m_seeSupportersAction = new QAction(tr("Supporters"), this);
    connect(m_seeSupportersAction, &QAction::triggered, this, &DocumentWindow::seeSupporters);
    m_helpMenu->addAction(m_seeSupportersAction);

    m_seeAcknowlegementsAction = new QAction(tr("Acknowlegements"), this);
    connect(m_seeAcknowlegementsAction, &QAction::triggered, this, &DocumentWindow::seeAcknowlegements);
    m_helpMenu->addAction(m_seeAcknowlegementsAction);

    m_helpMenu->addSeparator();

    m_keyboardShortcutsAction = new QAction(tr("Keyboard Shortcuts..."), this);
    connect(m_keyboardShortcutsAction, &QAction::triggered, this, &DocumentWindow::showKeyboardShortcuts);
    m_helpMenu->addAction(m_keyboardShortcutsAction);

    connect(m_document, &Document::turnaroundChanged,
        this, &DocumentWindow::updateTurnaroundShortcutsOverlay);
    connect(m_document, &Document::skeletonChanged,
        this, &DocumentWindow::updateTurnaroundShortcutsOverlay);
    updateTurnaroundShortcutsOverlay();

    connect(m_addModeButton, &QPushButton::clicked, [=]() {
        m_document->setEditMode(Document::EditMode::Add);
    });

    connect(m_selectModeButton, &QPushButton::clicked, [=]() {
        m_document->setEditMode(Document::EditMode::Select);
    });

    connect(m_xLockButton, &QPushButton::clicked, [=]() {
        m_document->setXlockState(!m_document->xlocked);
    });
    connect(m_yLockButton, &QPushButton::clicked, [=]() {
        m_document->setYlockState(!m_document->ylocked);
    });
    connect(m_zLockButton, &QPushButton::clicked, [=]() {
        m_document->setZlockState(!m_document->zlocked);
    });
    connect(m_radiusLockButton, &QPushButton::clicked, [=]() {
        m_document->setRadiusLockState(!m_document->radiusLocked);
    });

    connect(m_partManageWidget, &PartManageWidget::componentSelectionChanged, m_inspectorWidget, &InspectorWidget::setSelectedComponents);

    for (SkeletonGraphicsWidget* canvasWidget : m_allCanvasWidgets) {
        connect(m_document, &Document::turnaroundChanged, canvasWidget, &SkeletonGraphicsWidget::turnaroundChanged);
        connect(m_document, &Document::editModeChanged, canvasWidget, &SkeletonGraphicsWidget::editModeChanged);

        connect(canvasWidget, &SkeletonGraphicsWidget::shortcutToggleWireframe, this, [=]() {
            m_modelRenderWidget->toggleWireframe();
            m_boneManageWidget->setWireframeVisible(m_modelRenderWidget->isWireframeVisible());
            updateViewportToolbarState();
        });

        connect(canvasWidget, &SkeletonGraphicsWidget::zoomRenderedModelBy, m_modelRenderWidget, &ModelWidget::zoom);

        connect(canvasWidget, &SkeletonGraphicsWidget::addNode, m_document, &Document::addNode);
        connect(canvasWidget, &SkeletonGraphicsWidget::scaleNodeByAddRadius, m_document, &Document::scaleNodeByAddRadius);
        connect(canvasWidget, &SkeletonGraphicsWidget::moveNodeBy, m_document, &Document::moveNodeBy);
        connect(canvasWidget, &SkeletonGraphicsWidget::setNodeOrigin, m_document, &Document::setNodeOrigin);
        connect(canvasWidget, &SkeletonGraphicsWidget::setNodeCutRotation, m_document, &Document::setNodeCutRotation);
        connect(canvasWidget, &SkeletonGraphicsWidget::removeNode, m_document, &Document::removeNode);
        connect(canvasWidget, &SkeletonGraphicsWidget::removePart, m_document, &Document::removePart);
        connect(canvasWidget, &SkeletonGraphicsWidget::setEditMode, m_document, &Document::setEditMode);
        connect(canvasWidget, &SkeletonGraphicsWidget::removeEdge, m_document, &Document::removeEdge);
        connect(canvasWidget, &SkeletonGraphicsWidget::addEdge, m_document, &Document::addEdge);
        connect(canvasWidget, &SkeletonGraphicsWidget::groupOperationAdded, m_document, &Document::saveSnapshot);
        connect(canvasWidget, &SkeletonGraphicsWidget::undo, m_document, &Document::undo);
        connect(canvasWidget, &SkeletonGraphicsWidget::redo, m_document, &Document::redo);
        connect(canvasWidget, &SkeletonGraphicsWidget::paste, m_document, &Document::paste);
        connect(canvasWidget, &SkeletonGraphicsWidget::batchChangeBegin, m_document, &Document::batchChangeBegin);
        connect(canvasWidget, &SkeletonGraphicsWidget::batchChangeEnd, m_document, &Document::batchChangeEnd);
        connect(canvasWidget, &SkeletonGraphicsWidget::breakEdge, m_document, &Document::breakEdge);
        connect(canvasWidget, &SkeletonGraphicsWidget::reduceNode, m_document, &Document::reduceNode);
        connect(canvasWidget, &SkeletonGraphicsWidget::reverseEdge, m_document, &Document::reverseEdge);
        connect(canvasWidget, &SkeletonGraphicsWidget::moveOriginBy, m_document, &Document::moveOriginBy);
        connect(canvasWidget, &SkeletonGraphicsWidget::partChecked, m_document, &Document::partChecked);
        connect(canvasWidget, &SkeletonGraphicsWidget::partUnchecked, m_document, &Document::partUnchecked);
        connect(canvasWidget, &SkeletonGraphicsWidget::switchNodeXZ, m_document, &Document::switchNodeXZ);

        connect(canvasWidget, &SkeletonGraphicsWidget::setPartLockState, m_document, &Document::setPartLockState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartVisibleState, m_document, &Document::setPartVisibleState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartSubdivState, m_document, &Document::setPartSubdivState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartChamferState, m_document, &Document::setPartChamferState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartColorState, m_document, [this](const dust3d::Uuid& partId, bool hasColor, QColor color) {
            const Document::Part* part = this->m_document->findPart(partId);
            if (nullptr == part)
                return;
            this->m_document->setComponentColorState(part->componentId, hasColor, color);
        });
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartDisableState, m_document, &Document::setPartDisableState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartXmirrorState, m_document, &Document::setPartXmirrorState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartRoundState, m_document, &Document::setPartRoundState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setPartWrapState, m_document, &Document::setPartCutRotation);

        connect(canvasWidget, &SkeletonGraphicsWidget::setXlockState, m_document, &Document::setXlockState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setYlockState, m_document, &Document::setYlockState);
        connect(canvasWidget, &SkeletonGraphicsWidget::setZlockState, m_document, &Document::setZlockState);

        connect(canvasWidget, &SkeletonGraphicsWidget::enableAllPositionRelatedLocks, m_document, &Document::enableAllPositionRelatedLocks);
        connect(canvasWidget, &SkeletonGraphicsWidget::disableAllPositionRelatedLocks, m_document, &Document::disableAllPositionRelatedLocks);

        connect(canvasWidget, &SkeletonGraphicsWidget::changeTurnaround, this, &DocumentWindow::changeTurnaround);
        connect(canvasWidget, &SkeletonGraphicsWidget::loadedTurnaroundImageFiles, this, &DocumentWindow::loadTurnaroundImageFiles);
        connect(canvasWidget, &SkeletonGraphicsWidget::droppedDs3File, this, &DocumentWindow::openDroppedDs3File);
        connect(canvasWidget, &SkeletonGraphicsWidget::open, this, &DocumentWindow::open);

        connect(canvasWidget, &SkeletonGraphicsWidget::showOrHideAllComponents, m_document, &Document::showOrHideAllComponents);
        connect(canvasWidget, &SkeletonGraphicsWidget::showAllOrHideOtherComponents, m_document, &Document::showAllOrHideOtherComponents);

        connect(m_document, &Document::nodeAdded, canvasWidget, &SkeletonGraphicsWidget::nodeAdded);
        connect(m_document, &Document::nodeRemoved, canvasWidget, &SkeletonGraphicsWidget::nodeRemoved);
        connect(m_document, &Document::edgeAdded, canvasWidget, &SkeletonGraphicsWidget::edgeAdded);
        connect(m_document, &Document::edgeRemoved, canvasWidget, &SkeletonGraphicsWidget::edgeRemoved);
        connect(m_document, &Document::nodeRadiusChanged, canvasWidget, &SkeletonGraphicsWidget::nodeRadiusChanged);
        connect(m_document, &Document::nodeOriginChanged, canvasWidget, &SkeletonGraphicsWidget::nodeOriginChanged);
        connect(m_document, &Document::nodeCutRotationChanged, canvasWidget, &SkeletonGraphicsWidget::nodeCutRotationChanged);
        connect(m_document, &Document::edgeReversed, canvasWidget, &SkeletonGraphicsWidget::edgeReversed);
        connect(m_document, &Document::edgeNodeChanged, canvasWidget, &SkeletonGraphicsWidget::edgeNodeChanged);
        connect(m_document, &Document::partVisibleStateChanged, canvasWidget, &SkeletonGraphicsWidget::partVisibleStateChanged);
        connect(m_document, &Document::partDisableStateChanged, canvasWidget, &SkeletonGraphicsWidget::partVisibleStateChanged);
        connect(m_document, &Document::partTargetChanged, canvasWidget, &SkeletonGraphicsWidget::partVisibleStateChanged);
        connect(m_document, &Document::partXmirrorStateChanged, canvasWidget, &SkeletonGraphicsWidget::partXmirrorStateChanged);
        connect(m_document, &Document::cutFaceEditModeChanged, canvasWidget, &SkeletonGraphicsWidget::onCutFaceEditModeChanged);
        connect(m_document, &Document::cleanup, canvasWidget, &SkeletonGraphicsWidget::removeAllContent);
        connect(m_document, &Document::originChanged, canvasWidget, &SkeletonGraphicsWidget::originChanged);
        connect(m_document, &Document::checkPart, canvasWidget, &SkeletonGraphicsWidget::selectPartAllById);
        connect(m_document, &Document::enableBackgroundBlur, canvasWidget, &SkeletonGraphicsWidget::enableBackgroundBlur);
        connect(m_document, &Document::disableBackgroundBlur, canvasWidget, &SkeletonGraphicsWidget::disableBackgroundBlur);
        connect(m_document, &Document::uncheckAll, canvasWidget, &SkeletonGraphicsWidget::unselectAll);
        connect(m_document, &Document::checkNode, canvasWidget, &SkeletonGraphicsWidget::addSelectNode);
        connect(m_document, &Document::checkEdge, canvasWidget, &SkeletonGraphicsWidget::addSelectEdge);
        connect(m_document, &Document::pasteDone, canvasWidget, &SkeletonGraphicsWidget::switchProfileOnRangeSelection);
        connect(m_document, &Document::clearSelections, canvasWidget, &SkeletonGraphicsWidget::clearRangeSelection);

        connect(m_partManageWidget, &PartManageWidget::unselectAllOnCanvas, canvasWidget, &SkeletonGraphicsWidget::unselectAll);
        connect(m_partManageWidget, &PartManageWidget::selectPartOnCanvas, canvasWidget, &SkeletonGraphicsWidget::addPartToSelection);

        connect(canvasWidget, &SkeletonGraphicsWidget::partComponentChecked, m_partManageWidget, &PartManageWidget::selectComponentByPartId);
        connect(canvasWidget, &SkeletonGraphicsWidget::showComponentPropertyRequested, this, [this](std::set<dust3d::Uuid> partIds) {
            if (m_unifiedSidebar)
                m_unifiedSidebar->show();
            updateViewportToolbarState();
            m_partManageWidget->showComponentPropertyForParts(partIds);
        });
        connect(canvasWidget, &SkeletonGraphicsWidget::showNodePropertyRequested, this, &DocumentWindow::showNodePropertyForNodes);

        connect(canvasWidget, &SkeletonGraphicsWidget::viewportActivated, this, &DocumentWindow::setActiveCanvasWidget);
        connect(canvasWidget, &SkeletonGraphicsWidget::skeletonSelectionChanged, this, [this, canvasWidget]() {
            if (m_syncingSelection)
                return;
            syncSelectionFrom(canvasWidget);
            std::set<dust3d::Uuid> nodeIdSet;
            canvasWidget->readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIdSet);
            std::vector<dust3d::Uuid> nodeIds(nodeIdSet.begin(), nodeIdSet.end());
            m_inspectorWidget->setSelectedNodes(nodeIds);
            updateStatusBar();
        });
    }

    connect(m_document, &Document::turnaroundChanged, this, &DocumentWindow::updateTurnaroundShortcutsOverlay);
    connect(m_document, &Document::cutFaceEditModeChanged, this, &DocumentWindow::updateTurnaroundShortcutsOverlay);
    connect(m_document, &Document::editModeChanged, this, [this]() {
        updateViewportToolbarState();
        updateStatusBar();
    });
    connect(m_document, &Document::nodeRadiusChanged, this, [this](dust3d::Uuid) { updateStatusBar(); });
    connect(m_document, &Document::nodeOriginChanged, this, [this](dust3d::Uuid) { updateStatusBar(); });
    connect(m_document, &Document::nodeCutRotationChanged, this, [this](dust3d::Uuid) { updateStatusBar(); });
    connect(m_document, &Document::cutFaceEditModeChanged, this, [this](bool enabled, dust3d::Uuid partId) {
        if (m_workspaceStack)
            m_workspaceStack->setCurrentIndex(enabled ? 1 : 0);
        setActiveCanvasWidget(enabled ? m_cutFaceCanvasWidget : m_frontCanvasWidget);
        if (enabled && !partId.isNull()) {
            const Document::Part* part = m_document->findPart(partId);
            if (nullptr != part && !part->componentId.isNull()) {
                m_inspectorWidget->setSelectedNodes({});
                m_inspectorWidget->setSelectedComponents({ part->componentId });
            }
        }
        updateCutFaceBanner();
        updateStatusBar();
    });
    connect(m_document, &Document::partXmirrorStateChanged, this, [this](dust3d::Uuid) { updateCutFaceBanner(); });
    connect(m_document, &Document::partCutFaceChanged, this, [this](dust3d::Uuid) { updateCutFaceBanner(); });
    connect(m_document, &Document::componentNameChanged, this, [this](dust3d::Uuid) { updateCutFaceBanner(); });
    setActiveCanvasWidget(m_frontCanvasWidget);
    updateViewportToolbarState();
    updateCutFaceBanner();
    updateStatusBar();

    connect(m_document, &Document::skeletonChanged, m_document, &Document::generateMesh);
    connect(m_document, &Document::textureChanged, m_document, &Document::generateTexture);
    connect(m_document, &Document::resultMeshChanged, m_document, &Document::generateTexture);
    connect(m_document, &Document::resultTextureChanged, this, &DocumentWindow::updateRenderModel);

    connect(m_document, &Document::resultMeshChanged, this, &DocumentWindow::updateRenderModel);
    connect(m_document, &Document::resultMeshChanged, this, &DocumentWindow::updateRenderWireframe);

    connect(m_document, &Document::skeletonChanged, this, &DocumentWindow::documentChanged);
    connect(m_document, &Document::textureChanged, this, &DocumentWindow::documentChanged);
    connect(m_document, &Document::turnaroundChanged, this, &DocumentWindow::documentChanged);
    connect(m_document, &Document::optionsChanged, this, &DocumentWindow::documentChanged);
    connect(m_document, &Document::rigTypeChanged, this, &DocumentWindow::documentChanged);

    connect(m_document, &Document::xlockStateChanged, this, &DocumentWindow::updateXlockButtonState);
    connect(m_document, &Document::ylockStateChanged, this, &DocumentWindow::updateYlockButtonState);
    connect(m_document, &Document::zlockStateChanged, this, &DocumentWindow::updateZlockButtonState);
    connect(m_document, &Document::radiusLockStateChanged, this, &DocumentWindow::updateRadiusLockButtonState);

    initializeShortcuts();

    makeDockWidgetsNonFocusable();

    qApp->installEventFilter(this);

    connect(this, &DocumentWindow::initialized, m_document, &Document::uiReady);

    QTimer* timer = new QTimer(this);
    timer->setInterval(250);
    connect(timer, &QTimer::timeout, [=] {
        QWidget* focusedWidget = QApplication::focusWidget();
        if (nullptr == focusedWidget && isActiveWindow() && nullptr != m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->setFocus();
    });
    timer->start();
}

void DocumentWindow::updateInprogressIndicator()
{
    bool inprogress = m_document->isMeshGenerating()
        || m_document->isTextureGenerating()
        || m_document->isRigGenerating()
        || nullptr != m_componentPreviewImagesGenerator
        || nullptr != m_componentPreviewImagesDecorator;
    if (inprogress == m_inprogressIndicator->isSpinning())
        return;
    m_inprogressIndicator->showSpinner(inprogress);
    emit workingStatusChanged(inprogress);
}

void DocumentWindow::updateTurnaroundShortcutsOverlay()
{
    if (nullptr == m_turnaroundShortcutsOverlay)
        return;

    const bool hasLoadedTurnaround = !m_document->turnaround.isNull();
    const bool hasModelContent = !m_document->partMap.empty() || m_document->isCutFaceEditMode();
    m_turnaroundShortcutsOverlay->setVisible(false);
    for (SkeletonGraphicsWidget* canvas : m_allCanvasWidgets)
        canvas->setCanvasAreaVisible(true);

    if (m_workflowReplayAction)
        m_workflowReplayAction->setEnabled(hasLoadedTurnaround || hasModelContent);

    const QSize size = this->size();
    if (!size.isEmpty()) {
        m_turnaroundShortcutsOverlay->setFixedWidth(480);
        m_turnaroundShortcutsOverlay->setMinimumHeight(340);
        m_turnaroundShortcutsOverlay->adjustSize();
        const int x = qMax(0, (size.width() - m_turnaroundShortcutsOverlay->width()) / 2);
        const int y = qMax(0, (size.height() - m_turnaroundShortcutsOverlay->height()) / 2);
        m_turnaroundShortcutsOverlay->move(x, y);
    }
    m_turnaroundShortcutsOverlay->raise();
}

void DocumentWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    if (m_turnaroundShortcutsOverlay && m_turnaroundShortcutsOverlay->isVisible())
        updateTurnaroundShortcutsOverlay();
}

DocumentWindow* DocumentWindow::createDocumentWindow(bool visible)
{
    DocumentWindow* documentWindow = new DocumentWindow();
    documentWindow->setAttribute(Qt::WA_DeleteOnClose);

    // Batch export (command line -o) never needs an on-screen window. Keeping it hidden
    // avoids creating GL surfaces, which crashes on headless platforms (QT_QPA_PLATFORM=offscreen).
    if (!visible) {
        documentWindow->m_headless = true;
        return documentWindow;
    }

    QSize size = Preferences::instance().documentWindowSize();
    if (size.isValid()) {
        documentWindow->resize(size);
        documentWindow->show();
    } else {
        documentWindow->showMaximized();
    }

    return documentWindow;
}

void DocumentWindow::closeEvent(QCloseEvent* event)
{
#if defined(Q_OS_WASM)
#else
    if (!m_documentSaved) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to close while there are unsaved changes?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer == QMessageBox::No) {
            event->ignore();
            return;
        }
    }
#endif

    QSize saveSize;
    if (!isMaximized())
        saveSize = size();
    Preferences::instance().setDocumentWindowSize(saveSize);

    event->accept();

#if !defined(Q_OS_WASM)
    // The last window: the user is leaving. Whatever is still being generated in the
    // background is for nobody now, and waiting for it (a body can take half a minute) would
    // freeze the application while it goes.
    if (g_documentWindows.size() <= 1)
        quitNow();
#endif
}

void DocumentWindow::quitNow()
{
    for (auto& it : g_documentWindows)
        it.first->hide();
    QCoreApplication::processEvents();
    // (a file being written is finished: nobody wants half an export)
    for (auto& it : g_documentWindows)
        it.first->m_backgroundTasks.waitForOwnedWorkers();
    Preferences::instance().sync();
    fflush(stdout);
    fflush(stderr);
    // Not exit(): the generators still running use what the destructors would take away.
    std::_Exit(0);
}

void DocumentWindow::setCurrentFilename(const QString& filename)
{
    m_currentFilename = filename;
    m_documentSaved = true;
    updateTitle();
}

void DocumentWindow::updateTitle()
{
    QString appName = APP_NAME;
    QString appVer = APP_HUMAN_VER;
    setWindowTitle(QString("%1 %2 %3%4").arg(appName).arg(appVer).arg(m_currentFilename).arg(m_documentSaved ? "" : "*"));
}

void DocumentWindow::documentChanged()
{
    if (m_documentSaved) {
        m_documentSaved = false;
        updateTitle();
    }
}

void DocumentWindow::newWindow()
{
    DocumentWindow::createDocumentWindow();
}

void DocumentWindow::newDocument()
{
#if defined(Q_OS_WASM)
#else
    if (!m_documentSaved) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to create new document and lose the unsaved changes?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
#endif
    reset();
}

void DocumentWindow::reset()
{
    m_document->clearHistories();
    m_document->reset();
    m_document->clearTurnaround();
    m_document->saveSnapshot();

    m_currentUpdatedMeshId = 0;
    m_currentUpdatedWireframeId = 0;
}

void DocumentWindow::saveAs()
{
    QString filename = QFileDialog::getSaveFileName(this, QString(), QString(),
        tr("Dust3D Document (*.ds3)"));
    if (filename.isEmpty()) {
        return;
    }
    ensureFileExtension(&filename, ".ds3");
    saveTo(filename);
}

void DocumentWindow::saveAll()
{
    for (auto& it : g_documentWindows) {
        it.first->save();
    }
}

void DocumentWindow::gotoHomepage()
{
    QString url = APP_HOMEPAGE_URL;
    qDebug() << "gotoHomepage:" << url;
    QDesktopServices::openUrl(QUrl(url));
}

void DocumentWindow::about()
{
    DocumentWindow::showAbout();
}

void DocumentWindow::reportIssues()
{
    QString url = APP_ISSUES_URL;
    qDebug() << "reportIssues:" << url;
    QDesktopServices::openUrl(QUrl(url));
}

void DocumentWindow::seeAcknowlegements()
{
    DocumentWindow::showAcknowlegements();
}

void DocumentWindow::showKeyboardShortcuts()
{
    QDialog* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Keyboard Shortcuts"));
    dialog->resize(520, 560);

    auto* table = new QTableWidget(dialog);
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({ tr("Shortcut"), tr("Action") });
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);

    struct Entry {
        QString shortcut;
        QString action;
    };
    const QVector<Entry> entries = {
        // File
        { tr("Ctrl+N"), tr("New Window") },
        { tr("Ctrl+O"), tr("Open...") },
        { tr("Ctrl+S"), tr("Save") },
        // Edit
        { tr("Ctrl+Z"), tr("Undo") },
        { tr("Ctrl+Shift+Z"), tr("Redo") },
        { tr("Ctrl+X"), tr("Cut") },
        { tr("Ctrl+C"), tr("Copy") },
        { tr("Ctrl+V"), tr("Paste") },
        { tr("Delete / Backspace"), tr("Delete selected") },
        { tr("Ctrl+A"), tr("Select All") },
        // Tools
        { tr("A"), tr("Add mode") },
        { tr("S"), tr("Select mode") },
        { tr("Escape"), tr("Cancel / Deselect") },
        { tr("Space"), tr("Show component property") },
        // View
        { tr("W"), tr("Toggle Wireframe") },
        { tr("Tab"), tr("Maximize / Restore Viewport") },
        { tr("Shift+Tab"), tr("Snap to Grid") },
        { tr("Home"), tr("Reset active 2D viewport") },
        { tr("Middle-Drag / Alt+Drag"), tr("Pan 2D viewport") },
        { tr("Wheel / Alt+Wheel"), tr("Zoom 2D viewport") },
        // Axis lock
        { tr("X"), tr("Lock X axis") },
        { tr("Y"), tr("Lock Y axis") },
        { tr("Z"), tr("Lock Z axis") },
        // Part toggles
        { tr("H"), tr("Show / Hide selected part") },
        { tr("Shift+H"), tr("Isolate part / show all (toggle)") },
        { tr("J"), tr("Enable / Disable selected part") },
        { tr("L"), tr("Lock / Unlock selected part") },
        { tr("M"), tr("Toggle X-Mirror") },
        { tr("B"), tr("Toggle Subdivide") },
        { tr("U"), tr("Toggle Round End") },
        { tr("C"), tr("Toggle Chamfer") },
        { tr("E"), tr("Switch profile on selected") },
        { tr("F"), tr("Check part component") },
        // Canvas manipulation
        { tr("= / -"), tr("Zoom selected +/-1") },
        { tr("Alt+= / Alt+-"), tr("Zoom rendered model +/-10") },
        { tr(", / ."), tr("Rotate selected +/-1 deg") },
        { tr("[ / ]"), tr("Scale selected +/-1") },
        { tr("Arrow keys"), tr("Move selected") },
    };

    table->setRowCount(entries.size());
    for (int i = 0; i < entries.size(); ++i) {
        table->setItem(i, 0, new QTableWidgetItem(entries[i].shortcut));
        table->setItem(i, 1, new QTableWidgetItem(entries[i].action));
    }

    auto* layout = new QVBoxLayout(dialog);
    layout->addWidget(table);
    dialog->setLayout(layout);
    dialog->exec();
}

void DocumentWindow::seeContributors()
{
    DocumentWindow::showContributors();
}

void DocumentWindow::seeSupporters()
{
    DocumentWindow::showSupporters();
}

DocumentWindow::~DocumentWindow()
{
    m_backgroundTasks.waitForDone();
    delete m_componentPreviewImagesGenerator;
    m_componentPreviewImagesGenerator = nullptr;
    m_componentPreviewImagesDecorator.reset();
    qApp->removeEventFilter(this);
    emit uninialized();
    g_documentWindows.erase(this);
    delete m_document;
    m_document = nullptr;
}

void DocumentWindow::makeDockWidgetsNonFocusable()
{
    if (nullptr == m_unifiedSidebar)
        return;
    for (auto* w : m_unifiedSidebar->findChildren<QWidget*>()) {
        if (!qobject_cast<QLineEdit*>(w)
            && !qobject_cast<QTextEdit*>(w)
            && !qobject_cast<QAbstractSpinBox*>(w)) {
            w->setFocusPolicy(Qt::NoFocus);
        }
    }
}

bool DocumentWindow::eventFilter(QObject* watched, QEvent* event)
{
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride) && isActiveWindow()) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        bool isShiftTab = (keyEvent->key() == Qt::Key_Backtab
            || (keyEvent->key() == Qt::Key_Tab && keyEvent->modifiers() == Qt::ShiftModifier));
        if (isShiftTab) {
            QWidget* focused = QApplication::focusWidget();
            if (!qobject_cast<QLineEdit*>(focused)
                && !qobject_cast<QTextEdit*>(focused)
                && !qobject_cast<QAbstractSpinBox*>(focused)) {
                if (event->type() == QEvent::ShortcutOverride) {
                    event->accept();
                    return true;
                }
                setSnapToGrid(!m_snapToGrid);
                return true;
            }
        }
    }

    if (event->type() == QEvent::KeyPress && isActiveWindow() && m_workspaceStack && m_workspaceStack->currentIndex() == 0) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Tab && keyEvent->modifiers() == Qt::NoModifier) {
            QWidget* focused = QApplication::focusWidget();
            if (!qobject_cast<QLineEdit*>(focused)
                && !qobject_cast<QTextEdit*>(focused)
                && !qobject_cast<QAbstractSpinBox*>(focused)) {
                QFrame* targetFrame = nullptr;
                QPoint globalPos = QCursor::pos();
                for (QFrame* frame : { m_frontFrame, m_sideFrame, m_topFrame, m_perspectiveFrame }) {
                    if (frame && frame->isVisible() && frame->rect().contains(frame->mapFromGlobal(globalPos))) {
                        targetFrame = frame;
                        break;
                    }
                }
                if (nullptr == targetFrame)
                    targetFrame = m_activeViewportFrame ? m_activeViewportFrame : m_frontFrame;
                toggleMaximizeViewport(targetFrame);
                return true;
            }
        }
    }

    // A single application-level filter: when a mouse press lands on a
    // Qt::NoFocus child of this window (i.e. a sidebar panel widget), pull
    // keyboard focus back to the canvas.  This handles the case where a
    // QLineEdit in one panel already held focus — Qt::NoFocus silently keeps
    // that focus on the line edit, so no focusChanged signal fires and the
    // line edit's ShortcutOverride would otherwise continue to block shortcuts.
    if (event->type() == QEvent::MouseButtonPress) {
        auto* w = qobject_cast<QWidget*>(watched);
        if (w && m_perspectiveFrame && (w == m_perspectiveFrame || m_perspectiveFrame->isAncestorOf(w)))
            setActiveViewportFrame(m_perspectiveFrame);
        if (w && w->focusPolicy() == Qt::NoFocus && isAncestorOf(w) && nullptr != m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->setFocus();
    }
    return QMainWindow::eventFilter(watched, event);
}

void DocumentWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        QWidget* focusedWidget = QApplication::focusWidget();
        if (nullptr == focusedWidget || !isAncestorOf(focusedWidget))
            m_canvasGraphicsWidget->setFocus();
    }
}

void DocumentWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    if (m_firstShow) {
        m_firstShow = false;
        updateTitle();
        m_document->saveSnapshot();
        m_canvasGraphicsWidget->setFocus();
        emit initialized();
        updateTurnaroundShortcutsOverlay();
    }
}

void DocumentWindow::mousePressEvent(QMouseEvent* event)
{
    QMainWindow::mousePressEvent(event);
}

void DocumentWindow::changeTurnaround()
{
#if defined(Q_OS_WASM)
    QFileDialog::getOpenFileContent(tr("Image Files (*.png *.jpg *.jpeg *.bmp)"),
        [=](const QString& fileName, const QByteArray& fileContent) {
            if (fileName.isEmpty())
                return;
            QImage image;
            if (!image.loadFromData(fileContent))
                return;
            m_document->updateTurnaround(image);
        });
#else
    QTimer::singleShot(10, this, [this]() {
        TurnaroundImageEditorDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted) {
            QImage result = dialog.resultImage();
            if (!result.isNull()) {
                m_document->updateTurnaround(result);
                m_document->setOriginX(dialog.resultOriginX());
                m_document->setOriginY(dialog.resultOriginY());
                m_document->setOriginZ(dialog.resultOriginZ());
                emit m_document->originChanged();
            }
        }
    });
#endif
}

void DocumentWindow::loadTurnaroundImageFiles(QStringList fileNames)
{
    if (fileNames.isEmpty())
        return;

    // Defer opening the modal editor until after the current event is finished.
    // This avoids blocking a drag/drop operation that may have opened the editor.
    QTimer::singleShot(10, this, [this, fileNames = std::move(fileNames)]() mutable {
        TurnaroundImageEditorDialog dialog(this, fileNames);
        if (dialog.exec() == QDialog::Accepted) {
            QImage result = dialog.resultImage();
            if (!result.isNull()) {
                m_document->updateTurnaround(result);
                m_document->setOriginX(dialog.resultOriginX());
                m_document->setOriginY(dialog.resultOriginY());
                m_document->setOriginZ(dialog.resultOriginZ());
                emit m_document->originChanged();
            }
        }
    });
}

void DocumentWindow::eraseTurnaround()
{
    if (m_document->turnaround.isNull())
        return;

#if defined(Q_OS_WASM)
#else
    QMessageBox::StandardButton answer = QMessageBox::question(this,
        APP_NAME,
        tr("Do you really want to erase background image? This can not be undo."),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
#endif

    QImage image(m_document->turnaround.width(), m_document->turnaround.height(), QImage::Format_RGBA8888);
    image.fill(0);
    m_document->updateTurnaround(image);
}

void DocumentWindow::save()
{
#if defined(Q_OS_WASM)
    dust3d::Snapshot snapshot;
    m_document->toSnapshot(&snapshot);
    QByteArray fileContent;
    if (DocumentSaver::save(fileContent,
            &snapshot,
            (!m_document->turnaround.isNull() && m_document->turnaroundPngByteArray.size() > 0) ? &m_document->turnaroundPngByteArray : nullptr)) {
        setCurrentFilename(m_currentFilename);
        QFileDialog::saveFileContent(fileContent, exportedFilename(m_currentFilename, ".ds3"));
    }
#else
    saveTo(m_currentFilename);
#endif
}

void DocumentWindow::saveTo(const QString& saveAsFilename)
{
    QString filename = saveAsFilename;

    if (filename.isEmpty()) {
        filename = QFileDialog::getSaveFileName(this, QString(), QString(),
            tr("Dust3D Document (*.ds3)"));
        if (filename.isEmpty()) {
            return;
        }
        ensureFileExtension(&filename, ".ds3");
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    dust3d::Snapshot snapshot;
    m_document->toSnapshot(&snapshot);
    if (DocumentSaver::save(&filename,
            &snapshot,
            (!m_document->turnaround.isNull() && m_document->turnaroundPngByteArray.size() > 0) ? &m_document->turnaroundPngByteArray : nullptr)) {
        setCurrentFilename(filename);
        Preferences::instance().setCurrentFile(filename);
        for (auto& it : g_documentWindows) {
            it.first->updateRecentFileActions();
        }
    }
    QApplication::restoreOverrideCursor();
}

void DocumentWindow::openPathDataAs(const QString& path, const QByteArray& fileData, const QString& asName)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);

    reset();

    dust3d::Ds3FileReader ds3Reader((const std::uint8_t*)fileData.data(), fileData.size());
    for (int i = 0; i < (int)ds3Reader.items().size(); ++i) {
        const dust3d::Ds3ReaderItem& item = ds3Reader.items()[i];
        qDebug() << "[" << i << "]item.name:" << item.name << "item.type:" << item.type;
        if (item.type == "asset") {
            if (dust3d::String::startsWith(item.name, "images/")) {
                std::string filename = dust3d::String::split(item.name, '/')[1];
                std::string imageIdString = dust3d::String::split(filename, '.')[0];
                dust3d::Uuid imageId = dust3d::Uuid(imageIdString);
                if (!imageId.isNull()) {
                    std::vector<std::uint8_t> data;
                    ds3Reader.loadItem(item.name, &data);
                    QImage image = QImage::fromData(data.data(), (int)data.size(), "PNG");
                    (void)ImageForever::add(&image, imageId);
                }
            } else if (dust3d::String::startsWith(item.name, "models/")) {
                std::string filename = dust3d::String::split(item.name, '/')[1];
                std::string glbIdString = dust3d::String::split(filename, '.')[0];
                dust3d::Uuid glbId = dust3d::Uuid(glbIdString);
                if (!glbId.isNull()) {
                    std::vector<std::uint8_t> data;
                    ds3Reader.loadItem(item.name, &data);
                    QByteArray glbData((const char*)data.data(), (int)data.size());
                    (void)GlbForever::add(&glbData, glbId);
                }
            }
        }
    }

    for (int i = 0; i < (int)ds3Reader.items().size(); ++i) {
        const dust3d::Ds3ReaderItem& item = ds3Reader.items()[i];
        if (item.type == "model") {
            static constexpr size_t maxXmlSize = 256 * 1024 * 1024; // 256 MB
            std::vector<std::uint8_t> data;
            ds3Reader.loadItem(item.name, &data);
            if (data.size() > maxXmlSize) {
                qWarning() << "Skipping oversized model XML chunk:" << data.size() << "bytes (limit" << maxXmlSize << ")";
                continue;
            }
            data.push_back('\0');
            dust3d::Snapshot snapshot;
            loadSnapshotFromXmlString(&snapshot, reinterpret_cast<char*>(data.data()));
            unifySnapshotEdgeLinkDirection(snapshot);
            m_document->fromSnapshot(snapshot);
            m_document->saveSnapshot();
        } else if (item.type == "asset") {
            if (item.name == "canvas.png") {
                std::vector<std::uint8_t> data;
                ds3Reader.loadItem(item.name, &data);
                QImage canvasImage = QImage::fromData(data.data(), (int)data.size(), "PNG");
                if (!canvasImage.isNull())
                    m_document->updateTurnaround(canvasImage);
            }
        }
    }

    QApplication::restoreOverrideCursor();

    if (!asName.isEmpty()) {
        Preferences::instance().setCurrentFile(path);
        for (auto& it : g_documentWindows) {
            it.first->updateRecentFileActions();
        }
    }
    setCurrentFilename(asName);
}

void DocumentWindow::canvasOrigin(float* originX, float* originY, float* originZ)
{
    // the document's origin, or, before it has one, the middles of the canvas's two halves
    if (m_document->originSettled()) {
        *originX = m_document->getOriginX();
        *originY = m_document->getOriginY();
        *originZ = m_document->getOriginZ();
        return;
    }
    *originX = 0.5f;
    *originY = 0.5f;
    *originZ = 1.5f;
    m_document->setOriginX(*originX);
    m_document->setOriginY(*originY);
    m_document->setOriginZ(*originZ);
}

void DocumentWindow::addHumanHead()
{
    float originX, originY, originZ;
    bool empty = m_document->partMap.empty();
    canvasOrigin(&originX, &originY, &originZ);
    dust3d::Snapshot snapshot;
    // on its own it fills a good part of the canvas; on a body, it is a head for a figure about
    // as tall as the canvas
    if (!makeHumanHeadSnapshot(&snapshot, originX, originY, originZ, 0.0f, 0.0f, 0.0f, empty ? 0.3f : 0.12f))
        return;
    m_document->addFromSnapshot(snapshot, Document::SnapshotSource::Import);
    m_document->saveSnapshot();
}

void DocumentWindow::importDocument()
{
    QString path = QFileDialog::getOpenFileName(this, tr("Import Document"), QString(), tr("Dust3D Document (*.ds3)"));
    if (path.isEmpty())
        return;
    importDocumentFromPath(path);
}

void DocumentWindow::importDocumentFromPath(const QString& path)
{
    QFile file(path);
    if (!file.open(QFile::ReadOnly))
        return;
    QByteArray fileData = file.readAll();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    dust3d::Ds3FileReader ds3Reader((const std::uint8_t*)fileData.data(), fileData.size());
    for (const auto& item : ds3Reader.items()) {
        if (item.type != "asset")
            continue;
        bool image = dust3d::String::startsWith(item.name, "images/");
        bool model = dust3d::String::startsWith(item.name, "models/");
        if (!image && !model)
            continue;
        dust3d::Uuid id(dust3d::String::split(dust3d::String::split(item.name, '/')[1], '.')[0]);
        if (id.isNull())
            continue;
        std::vector<std::uint8_t> data;
        ds3Reader.loadItem(item.name, &data);
        if (image) {
            QImage loaded = QImage::fromData(data.data(), (int)data.size(), "PNG");
            (void)ImageForever::add(&loaded, id);
        } else {
            QByteArray glbData((const char*)data.data(), (int)data.size());
            (void)GlbForever::add(&glbData, id);
        }
    }
    for (const auto& item : ds3Reader.items()) {
        if (item.type != "model")
            continue;
        std::vector<std::uint8_t> data;
        ds3Reader.loadItem(item.name, &data);
        data.push_back('\0');
        dust3d::Snapshot snapshot;
        loadSnapshotFromXmlString(&snapshot, reinterpret_cast<char*>(data.data()));
        unifySnapshotEdgeLinkDirection(snapshot);
        // where it was in its own document is where it is in this one: its origin on ours
        float sourceX = dust3d::String::toFloat(dust3d::String::valueOrEmpty(snapshot.canvas, "originX"));
        float sourceY = dust3d::String::toFloat(dust3d::String::valueOrEmpty(snapshot.canvas, "originY"));
        float sourceZ = dust3d::String::toFloat(dust3d::String::valueOrEmpty(snapshot.canvas, "originZ"));
        float originX, originY, originZ;
        canvasOrigin(&originX, &originY, &originZ);
        for (auto& node : snapshot.nodes) {
            auto shift = [&](const char* key, float by) {
                auto it = node.second.find(key);
                if (it != node.second.end())
                    it->second = std::to_string(dust3d::String::toFloat(it->second) + by);
            };
            shift("x", originX - sourceX);
            shift("y", originY - sourceY);
            shift("z", originZ - sourceZ);
        }
        // as one group, named after the file
        std::string groupId = dust3d::Uuid::createUuid().toString();
        auto& group = snapshot.components[groupId];
        group["id"] = groupId;
        group["name"] = QFileInfo(path).completeBaseName().toUtf8().constData();
        group["expanded"] = "false";
        group["combineMode"] = "Normal";
        group["children"] = dust3d::String::valueOrEmpty(snapshot.rootComponent, "children");
        snapshot.rootComponent["children"] = groupId;
        m_document->addFromSnapshot(snapshot, Document::SnapshotSource::Import);
        m_document->saveSnapshot();
    }
    QApplication::restoreOverrideCursor();
}

void DocumentWindow::openPathAs(const QString& path, const QString& asName)
{
    QFile file(path);
    file.open(QFile::ReadOnly);
    QByteArray fileData = file.readAll();

    openPathDataAs(path, fileData, asName);
}

bool DocumentWindow::openDroppedDs3File(const QString& filename)
{
#if defined(Q_OS_WASM)
    Q_UNUSED(filename);
    return false;
#else
    if (!m_documentSaved) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to open another file and lose the unsaved changes?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return false;
    }
    openPathAs(filename, filename);
    return true;
#endif
}

void DocumentWindow::unifySnapshotEdgeLinkDirection(dust3d::Snapshot& snapshot)
{
    std::unordered_map<std::string, std::unordered_map<std::string, std::unordered_set<std::string>>> links;
    std::unordered_set<std::string> linkSet;
    std::unordered_set<std::string> notUnifiedParties;
    for (auto& edgeIt : snapshot.edges) {
        std::string partIdString = dust3d::String::valueOrEmpty(edgeIt.second, "partId");
        std::string fromNodeIdString = dust3d::String::valueOrEmpty(edgeIt.second, "from");
        std::string toNodeIdString = dust3d::String::valueOrEmpty(edgeIt.second, "to");
        links[partIdString][fromNodeIdString].insert(toNodeIdString);
        links[partIdString][toNodeIdString].insert(fromNodeIdString);
        auto insertResult = linkSet.insert(partIdString + ">" + fromNodeIdString);
        if (insertResult.second)
            continue;
        notUnifiedParties.insert(partIdString);
    }
    if (notUnifiedParties.empty())
        return;
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> partOneWayLinks;
    for (const auto& partIdString : notUnifiedParties) {
        auto partyIt = links.find(partIdString);
        if (partyIt == links.end())
            continue;
        std::vector<std::pair<std::string, int>> endpoints;
        for (const auto& edgeIt : partyIt->second) {
            if (1 == edgeIt.second.size()) {
                endpoints.push_back(std::make_pair(edgeIt.first, linkSet.end() != linkSet.find(partIdString + ">" + edgeIt.first) ? 1 : 0));
            }
        }
        std::sort(endpoints.begin(), endpoints.end(), [](const auto& first, const auto& second) {
            return first.second < second.second;
        });
        if (endpoints.empty()) {
            endpoints.push_back(std::make_pair(partyIt->second.begin()->first, 0));
        }
        std::vector<std::string> nodeIdList;
        auto loopNodeIdString = endpoints.back().first;
        nodeIdList.push_back(loopNodeIdString);
        std::unordered_set<std::string> visited;
        bool continueLoop = true;
        while (continueLoop) {
            nodeIdList.push_back(loopNodeIdString);
            visited.insert(loopNodeIdString);
            auto nextIt = partyIt->second.find(loopNodeIdString);
            continueLoop = false;
            for (const auto& next : nextIt->second) {
                if (visited.end() == visited.find(next)) {
                    loopNodeIdString = next;
                    continueLoop = true;
                    break;
                }
            }
        }
        for (size_t i = 0; i < nodeIdList.size(); ++i) {
            size_t j = (i + 1) % nodeIdList.size();
            partOneWayLinks[partIdString][nodeIdList[i]] = nodeIdList[j];
        }
    }
    for (auto& edgeIt : snapshot.edges) {
        std::string partIdString = dust3d::String::valueOrEmpty(edgeIt.second, "partId");
        auto oneWayLinksIt = partOneWayLinks.find(partIdString);
        if (oneWayLinksIt == partOneWayLinks.end())
            continue;
        std::string fromNodeIdString = dust3d::String::valueOrEmpty(edgeIt.second, "from");
        std::string toNodeIdString = dust3d::String::valueOrEmpty(edgeIt.second, "to");
        auto nextIt = oneWayLinksIt->second.find(fromNodeIdString);
        if (nextIt != oneWayLinksIt->second.end() && nextIt->second == toNodeIdString)
            continue;
        edgeIt.second["from"] = toNodeIdString;
        edgeIt.second["to"] = fromNodeIdString;
    }
}

static bool mimeDataHasImageOrDs3(const QMimeData* mimeData)
{
    if (!mimeData->hasUrls())
        return false;

    for (const auto& url : mimeData->urls()) {
        QString lower = url.toLocalFile().toLower();
        if (lower.endsWith(".png") || lower.endsWith(".jpg") || lower.endsWith(".jpeg") || lower.endsWith(".bmp") || lower.endsWith(".ds3"))
            return true;
    }
    return false;
}

void DocumentWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        if (mimeDataHasImageOrDs3(event->mimeData()) && m_turnaroundShortcutsOverlay && m_turnaroundShortcutsOverlay->isVisible()) {
            event->acceptProposedAction();
            return;
        }
        for (const auto& url : event->mimeData()->urls()) {
            if (url.toLocalFile().toLower().endsWith(".ds3")) {
                event->acceptProposedAction();
                return;
            }
        }
    }
}

void DocumentWindow::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }

    QStringList imageFiles;
    QString ds3File;
    for (const auto& url : event->mimeData()->urls()) {
        QString filename = url.toLocalFile();
        QString lower = filename.toLower();
        if (lower.endsWith(".png") || lower.endsWith(".jpg") || lower.endsWith(".jpeg") || lower.endsWith(".bmp")) {
            imageFiles.append(filename);
            continue;
        }
        if (lower.endsWith(".ds3")) {
            ds3File = filename;
        }
    }

    if (!imageFiles.isEmpty() && m_turnaroundShortcutsOverlay && m_turnaroundShortcutsOverlay->isVisible()) {
        loadTurnaroundImageFiles(imageFiles);
        event->acceptProposedAction();
        return;
    }

    if (!ds3File.isEmpty()) {
        if (!m_documentSaved) {
            QMessageBox::StandardButton answer = QMessageBox::question(this,
                APP_NAME,
                tr("Do you really want to open another file and lose the unsaved changes?"),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No);
            if (answer != QMessageBox::Yes) {
                event->ignore();
                return;
            }
        }
        openPathAs(ds3File, ds3File);
        event->acceptProposedAction();
        return;
    }

    event->ignore();
}

void DocumentWindow::open()
{
#if defined(Q_OS_WASM)
    QFileDialog::getOpenFileContent(tr("Dust3D Document (*.ds3)"),
        [=](const QString& filename, const QByteArray& fileContent) {
            if (filename.isEmpty())
                return;
            openPathDataAs(filename, fileContent, filename);
        });
#else
    if (!m_documentSaved) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to open another file and lose the unsaved changes?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
    QString filename = QFileDialog::getOpenFileName(this, QString(), QString(),
        tr("Dust3D Document (*.ds3)"));
    if (filename.isEmpty())
        return;

    openPathAs(filename, filename);
#endif
}

void DocumentWindow::exportObjResult()
{
#if defined(Q_OS_WASM)
    QByteArray fileData;
    QTextStream stream(&fileData);
    ModelMesh* resultMesh = m_document->takeResultMesh();
    if (nullptr != resultMesh) {
        resultMesh->exportAsObj(&stream);
        delete resultMesh;
    }
    stream.flush();
    QFileDialog::saveFileContent(fileData, exportedFilename(m_currentFilename, ".obj"));
#else
    QString filename = QFileDialog::getSaveFileName(this, QString(), QString(),
        tr("Wavefront (*.obj)"));
    if (filename.isEmpty()) {
        return;
    }
    ensureFileExtension(&filename, ".obj");
    exportObjToFilename(filename);
#endif
}

void DocumentWindow::exportObjToFilename(const QString& filename)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    ModelMesh* resultMesh = m_document->takeResultMesh();
    if (nullptr != resultMesh) {
        resultMesh->exportAsObj(filename);
        delete resultMesh;
    }
    QApplication::restoreOverrideCursor();
}

void DocumentWindow::exportFbxResult()
{
    QString filename = QFileDialog::getSaveFileName(this, QString(), QString(),
        tr("Autodesk FBX (*.fbx)"));
    if (filename.isEmpty()) {
        return;
    }
    ensureFileExtension(&filename, ".fbx");
    exportFbxToFilename(filename);
}

void DocumentWindow::exportFbxToFilename(const QString& filename, std::function<void(bool)> onFinished)
{
    auto finished = [onFinished](bool written) {
        if (onFinished)
            onFinished(written);
    };
    if (!m_document->isExportReady()) {
        qDebug() << "Export but document is not export ready";
        if (onFinished)
            onFinished(false);
        return;
    }

    if (!m_document->hasRigWithBindings()) {
        // No rig: export mesh + UV + textures only
        QApplication::setOverrideCursor(Qt::WaitCursor);
        dust3d::Object uvObject = m_document->currentUvMappedObject();
        FbxFileWriter fbxFileWriter(uvObject, filename,
            m_document->textureImage.get(),
            m_document->textureNormalImage.get(),
            m_document->textureMetalnessImage.get(),
            m_document->textureRoughnessImage.get(),
            m_document->textureAmbientOcclusionImage.get());
        bool written = fbxFileWriter.save();
        QApplication::restoreOverrideCursor();
        finished(written);
        return;
    }

    // Verify meshIds match
    const dust3d::Object* rigObject = m_document->currentRigObject();
    const dust3d::Object& uvObject = m_document->currentUvMappedObject();
    if (rigObject->meshId != uvObject.meshId) {
        if (!m_headless)
            QMessageBox::warning(this, tr("Export"), tr("Rig generation is still in progress. Please wait and try again."));
        if (onFinished)
            onFinished(false);
        return;
    }

    // Collect animations
    std::vector<Document::Animation> animations;
    {
        std::vector<dust3d::Uuid> animationIds;
        m_document->getAllAnimationIds(animationIds);
        for (const auto& id : animationIds) {
            const Document::Animation* anim = m_document->findAnimation(id);
            if (anim)
                animations.push_back(*anim);
        }
    }

    if (animations.empty()) {
        // Rig but no animations
        QApplication::setOverrideCursor(Qt::WaitCursor);
        ExportAnimationWorker worker;
        worker.setParameters(m_document->getActualRigStructure(), animations);
        worker.process();
        if (!worker.isSuccessful()) {
            QApplication::restoreOverrideCursor();
            if (!m_headless)
                QMessageBox::warning(this, tr("Export"), tr("Failed to generate the animations. Nothing was exported."));
            finished(false);
            return;
        }
        dust3d::Object rigWithUv = *rigObject;
        rigWithUv.copyUvFrom(uvObject);
        FbxFileWriter fbxFileWriter(rigWithUv, filename,
            m_document->textureImage.get(),
            m_document->textureNormalImage.get(),
            m_document->textureMetalnessImage.get(),
            m_document->textureRoughnessImage.get(),
            m_document->textureAmbientOcclusionImage.get(),
            &m_document->getActualRigStructure(),
            &worker.inverseBindMatrices(),
            nullptr);
        bool written = fbxFileWriter.save();
        QApplication::restoreOverrideCursor();
        finished(written);
        return;
    }

    // Rig + animations: background thread with progress dialog
    ExportProgressWidget* progressWidget = new ExportProgressWidget(this);
    if (!m_headless)
        progressWidget->show();
    progressWidget->setStep(tr("Generating animations..."));

    ExportAnimationWorker* worker = new ExportAnimationWorker;
    worker->setParameters(m_document->getActualRigStructure(), animations);

    QThread* thread = new QThread;
    m_backgroundTasks.add(thread, worker);
    worker->moveToThread(thread);

    RigStructure rigStructure = m_document->getActualRigStructure();
    dust3d::Object rigObjectCopy = *rigObject;
    rigObjectCopy.copyUvFrom(uvObject);
    auto textureImage = m_document->textureImage ? std::make_shared<QImage>(*m_document->textureImage) : nullptr;
    auto normalImage = m_document->textureNormalImage ? std::make_shared<QImage>(*m_document->textureNormalImage) : nullptr;
    auto metalnessImage = m_document->textureMetalnessImage ? std::make_shared<QImage>(*m_document->textureMetalnessImage) : nullptr;
    auto roughnessImage = m_document->textureRoughnessImage ? std::make_shared<QImage>(*m_document->textureRoughnessImage) : nullptr;
    auto aoImage = m_document->textureAmbientOcclusionImage ? std::make_shared<QImage>(*m_document->textureAmbientOcclusionImage) : nullptr;

    connect(thread, &QThread::started, worker, &ExportAnimationWorker::process);
    connect(worker, &ExportAnimationWorker::progress, this, [progressWidget](int current, int total) {
        progressWidget->updateProgress(tr("Generating animations..."), current, total);
    });
    connect(worker, &ExportAnimationWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, this, [=]() mutable {
        progressWidget->setStep(tr("Writing file..."));

        if (!worker->isSuccessful()) {
            progressWidget->close();
            progressWidget->deleteLater();
            delete worker;
            if (!m_headless)
                QMessageBox::warning(this, tr("Export"), tr("Failed to generate the animations. Nothing was exported."));
            finished(false);
            return;
        }
        auto clips = worker->takeAnimationClips();
        const auto& ibm = worker->inverseBindMatrices();

        FbxFileWriter fbxFileWriter(rigObjectCopy, filename,
            textureImage.get(), normalImage.get(), metalnessImage.get(), roughnessImage.get(), aoImage.get(),
            &rigStructure,
            &ibm,
            &clips);
        bool written = fbxFileWriter.save();

        progressWidget->close();
        progressWidget->deleteLater();
        delete worker;
        finished(written);
    });
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);

    thread->start();
}

void DocumentWindow::exportGlbResult()
{
#if defined(Q_OS_WASM)
    if (!m_document->isExportReady())
        return;
    QByteArray fileData;
    dust3d::Object skeletonResult = m_document->currentUvMappedObject();
    QImage* textureMetalnessRoughnessAmbientOcclusionImage = UvMapGenerator::combineMetalnessRoughnessAmbientOcclusionImages(m_document->textureMetalnessImage.get(),
        m_document->textureRoughnessImage.get(),
        m_document->textureAmbientOcclusionImage.get());
    GlbFileWriter glbFileWriter(skeletonResult, m_currentFilename + ".glb",
        m_document->textureImage.get(), m_document->textureNormalImage.get(), textureMetalnessRoughnessAmbientOcclusionImage);
    {
        QDataStream stream(&fileData, QIODeviceBase::Append);
        glbFileWriter.save(stream);
    }
    delete textureMetalnessRoughnessAmbientOcclusionImage;
    QFileDialog::saveFileContent(fileData, exportedFilename(m_currentFilename, ".glb"));
#else
    QString filename = QFileDialog::getSaveFileName(this, QString(), QString(),
        tr("glTF Binary Format (*.glb)"));
    if (filename.isEmpty()) {
        return;
    }
    ensureFileExtension(&filename, ".glb");
    exportGlbToFilename(filename);
#endif
}

void DocumentWindow::exportGlbToFilename(const QString& filename, std::function<void(bool)> onFinished)
{
    if (!m_document->isExportReady()) {
        qDebug() << "Export but document is not export ready";
        if (onFinished)
            onFinished(false);
        return;
    }

    QImage* ormImage = UvMapGenerator::combineMetalnessRoughnessAmbientOcclusionImages(
        m_document->textureMetalnessImage.get(),
        m_document->textureRoughnessImage.get(),
        m_document->textureAmbientOcclusionImage.get());

    if (!m_document->hasRigWithBindings()) {
        // No rig case: export mesh + UV + textures only
        QApplication::setOverrideCursor(Qt::WaitCursor);
        dust3d::Object uvObject = m_document->currentUvMappedObject();
        GlbFileWriter glbFileWriter(uvObject, filename,
            m_document->textureImage.get(), m_document->textureNormalImage.get(), ormImage,
            nullptr, nullptr, nullptr, m_document->textureEmissiveImage.get());
        bool written = glbFileWriter.save();
        delete ormImage;
        QApplication::restoreOverrideCursor();
        if (onFinished)
            onFinished(written);
        return;
    }

    // Verify meshIds match between rig and UV objects
    const dust3d::Object* rigObject = m_document->currentRigObject();
    const dust3d::Object& uvObject = m_document->currentUvMappedObject();
    if (rigObject->meshId != uvObject.meshId) {
        if (!m_headless)
            QMessageBox::warning(this, tr("Export"), tr("Rig generation is still in progress. Please wait and try again."));
        delete ormImage;
        if (onFinished)
            onFinished(false);
        return;
    }

    // Collect animations
    std::vector<Document::Animation> animations;
    {
        std::vector<dust3d::Uuid> animationIds;
        m_document->getAllAnimationIds(animationIds);
        for (const auto& id : animationIds) {
            const Document::Animation* anim = m_document->findAnimation(id);
            if (anim)
                animations.push_back(*anim);
        }
    }

    if (animations.empty()) {
        // Rig but no animations
        QApplication::setOverrideCursor(Qt::WaitCursor);
        ExportAnimationWorker worker;
        worker.setParameters(m_document->getActualRigStructure(), animations);
        worker.process();
        if (!worker.isSuccessful()) {
            delete ormImage;
            QApplication::restoreOverrideCursor();
            if (!m_headless)
                QMessageBox::warning(this, tr("Export"), tr("Failed to generate the animations. Nothing was exported."));
            if (onFinished)
                onFinished(false);
            return;
        }
        dust3d::Object rigWithUv = *rigObject;
        rigWithUv.copyUvFrom(uvObject);
        GlbFileWriter glbFileWriter(rigWithUv, filename,
            m_document->textureImage.get(), m_document->textureNormalImage.get(), ormImage,
            &m_document->getActualRigStructure(),
            &worker.inverseBindMatrices(),
            nullptr, m_document->textureEmissiveImage.get());
        bool written = glbFileWriter.save();
        delete ormImage;
        QApplication::restoreOverrideCursor();
        if (onFinished)
            onFinished(written);
        return;
    }

    auto ownedOrmImage = std::shared_ptr<QImage>(ormImage);
    // Rig + animations: run worker in background thread with progress dialog
    ExportProgressWidget* progressWidget = new ExportProgressWidget(this);
    if (!m_headless)
        progressWidget->show();
    progressWidget->setStep(tr("Generating animations..."));

    ExportAnimationWorker* worker = new ExportAnimationWorker;
    worker->setParameters(m_document->getActualRigStructure(), animations);

    QThread* thread = new QThread;
    m_backgroundTasks.add(thread, worker);
    worker->moveToThread(thread);

    // Capture data needed after thread finishes
    RigStructure rigStructure = m_document->getActualRigStructure();
    dust3d::Object rigObjectCopy = *rigObject;
    rigObjectCopy.copyUvFrom(uvObject);
    auto textureImage = m_document->textureImage ? std::make_shared<QImage>(*m_document->textureImage) : nullptr;
    auto normalImage = m_document->textureNormalImage ? std::make_shared<QImage>(*m_document->textureNormalImage) : nullptr;
    auto emissiveImage = m_document->textureEmissiveImage ? std::make_shared<QImage>(*m_document->textureEmissiveImage) : nullptr;

    connect(thread, &QThread::started, worker, &ExportAnimationWorker::process);
    connect(worker, &ExportAnimationWorker::progress, this, [progressWidget](int current, int total) {
        progressWidget->updateProgress(tr("Generating animations..."), current, total);
    });
    connect(worker, &ExportAnimationWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, this, [=]() mutable {
        progressWidget->setStep(tr("Writing file..."));

        if (!worker->isSuccessful()) {
            progressWidget->close();
            progressWidget->deleteLater();
            delete worker;
            if (!m_headless)
                QMessageBox::warning(this, tr("Export"), tr("Failed to generate the animations. Nothing was exported."));
            if (onFinished)
                onFinished(false);
            return;
        }
        auto clips = worker->takeAnimationClips();
        const auto& ibm = worker->inverseBindMatrices();

        GlbFileWriter glbFileWriter(rigObjectCopy, filename,
            textureImage.get(), normalImage.get(), ownedOrmImage.get(),
            &rigStructure,
            &ibm,
            &clips, emissiveImage.get());
        bool written = glbFileWriter.save();

        progressWidget->close();
        progressWidget->deleteLater();
        delete worker;
        if (onFinished)
            onFinished(written);
    });
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);

    thread->start();
}

void DocumentWindow::exportGlbAndWavsResult()
{
    QString directory = QFileDialog::getExistingDirectory(this, tr("Select Export Directory"));
    if (directory.isEmpty())
        return;
    exportModelAndWavs(directory, "glb");
}

void DocumentWindow::exportFbxAndWavsResult()
{
    QString directory = QFileDialog::getExistingDirectory(this, tr("Select Export Directory"));
    if (directory.isEmpty())
        return;
    exportModelAndWavs(directory, "fbx");
}

void DocumentWindow::exportModelAndWavs(const QString& directory, const QString& format)
{
    if (!m_document->isExportReady()) {
        QMessageBox::warning(this, tr("Export"), tr("Document is not ready for export."));
        return;
    }

    // Determine model name: ds3 filename stem > rigType > "model"
    QString modelName;
    if (!m_currentFilename.isEmpty()) {
        QFileInfo fi(m_currentFilename);
        modelName = fi.completeBaseName();
    }
    if (modelName.isEmpty()) {
        QString rigType = m_document->getRigType();
        if (!rigType.isEmpty() && rigType != "None")
            modelName = rigType;
        else
            modelName = "model";
    }

    // Collect animations from the document
    std::vector<Document::Animation> animations;
    {
        std::vector<dust3d::Uuid> animationIds;
        m_document->getAllAnimationIds(animationIds);
        for (const auto& id : animationIds) {
            const Document::Animation* anim = m_document->findAnimation(id);
            if (anim)
                animations.push_back(*anim);
        }
    }

    // Capture document data needed for model export on background thread
    bool hasRig = m_document->hasRigWithBindings();
    RigStructure rigStructure = m_document->getActualRigStructure();
    dust3d::Object uvObject = m_document->currentUvMappedObject();

    dust3d::Object rigObjectCopy;
    if (hasRig) {
        const dust3d::Object* rigObject = m_document->currentRigObject();
        if (rigObject->meshId != uvObject.meshId) {
            QMessageBox::warning(this, tr("Export"), tr("Rig generation is still in progress. Please wait and try again."));
            return;
        }
        rigObjectCopy = *rigObject;
        rigObjectCopy.copyUvFrom(uvObject);
    }

    // Copy texture images
    auto textureImage = m_document->textureImage ? std::make_shared<QImage>(*m_document->textureImage) : nullptr;
    auto normalImage = m_document->textureNormalImage ? std::make_shared<QImage>(*m_document->textureNormalImage) : nullptr;
    auto metalnessImage = m_document->textureMetalnessImage ? std::make_shared<QImage>(*m_document->textureMetalnessImage) : nullptr;
    auto roughnessImage = m_document->textureRoughnessImage ? std::make_shared<QImage>(*m_document->textureRoughnessImage) : nullptr;
    auto aoImage = m_document->textureAmbientOcclusionImage ? std::make_shared<QImage>(*m_document->textureAmbientOcclusionImage) : nullptr;
    auto emissiveImage = m_document->textureEmissiveImage ? std::make_shared<QImage>(*m_document->textureEmissiveImage) : nullptr;
    auto ormImage = std::shared_ptr<QImage>(UvMapGenerator::combineMetalnessRoughnessAmbientOcclusionImages(
        m_document->textureMetalnessImage.get(),
        m_document->textureRoughnessImage.get(),
        m_document->textureAmbientOcclusionImage.get()));

    // Show progress dialog
    ExportProgressWidget* progressWidget = new ExportProgressWidget(this);
    progressWidget->show();
    progressWidget->setStep(tr("Generating animations..."));

    // Set up worker to generate animation clips in background thread
    ExportAnimationWorker* worker = new ExportAnimationWorker;
    worker->setParameters(rigStructure, animations);

    QThread* thread = new QThread;
    m_backgroundTasks.add(thread, worker);
    worker->moveToThread(thread);

    // Capture animation type/name info for WAV generation
    std::vector<std::string> animTypes;
    std::vector<std::string> animNames;
    for (const auto& anim : animations) {
        animTypes.push_back(anim.type.toStdString());
        animNames.push_back(anim.name.toStdString());
    }

    QString modelPath = directory + "/" + modelName + "." + format;

    connect(thread, &QThread::started, worker, &ExportAnimationWorker::process);
    connect(worker, &ExportAnimationWorker::progress, this, [progressWidget](int current, int total) {
        progressWidget->updateProgress(tr("Generating animations..."), current, total);
    });
    connect(worker, &ExportAnimationWorker::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, this, [=]() mutable {
        progressWidget->setStep(tr("Writing model and WAV files..."));

        auto clips = worker->takeAnimationClips();
        const auto& ibm = worker->inverseBindMatrices();

        // Write model file
        if (format == "glb") {
            if (hasRig && !clips.empty()) {
                GlbFileWriter glbFileWriter(rigObjectCopy, modelPath,
                    textureImage.get(), normalImage.get(), ormImage.get(),
                    &rigStructure, &ibm, &clips, emissiveImage.get());
                glbFileWriter.save();
            } else if (hasRig) {
                GlbFileWriter glbFileWriter(rigObjectCopy, modelPath,
                    textureImage.get(), normalImage.get(), ormImage.get(),
                    &rigStructure, &ibm, nullptr, emissiveImage.get());
                glbFileWriter.save();
            } else {
                GlbFileWriter glbFileWriter(uvObject, modelPath,
                    textureImage.get(), normalImage.get(), ormImage.get(), nullptr, nullptr, nullptr, emissiveImage.get());
                glbFileWriter.save();
            }
        } else {
            if (hasRig && !clips.empty()) {
                FbxFileWriter fbxFileWriter(rigObjectCopy, modelPath,
                    textureImage.get(), normalImage.get(), metalnessImage.get(), roughnessImage.get(), aoImage.get(),
                    &rigStructure, &ibm, &clips);
                fbxFileWriter.save();
            } else if (hasRig) {
                FbxFileWriter fbxFileWriter(rigObjectCopy, modelPath,
                    textureImage.get(), normalImage.get(), metalnessImage.get(), roughnessImage.get(), aoImage.get(),
                    &rigStructure, &ibm, nullptr);
                fbxFileWriter.save();
            } else {
                FbxFileWriter fbxFileWriter(uvObject, modelPath,
                    textureImage.get(), normalImage.get(), metalnessImage.get(), roughnessImage.get(), aoImage.get());
                fbxFileWriter.save();
            }
        }

        // All surface materials
        std::vector<dust3d::SurfaceMaterial> materials = {
            dust3d::SurfaceMaterial::Stone,
            dust3d::SurfaceMaterial::Wood,
            dust3d::SurfaceMaterial::Sand,
            dust3d::SurfaceMaterial::Metal,
            dust3d::SurfaceMaterial::Grass,
            dust3d::SurfaceMaterial::Water,
            dust3d::SurfaceMaterial::Dirt,
            dust3d::SurfaceMaterial::Snow
        };

        // Run WAV generation in another thread
        QThread* wavThread = new QThread;
        auto wavWorker = new QObject;
        m_backgroundTasks.add(wavThread, wavWorker);
        wavWorker->moveToThread(wavThread);

        connect(wavThread, &QThread::started, wavWorker, [=]() {
            for (size_t i = 0; i < clips.size(); ++i) {
                const auto& clip = clips[i];
                if (clip.frames.empty())
                    continue;

                auto soundEvents = dust3d::SoundEventDetector::detect(clip, animTypes[i]);
                if (soundEvents.empty())
                    continue;

                for (auto material : materials) {
                    auto soundData = dust3d::SoundGenerator::generate(
                        soundEvents, clip.durationSeconds, material);
                    if (soundData.pcmSamples.empty())
                        continue;

                    auto wavData = dust3d::SoundGenerator::encodeWav(soundData);

                    std::string materialName = dust3d::surfaceMaterialName(material);
                    QString wavFilename = QString("%1/%2_%3_%4.wav")
                                              .arg(directory)
                                              .arg(modelName)
                                              .arg(QString::fromStdString(animNames[i]))
                                              .arg(QString::fromStdString(materialName));

                    QFile file(wavFilename);
                    if (file.open(QIODevice::WriteOnly)) {
                        file.write(reinterpret_cast<const char*>(wavData.data()), static_cast<qint64>(wavData.size()));
                        file.close();
                    }
                }
            }

            wavThread->quit();
        });
        connect(wavThread, &QThread::finished, this, [=]() {
            delete wavWorker;
            progressWidget->close();
            progressWidget->deleteLater();
        });
        connect(wavThread, &QThread::finished, wavThread, &QThread::deleteLater);

        wavThread->start();

        delete worker;
    });
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);

    thread->start();
}

void DocumentWindow::updateXlockButtonState()
{
    if (m_document->xlocked)
        m_xLockButton->setIcon(":/resources/toolbar_x_disabled.svg");
    else
        m_xLockButton->setIcon(":/resources/toolbar_x.svg");
}

void DocumentWindow::updateYlockButtonState()
{
    if (m_document->ylocked)
        m_yLockButton->setIcon(":/resources/toolbar_y_disabled.svg");
    else
        m_yLockButton->setIcon(":/resources/toolbar_y.svg");
}

void DocumentWindow::updateZlockButtonState()
{
    if (m_document->zlocked)
        m_zLockButton->setIcon(":/resources/toolbar_z_disabled.svg");
    else
        m_zLockButton->setIcon(":/resources/toolbar_z.svg");
}

void DocumentWindow::updateRadiusLockButtonState()
{
    if (m_document->radiusLocked)
        m_radiusLockButton->setIcon(":/resources/toolbar_radius_disabled.svg");
    else
        m_radiusLockButton->setIcon(":/resources/toolbar_radius.svg");
}

void DocumentWindow::registerDialog(QWidget* widget)
{
    m_dialogs.push_back(widget);
}

void DocumentWindow::unregisterDialog(QWidget* widget)
{
    m_dialogs.erase(std::remove(m_dialogs.begin(), m_dialogs.end(), widget), m_dialogs.end());
}

void DocumentWindow::setExportWaitingList(const QStringList& filenames)
{
    m_waitingForExportToFilenames = filenames;
}

void DocumentWindow::checkExportWaitingList()
{
    if (m_waitingForExportToFilenames.empty())
        return;

    auto list = m_waitingForExportToFilenames;
    m_waitingForExportToFilenames.clear();

    bool isSuccessful = m_document->isMeshGenerationSucceed();
    // An empty result (e.g. a document that failed to load) is not a successful mesh export.
    if (m_document->currentUvMappedObject().triangles.empty())
        isSuccessful = false;
    for (const auto& filename : list) {
        if (filename.endsWith(".obj")) {
            exportObjToFilename(filename);
            emit waitingExportFinished(filename, isSuccessful);
        } else if (filename.endsWith(".fbx")) {
            exportFbxToFilename(filename, [this, filename, isSuccessful](bool written) {
                emit waitingExportFinished(filename, isSuccessful && written);
            });
        } else if (filename.endsWith(".glb")) {
            exportGlbToFilename(filename, [this, filename, isSuccessful](bool written) {
                emit waitingExportFinished(filename, isSuccessful && written);
            });
        } else if (filename.endsWith(".ds3")) {
            saveTo(filename);
            emit waitingExportFinished(filename, true);
        } else {
            emit waitingExportFinished(filename, false);
        }
    }
}

void DocumentWindow::generateComponentPreviewImages()
{
    // The part list thumbnails are only for the window. A headless export quitting while
    // they render on their own GL thread crashes, so they are not made at all.
    if (m_headless)
        return;

    if (nullptr != m_componentPreviewImagesGenerator) {
        m_isComponentPreviewImagesObsolete = true;
        return;
    }

    m_isComponentPreviewImagesObsolete = false;

    m_componentPreviewImagesGenerator = new MeshPreviewImagesGenerator(new ModelOffscreenRender(m_modelRenderWidget->format()), devicePixelRatioF());

    auto addComponentPreviewInput = [this](Document::Component& component, const dust3d::Uuid& componentId) {
        if (!component.isPreviewMeshObsolete)
            return;
        component.isPreviewMeshObsolete = false;
        auto previewMesh = std::unique_ptr<ModelMesh>(component.takePreviewMesh());
        if (nullptr == previewMesh)
            return;
        bool useFrontView = false;
        if (!component.linkToPartId.isNull()) {
            const auto& part = m_document->findPart(component.linkToPartId);
            if (nullptr != part) {
                if (dust3d::PartTarget::CutFace == part->target)
                    useFrontView = true;
            }
        }
        if (!component.colorImageId.isNull()) {
            const auto& colorImage = ImageForever::get(component.colorImageId);
            if (nullptr != colorImage) {
                previewMesh->setTextureImage(new QImage(*colorImage));
            }
        }
        m_componentPreviewImagesGenerator->addInput(componentId, std::move(previewMesh), useFrontView);
    };

    for (auto& component : m_document->componentMap) {
        addComponentPreviewInput(component.second, component.first);
    }
    addComponentPreviewInput(m_document->rootComponent, dust3d::Uuid());

    updateInprogressIndicator();

    bool useThreadedOpenGL = true;
#if defined(Q_OS_WASM)
    useThreadedOpenGL = false;
#endif

    if (useThreadedOpenGL) {
        QThread* thread = new QThread;
        m_backgroundTasks.add(thread);
        m_componentPreviewImagesGenerator->moveToThread(thread);
        connect(thread, &QThread::started, m_componentPreviewImagesGenerator, &MeshPreviewImagesGenerator::process);
        connect(thread, &QThread::finished, this, &DocumentWindow::componentPreviewImagesReady);
        connect(m_componentPreviewImagesGenerator, &MeshPreviewImagesGenerator::finished, thread, &QThread::quit, Qt::DirectConnection);
        connect(thread, &QThread::finished, thread, &QThread::deleteLater);
        thread->start();
    } else {
        QTimer::singleShot(10, this, [this]() {
            m_componentPreviewImagesGenerator->process();
            componentPreviewImagesReady();
        });
    }
}

void DocumentWindow::componentPreviewImagesReady()
{
    std::unique_ptr<std::map<dust3d::Uuid, QImage>> componentImages;
    componentImages.reset(m_componentPreviewImagesGenerator->takeImages());
    if (nullptr != componentImages) {
        for (const auto& it : *componentImages) {
            m_document->setComponentPreviewImage(it.first, std::make_unique<QImage>(std::move(it.second)));
        }
    }

    decorateComponentPreviewImages();

    delete m_componentPreviewImagesGenerator;
    m_componentPreviewImagesGenerator = nullptr;

    if (m_isComponentPreviewImagesObsolete)
        generateComponentPreviewImages();
    else
        updateInprogressIndicator();
}

void DocumentWindow::decorateComponentPreviewImages()
{
    if (nullptr != m_componentPreviewImagesDecorator) {
        m_isComponentPreviewImageDecorationsObsolete = true;
        return;
    }

    m_isComponentPreviewImageDecorationsObsolete = false;

    QThread* thread = new QThread;
    m_backgroundTasks.add(thread);

    auto previewInputs = std::make_unique<std::vector<ComponentPreviewImagesDecorator::PreviewInput>>();

    auto addDecorateInput = [&previewInputs](Document::Component& component, const dust3d::Uuid& componentId) {
        if (!component.isPreviewImageDecorationObsolete)
            return;
        component.isPreviewImageDecorationObsolete = false;
        if (nullptr == component.previewImage)
            return;
        previewInputs->emplace_back(ComponentPreviewImagesDecorator::PreviewInput {
            componentId,
            std::make_unique<QImage>(*component.previewImage),
            !component.childrenIds.empty() });
    };

    for (auto& component : m_document->componentMap) {
        addDecorateInput(component.second, component.first);
    }
    addDecorateInput(m_document->rootComponent, dust3d::Uuid());
    m_componentPreviewImagesDecorator = std::make_unique<ComponentPreviewImagesDecorator>(std::move(previewInputs));
    m_componentPreviewImagesDecorator->moveToThread(thread);
    connect(thread, &QThread::started, m_componentPreviewImagesDecorator.get(), &ComponentPreviewImagesDecorator::process);
    connect(thread, &QThread::finished, this, &DocumentWindow::componentPreviewImageDecorationsReady);
    connect(m_componentPreviewImagesDecorator.get(), &ComponentPreviewImagesDecorator::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);
    thread->start();

    updateInprogressIndicator();
}

void DocumentWindow::componentPreviewImageDecorationsReady()
{
    auto resultImages = m_componentPreviewImagesDecorator->takeResultImages();
    if (nullptr != resultImages) {
        for (auto& it : *resultImages) {
            if (nullptr == it.second)
                continue;
            auto pixmap = QPixmap::fromImage(*it.second);
            pixmap.setDevicePixelRatio(devicePixelRatioF());
            m_document->setComponentPreviewPixmap(it.first, pixmap);
        }
    }

    m_componentPreviewImagesDecorator.reset();

    if (m_isComponentPreviewImageDecorationsObsolete)
        decorateComponentPreviewImages();
    else
        updateInprogressIndicator();
}

ModelWidget* DocumentWindow::modelWidget()
{
    return m_modelRenderWidget;
}

SkeletonGraphicsWidget* DocumentWindow::canvasGraphicsWidget()
{
    return m_canvasGraphicsWidget;
}

BoneManageWidget* DocumentWindow::boneManageWidget()
{
    return m_boneManageWidget;
}

AnimationManageWidget* DocumentWindow::animationManageWidget()
{
    return m_animationManageWidget;
}

QShortcut* DocumentWindow::createShortcut(QKeySequence key)
{
    auto shortcutIt = m_shortcutMap.find(key);
    if (shortcutIt != m_shortcutMap.end())
        return shortcutIt->second;
    QShortcut* shortcut = new QShortcut(this);
    shortcut->setKey(key);
    m_shortcutMap.insert({ key, shortcut });
    return shortcut;
}

#define defineShortcut(keyVal, widget, funcName)                                     \
    QObject::connect(createShortcut(keyVal), &QShortcut::activated, this, [this]() { \
        if (m_canvasGraphicsWidget)                                                  \
            (m_canvasGraphicsWidget->*funcName)();                                   \
    })

void DocumentWindow::initializeToolShortcuts(SkeletonGraphicsWidget* graphicsWidget)
{
    Q_UNUSED(graphicsWidget);
    QObject::connect(createShortcut(Qt::Key_A), &QShortcut::activated, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutAddMode();
    });
    QObject::connect(createShortcut(Qt::Key_Z), &QShortcut::activated, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutZlock();
    });
    QObject::connect(createShortcut(Qt::Key_Y), &QShortcut::activated, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutYlock();
    });
    QObject::connect(createShortcut(Qt::Key_X), &QShortcut::activated, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutXlock();
    });
    QObject::connect(createShortcut(Qt::Key_S), &QShortcut::activated, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutSelectMode();
    });
    QObject::connect(createShortcut(Qt::Key_Space), &QShortcut::activated, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutShowComponentProperty();
    });
    QObject::connect(createShortcut(Qt::Key_Escape), &QShortcut::activated, this, [this]() {
        if (m_canvasGraphicsWidget)
            m_canvasGraphicsWidget->shortcutEscape();
    });
}

void DocumentWindow::initializeCanvasShortcuts(SkeletonGraphicsWidget* graphicsWidget)
{
    Q_UNUSED(graphicsWidget);
    auto bindActive = [this](const QKeySequence& seq, void (SkeletonGraphicsWidget::*slot)()) {
        QObject::connect(createShortcut(seq), &QShortcut::activated, this, [this, slot]() {
            if (m_canvasGraphicsWidget)
                (m_canvasGraphicsWidget->*slot)();
        });
    };
    bindActive(Qt::Key_Backspace, &SkeletonGraphicsWidget::shortcutDelete);
    bindActive(Qt::ALT | Qt::Key_Minus, &SkeletonGraphicsWidget::shortcutZoomRenderedModelByMinus10);
    bindActive(Qt::Key_Minus, &SkeletonGraphicsWidget::shortcutZoomSelectedByMinus1);
    bindActive(Qt::ALT | Qt::Key_Equal, &SkeletonGraphicsWidget::shortcutZoomRenderedModelBy10);
    bindActive(Qt::Key_Equal, &SkeletonGraphicsWidget::shortcutZoomSelectedBy1);
    bindActive(Qt::Key_Comma, &SkeletonGraphicsWidget::shortcutRotateSelectedByMinus1);
    bindActive(Qt::Key_Period, &SkeletonGraphicsWidget::shortcutRotateSelectedBy1);
    bindActive(Qt::Key_Left, &SkeletonGraphicsWidget::shortcutMoveSelectedToLeft);
    bindActive(Qt::Key_Right, &SkeletonGraphicsWidget::shortcutMoveSelectedToRight);
    bindActive(Qt::Key_Up, &SkeletonGraphicsWidget::shortcutMoveSelectedToUp);
    bindActive(Qt::Key_Down, &SkeletonGraphicsWidget::shortcutMoveSelectedToDown);
    bindActive(Qt::Key_BracketLeft, &SkeletonGraphicsWidget::shortcutScaleSelectedByMinus1);
    bindActive(Qt::Key_BracketRight, &SkeletonGraphicsWidget::shortcutScaleSelectedBy1);
    bindActive(Qt::Key_E, &SkeletonGraphicsWidget::shortcutSwitchProfileOnSelected);
    bindActive(Qt::Key_H, &SkeletonGraphicsWidget::shortcutShowOrHideSelectedPart);
    bindActive(Qt::SHIFT | Qt::Key_H, &SkeletonGraphicsWidget::shortcutHideOtherParts);
    bindActive(Qt::Key_J, &SkeletonGraphicsWidget::shortcutEnableOrDisableSelectedPart);
    bindActive(Qt::Key_L, &SkeletonGraphicsWidget::shortcutLockOrUnlockSelectedPart);
    bindActive(Qt::Key_F, &SkeletonGraphicsWidget::shortcutCheckPartComponent);
}

void DocumentWindow::initializeShortcuts()
{
    initializeToolShortcuts(m_canvasGraphicsWidget);
    initializeCanvasShortcuts(m_canvasGraphicsWidget);

    auto bindActive = [this](const QKeySequence& seq, void (SkeletonGraphicsWidget::*slot)()) {
        QObject::connect(createShortcut(seq), &QShortcut::activated, this, [this, slot]() {
            if (m_canvasGraphicsWidget)
                (m_canvasGraphicsWidget->*slot)();
        });
    };

    bindActive(Qt::Key_M, &SkeletonGraphicsWidget::shortcutXmirrorOnOrOffSelectedPart);
    bindActive(Qt::Key_B, &SkeletonGraphicsWidget::shortcutSubdivedOrNotSelectedPart);
    bindActive(Qt::Key_U, &SkeletonGraphicsWidget::shortcutRoundEndOrNotSelectedPart);
    bindActive(Qt::Key_C, &SkeletonGraphicsWidget::shortcutChamferedOrNotSelectedPart);
    bindActive(Qt::Key_Home, &SkeletonGraphicsWidget::resetViewTransform);

    // Edit menu commands: QShortcut owns the key binding so shortcuts are
    // always active regardless of the QAction's enabled state (which is
    // managed separately in the aboutToShow handler for menu appearance only).
    bindActive(QKeySequence::Undo, &SkeletonGraphicsWidget::shortcutUndo);
    bindActive(QKeySequence::Redo, &SkeletonGraphicsWidget::shortcutRedo);
    bindActive(QKeySequence(Qt::CTRL | Qt::Key_Y), &SkeletonGraphicsWidget::shortcutRedo);
    bindActive(QKeySequence::Cut, &SkeletonGraphicsWidget::shortcutCut);
    bindActive(QKeySequence::Copy, &SkeletonGraphicsWidget::shortcutCopy);
    bindActive(QKeySequence::Paste, &SkeletonGraphicsWidget::shortcutPaste);
    bindActive(QKeySequence::Delete, &SkeletonGraphicsWidget::shortcutDelete);
    bindActive(QKeySequence::SelectAll, &SkeletonGraphicsWidget::shortcutSelectAll);
}

void DocumentWindow::openRecentFile()
{
#if defined(Q_OS_WASM)
#else
    if (!m_documentSaved) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to open another file and lose the unsaved changes?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
#endif
    QAction* action = qobject_cast<QAction*>(sender());
    if (action) {
        QString fileName = action->data().toString();
        openPathAs(fileName, fileName);
    }
}

void DocumentWindow::updateRecentFileActions()
{
#if defined(Q_OS_WASM)
#else
    QStringList files = Preferences::instance().recentFileList();

    for (int i = 0; i < (int)files.size() && i < (int)m_recentFileActions.size(); ++i) {
        QString text = tr("&%1 %2").arg(i + 1).arg(strippedName(files[i]));
        m_recentFileActions[i]->setText(text);
        m_recentFileActions[i]->setData(files[i]);
        m_recentFileActions[i]->setVisible(true);
    }
    for (int j = files.size(); j < (int)m_recentFileActions.size(); ++j)
        m_recentFileActions[j]->setVisible(false);

    bool hasRecentFiles = files.size() > 0;
    m_recentFileSeparatorAction->setVisible(hasRecentFiles);
    if (m_clearRecentFilesAction)
        m_clearRecentFilesAction->setEnabled(hasRecentFiles);
#endif
}

QString DocumentWindow::strippedName(const QString& fullFileName)
{
    return QFileInfo(fullFileName).fileName();
}

bool DocumentWindow::isWorking()
{
    return nullptr == m_inprogressIndicator || m_inprogressIndicator->isSpinning();
}

void DocumentWindow::toggleRenderColor()
{
    m_modelRemoveColor = !m_modelRemoveColor;
    forceUpdateRenderModel();
}

void DocumentWindow::forceUpdateRenderModel()
{
    ModelMesh* mesh = nullptr;
    if (m_document->isMeshGenerating() || m_document->isTextureGenerating()) {
        mesh = m_document->takeResultMesh();
        m_currentUpdatedMeshId = m_document->resultMeshId();
    } else {
        mesh = m_document->takeResultTextureMesh();
        m_currentUpdatedMeshId = m_document->resultTextureMeshId();
        m_currentTextureImageUpdateVersion = m_document->resultTextureImageUpdateVersion();
    }
    if (nullptr != mesh) {
        m_lastMeshVertexCount = mesh->vertices().size();
        m_lastMeshFaceCount = mesh->faces().size();
    } else {
        m_lastMeshVertexCount = 0;
        m_lastMeshFaceCount = 0;
    }
    if (m_modelRemoveColor && mesh)
        mesh->removeColor();
    m_modelRenderWidget->updateMesh(mesh);
    updateStatusBar();
}

void DocumentWindow::updateRenderModel()
{
    qint64 shouldShowId = 0;
    quint64 shouldShowTextureVersion = m_currentTextureImageUpdateVersion;
    if (m_document->isMeshGenerating() || m_document->isTextureGenerating()) {
        shouldShowId = m_document->resultMeshId();
    } else {
        shouldShowId = -(qint64)m_document->resultTextureMeshId();
        shouldShowTextureVersion = m_document->resultTextureImageUpdateVersion();
    }
    if (shouldShowId == m_currentUpdatedMeshId && shouldShowTextureVersion == m_currentTextureImageUpdateVersion) {
        return;
    }
    if (std::abs(shouldShowId) < std::abs(m_currentUpdatedMeshId)) {
        return;
    }
    forceUpdateRenderModel();
}

void DocumentWindow::forceUpdateRenderWireframe()
{
    m_modelRenderWidget->updateWireframeMesh(m_document->takeWireframeMesh());
    m_currentUpdatedWireframeId = m_document->resultMeshId();
}

void DocumentWindow::updateRenderWireframe()
{
    if (m_document->resultMeshId() == m_currentUpdatedWireframeId)
        return;
    forceUpdateRenderWireframe();
}

void DocumentWindow::onBonesDockerVisibilityChanged(bool visible)
{
    if (visible) {
        // Bones docker became active - save current lock states and lock everything
        m_savedXlockState = m_document->xlocked;
        m_savedYlockState = m_document->ylocked;
        m_savedZlockState = m_document->zlocked;
        m_savedRadiusLockState = m_document->radiusLocked;

        // Lock all axes and radius
        m_document->setXlockState(true);
        m_document->setYlockState(true);
        m_document->setZlockState(true);
        m_document->setRadiusLockState(true);

        for (SkeletonGraphicsWidget* canvas : m_allCanvasWidgets)
            canvas->setNodeSelectionEnabled(false);
        m_boneManageWidget->setShortcutsEnabled(true);
    } else {
        // Bones docker became inactive - restore previous lock states
        m_document->setXlockState(m_savedXlockState);
        m_document->setYlockState(m_savedYlockState);
        m_document->setZlockState(m_savedZlockState);
        m_document->setRadiusLockState(m_savedRadiusLockState);

        for (SkeletonGraphicsWidget* canvas : m_allCanvasWidgets)
            canvas->setNodeSelectionEnabled(true);
        m_boneManageWidget->setShortcutsEnabled(false);
    }
}

void DocumentWindow::onAnimationsDockerVisibilityChanged(bool visible)
{
    Q_UNUSED(visible);
    // Placeholder for later animation-related behavior.
}

void DocumentWindow::onCutFacesDockerVisibilityChanged(bool visible)
{
    if (visible) {
        dust3d::Uuid targetPartId = m_document->editingCutFacePartId();
        const Document::Part* existing = targetPartId.isNull() ? nullptr : m_document->findPart(targetPartId);
        if (nullptr == existing || dust3d::PartTarget::CutFace != existing->target)
            targetPartId = m_cutFaceManageWidget->firstCutFacePartId();
        m_document->setCutFaceEditMode(true, targetPartId);
    } else {
        m_document->setCutFaceEditMode(false);
    }
}

void DocumentWindow::showNodePropertyForNodes(const std::vector<dust3d::Uuid>& nodeIds, const QPoint& globalPos)
{
    Q_UNUSED(globalPos);
    if (nodeIds.empty())
        return;

    m_inspectorWidget->setSelectedNodes(nodeIds);
    if (m_unifiedSidebar)
        m_unifiedSidebar->show();
    updateViewportToolbarState();
}

void DocumentWindow::setActiveViewportFrame(QFrame* frame)
{
    if (nullptr == frame)
        return;
    m_activeViewportFrame = frame;
    for (const auto& entry : m_viewportFrames) {
        bool isActive = (entry.second == frame);
        entry.second->setStyleSheet(isActive
                ? "QFrame#viewportFrame { background: #1e1e1e; border: 1px solid #fc6621; }"
                : "QFrame#viewportFrame { background: #1e1e1e; border: 1px solid #383838; }");
    }
    if (m_perspectiveFrame) {
        bool isActive = (m_perspectiveFrame == frame);
        m_perspectiveFrame->setStyleSheet(isActive
                ? "QFrame#viewportFrame { background: #1e1e1e; border: 1px solid #fc6621; }"
                : "QFrame#viewportFrame { background: #1e1e1e; border: 1px solid #383838; }");
    }
}

void DocumentWindow::setActiveCanvasWidget(SkeletonGraphicsWidget* widget)
{
    if (nullptr == widget)
        return;
    m_canvasGraphicsWidget = widget;
    auto frameIt = m_viewportFrames.find(widget);
    if (frameIt != m_viewportFrames.end())
        setActiveViewportFrame(frameIt->second);
    if (m_boneManageWidget)
        m_boneManageWidget->setSkeletonGraphicsWidget(widget);
    updateStatusBar();
}

void DocumentWindow::setSoleViewport(QFrame* targetFrame)
{
    if (m_document && m_document->isCutFaceEditMode()) {
        if (m_sidebarTabWidget && m_sidebarTabWidget->currentIndex() == 1)
            m_sidebarTabWidget->setCurrentIndex(0);
        m_document->setCutFaceEditMode(false);
    }

    if (nullptr == m_workspaceStack || m_workspaceStack->currentIndex() != 0)
        return;

    if (nullptr == targetFrame) {
        if (m_frontFrame)
            m_frontFrame->show();
        if (m_sideFrame)
            m_sideFrame->show();
        if (m_topFrame)
            m_topFrame->show();
        if (m_perspectiveFrame)
            m_perspectiveFrame->show();
        if (m_topRowSplitter) {
            m_topRowSplitter->show();
            if (m_savedTopSplitterSizes.size() == 2)
                m_topRowSplitter->setSizes(m_savedTopSplitterSizes);
        }
        if (m_bottomRowSplitter) {
            m_bottomRowSplitter->show();
            if (m_savedBottomSplitterSizes.size() == 2)
                m_bottomRowSplitter->setSizes(m_savedBottomSplitterSizes);
        }
        if (m_quadVerticalSplitter && m_savedVerticalSplitterSizes.size() == 2)
            m_quadVerticalSplitter->setSizes(m_savedVerticalSplitterSizes);
        m_maximizedViewportFrame = nullptr;
        for (const auto& entry : m_viewportMaxButtons)
            entry.second->setIcon(Theme::awesome()->icon(fa::expand));
        updateViewportToolbarState();
        return;
    }

    if (targetFrame != m_frontFrame && targetFrame != m_sideFrame && targetFrame != m_topFrame && targetFrame != m_perspectiveFrame)
        return;

    if (nullptr == m_maximizedViewportFrame) {
        if (m_topRowSplitter)
            m_savedTopSplitterSizes = m_topRowSplitter->sizes();
        if (m_bottomRowSplitter)
            m_savedBottomSplitterSizes = m_bottomRowSplitter->sizes();
        if (m_quadVerticalSplitter)
            m_savedVerticalSplitterSizes = m_quadVerticalSplitter->sizes();
    }

    bool inTopRow = (targetFrame == m_frontFrame || targetFrame == m_sideFrame);
    for (QFrame* frame : { m_frontFrame, m_sideFrame, m_topFrame, m_perspectiveFrame }) {
        if (frame)
            frame->setVisible(frame == targetFrame);
    }
    if (m_topRowSplitter)
        m_topRowSplitter->setVisible(inTopRow);
    if (m_bottomRowSplitter)
        m_bottomRowSplitter->setVisible(!inTopRow);

    m_maximizedViewportFrame = targetFrame;
    for (const auto& entry : m_viewportMaxButtons)
        entry.second->setIcon(Theme::awesome()->icon(entry.first == targetFrame ? fa::compress : fa::expand));

    if (targetFrame == m_perspectiveFrame) {
        setActiveViewportFrame(m_perspectiveFrame);
    } else {
        for (const auto& entry : m_viewportFrames) {
            if (entry.second == targetFrame) {
                setActiveCanvasWidget(entry.first);
                break;
            }
        }
    }
    updateViewportToolbarState();
}

void DocumentWindow::toggleMaximizeViewport(QFrame* targetFrame)
{
    if (nullptr == targetFrame)
        return;
    setSoleViewport(m_maximizedViewportFrame == targetFrame ? nullptr : targetFrame);
}

void DocumentWindow::syncSelectionFrom(SkeletonGraphicsWidget* source)
{
    if (nullptr == source || m_syncingSelection)
        return;
    m_syncingSelection = true;
    std::set<dust3d::Uuid> nodeIds;
    std::set<dust3d::Uuid> edgeIds;
    source->readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIds, &edgeIds);
    for (SkeletonGraphicsWidget* canvas : m_allCanvasWidgets) {
        if (canvas != source)
            canvas->setSelectionIds(nodeIds, edgeIds);
    }
    m_syncingSelection = false;
}

void DocumentWindow::setSnapToGrid(bool enabled)
{
    if (m_snapToGrid == enabled)
        return;
    m_snapToGrid = enabled;
    for (SkeletonGraphicsWidget* canvas : m_allCanvasWidgets) {
        if (canvas)
            canvas->setSnapToGrid(enabled);
    }
    updateViewportToolbarState();
}

void DocumentWindow::updateViewportToolbarState()
{
    if (nullptr == m_document)
        return;
    if (m_toolbarQuadViewButton) {
        QSignalBlocker b(m_toolbarQuadViewButton);
        m_toolbarQuadViewButton->setChecked(nullptr == m_maximizedViewportFrame);
    }
    if (m_toolbarFrontViewButton) {
        QSignalBlocker b(m_toolbarFrontViewButton);
        m_toolbarFrontViewButton->setChecked(m_maximizedViewportFrame == m_frontFrame);
    }
    if (m_toolbarSideViewButton) {
        QSignalBlocker b(m_toolbarSideViewButton);
        m_toolbarSideViewButton->setChecked(m_maximizedViewportFrame == m_sideFrame);
    }
    if (m_toolbarTopViewButton) {
        QSignalBlocker b(m_toolbarTopViewButton);
        m_toolbarTopViewButton->setChecked(m_maximizedViewportFrame == m_topFrame);
    }
    if (m_toolbar3dViewButton) {
        QSignalBlocker b(m_toolbar3dViewButton);
        m_toolbar3dViewButton->setChecked(m_maximizedViewportFrame == m_perspectiveFrame);
    }
    bool isAdd = (Document::EditMode::Add == m_document->editMode);
    if (m_addModeButton) {
        QSignalBlocker b(m_addModeButton);
        m_addModeButton->setChecked(isAdd);
    }
    if (m_selectModeButton) {
        QSignalBlocker b(m_selectModeButton);
        m_selectModeButton->setChecked(Document::EditMode::Select == m_document->editMode);
    }
    if (m_toolbarWireframeButton && m_modelRenderWidget) {
        QSignalBlocker b(m_toolbarWireframeButton);
        m_toolbarWireframeButton->setChecked(m_modelRenderWidget->isWireframeVisible());
    }
    if (m_toolbarColorButton) {
        QSignalBlocker b(m_toolbarColorButton);
        m_toolbarColorButton->setChecked(!m_modelRemoveColor);
    }
    if (m_toolbarSnapGridButton) {
        QSignalBlocker b(m_toolbarSnapGridButton);
        m_toolbarSnapGridButton->setChecked(m_snapToGrid);
    }
    if (m_toggleSnapToGridAction) {
        QSignalBlocker b(m_toggleSnapToGridAction);
        m_toggleSnapToGridAction->setChecked(m_snapToGrid);
    }
    if (m_toolbarSidebarButton && m_unifiedSidebar) {
        QSignalBlocker b(m_toolbarSidebarButton);
        m_toolbarSidebarButton->setChecked(m_unifiedSidebar->isVisible());
    }
}

void DocumentWindow::updateCutFaceBanner()
{
    if (nullptr == m_cutFaceBanner || nullptr == m_document)
        return;
    if (!m_document->isCutFaceEditMode() || m_document->editingCutFacePartId().isNull()) {
        m_cutFaceBanner->hide();
        return;
    }
    const Document::Part* part = m_document->findPart(m_document->editingCutFacePartId());
    if (nullptr == part) {
        m_cutFaceBanner->hide();
        return;
    }
    const Document::Component* comp = m_document->findComponent(part->componentId);
    QString name = (nullptr != comp && !comp->name.trimmed().isEmpty()) ? comp->name : part->name;
    if (name.trimmed().isEmpty())
        name = tr("Cut Face");
    if (m_cutFaceBannerLabel)
        m_cutFaceBannerLabel->setText(tr("Editing Cut Face: %1").arg(name));
    m_cutFaceBanner->show();
}

void DocumentWindow::updateStatusBar()
{
    if (nullptr == m_document || nullptr == m_statusSelectionLabel || nullptr == m_statusMeshLabel)
        return;

    QString viewportName = tr("Front (XY)");
    if (m_canvasGraphicsWidget == m_sideCanvasWidget)
        viewportName = tr("Side (ZY)");
    else if (m_canvasGraphicsWidget == m_topCanvasWidget)
        viewportName = tr("Top (XZ)");
    else if (m_canvasGraphicsWidget == m_cutFaceCanvasWidget)
        viewportName = tr("Cut Face");

    QString modeText;
    if (m_document->isCutFaceEditMode()) {
        modeText = tr("Cut Face Workspace");
    } else if (Document::EditMode::Add == m_document->editMode) {
        modeText = tr("Mode: Add (%1)").arg(viewportName);
    } else {
        modeText = tr("Mode: Select (%1)").arg(viewportName);
    }

    std::set<dust3d::Uuid> nodeIds;
    if (m_canvasGraphicsWidget)
        m_canvasGraphicsWidget->readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIds);

    QString selectionText;
    if (nodeIds.size() == 1) {
        const Document::Node* node = m_document->findNode(*nodeIds.begin());
        if (nullptr != node) {
            selectionText = tr("Node R:%1  Rot:%2°  Scale:(%3, %4)  |  Wheel:Radius  Shift+Wheel:Rotate")
                                .arg(node->radius, 0, 'f', 3)
                                .arg(qRound(node->cutRotation * 180.0f))
                                .arg(node->deformWidth, 0, 'f', 2)
                                .arg(node->deformThickness, 0, 'f', 2);
        }
    } else if (!nodeIds.empty()) {
        selectionText = tr("%1 nodes selected  |  Wheel:Scale  Shift+Wheel:Rotate").arg(nodeIds.size());
    } else {
        selectionText = tr("Middle/Alt+Drag: Pan  |  Wheel/Alt+Wheel: Zoom  |  Tab: Maximize  |  Home: Reset View");
    }

    m_statusSelectionLabel->setText(modeText + "   |   " + selectionText);

    QString statusTag = m_isLastMeshGenerationSucceed ? tr("OK") : tr("Mesh Warning");
    m_statusMeshLabel->setText(tr("Verts: %1   Faces: %2   [%3]")
            .arg(m_lastMeshVertexCount)
            .arg(m_lastMeshFaceCount)
            .arg(statusTag));
    m_statusMeshLabel->setStyleSheet(m_isLastMeshGenerationSucceed
            ? "QLabel { padding: 0 8px; color: #a8c4a8; }"
            : "QLabel { padding: 0 8px; color: #fc8844; font-weight: 600; }");
}
