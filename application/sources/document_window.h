#ifndef DUST3D_APPLICATION_DOCUMENT_WINDOW_H_
#define DUST3D_APPLICATION_DOCUMENT_WINDOW_H_

#include "background_task_group.h"
#include "component_preview_images_decorator.h"
#include "graphics_container_widget.h"
#include "mesh_preview_images_generator.h"
#include "model_widget.h"
#include <QAction>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QShowEvent>
#include <QString>
#include <QStringList>
#include <functional>
#include <map>
#include <memory>
#include <vector>

class Document;
class SkeletonGraphicsWidget;
class PartManageWidget;
class CutFaceManageWidget;
class InspectorWidget;
class BoneManageWidget;
class AnimationManageWidget;
class ToolbarButton;
class SpinnableToolbarIcon;
class ModelWidget;
class TurnaroundOverlayWidget;
class QCheckBox;
class QFrame;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QToolButton;
class QVBoxLayout;

class DocumentWindow : public QMainWindow {
    Q_OBJECT
signals:
    void initialized();
    void uninialized();
    void waitingExportFinished(const QString& filename, bool isSuccessful);
    void workingStatusChanged(bool isWorking);

public:
    DocumentWindow();
    ~DocumentWindow();
    Document* document();
    ModelWidget* modelWidget();
    SkeletonGraphicsWidget* canvasGraphicsWidget();
    BoneManageWidget* boneManageWidget();
    AnimationManageWidget* animationManageWidget();
    bool isWorking();
    static DocumentWindow* createDocumentWindow(bool visible = true);
    static const std::map<DocumentWindow*, dust3d::Uuid>& documentWindows();
    static void showAcknowlegements();
    static void showContributors();
    static void showSupporters();
    static void showAbout();
    static size_t total();

protected:
    void showEvent(QShowEvent* event);
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event);
    void mousePressEvent(QMouseEvent* event);
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
public slots:
    void changeTurnaround();
    void loadTurnaroundImageFiles(QStringList fileNames);
    void eraseTurnaround();
    void save();
    void saveTo(const QString& saveAsFilename);
    void open();
    void openPathDataAs(const QString& path, const QByteArray& fileData, const QString& asName);
    void openPathAs(const QString& path, const QString& asName);
    void addHumanHead();
    void importDocument();
    void importDocumentFromPath(const QString& path);
    bool openDroppedDs3File(const QString& filename);
    void exportObjResult();
    void exportGlbResult();
    void exportFbxResult();
    void exportGlbAndWavsResult();
    void exportFbxAndWavsResult();
    void newWindow();
    void newDocument();
    void saveAs();
    void saveAll();
    void gotoHomepage();
    void about();
    void reportIssues();
    void seeAcknowlegements();
    void seeContributors();
    void seeSupporters();
    void documentChanged();
    void updateXlockButtonState();
    void updateYlockButtonState();
    void updateZlockButtonState();
    void updateRadiusLockButtonState();
    void registerDialog(QWidget* widget);
    void unregisterDialog(QWidget* widget);
    void setExportWaitingList(const QStringList& filenames);
    void checkExportWaitingList();
    void exportObjToFilename(const QString& filename);
    void exportFbxToFilename(const QString& filename, std::function<void(bool)> onFinished = nullptr);
    void exportGlbToFilename(const QString& filename, std::function<void(bool)> onFinished = nullptr);
    void exportModelAndWavs(const QString& directory, const QString& format);
    void generateComponentPreviewImages();
    void componentPreviewImagesReady();
    void decorateComponentPreviewImages();
    void componentPreviewImageDecorationsReady();
    void updateInprogressIndicator();
    void updateTurnaroundShortcutsOverlay();
    void openRecentFile();
    void updateRecentFileActions();
    void toggleRenderColor();
    void updateRenderModel();
    void forceUpdateRenderModel();
    void updateRenderWireframe();
    void forceUpdateRenderWireframe();
    void onBonesDockerVisibilityChanged(bool visible);
    void onAnimationsDockerVisibilityChanged(bool visible);
    void onCutFacesDockerVisibilityChanged(bool visible);
    void showNodePropertyForNodes(const std::vector<dust3d::Uuid>& nodeIds, const QPoint& globalPos);
    void setActiveCanvasWidget(SkeletonGraphicsWidget* widget);
    void setActiveViewportFrame(QFrame* frame);
    void toggleMaximizeViewport(QFrame* frame);
    void setSoleViewport(QFrame* frame);
    void setSnapToGrid(bool enabled);
    void syncSelectionFrom(SkeletonGraphicsWidget* source);
    void updateViewportToolbarState();
    void updateCutFaceBanner();
    void updateStatusBar();
    void showKeyboardShortcuts();

private:
    void canvasOrigin(float* originX, float* originY, float* originZ);
    BackgroundTaskGroup m_backgroundTasks;
    void setCurrentFilename(const QString& filename);
    void updateTitle();
    void initializeShortcuts();
    void initializeToolShortcuts(SkeletonGraphicsWidget* graphicsWidget);
    void initializeCanvasShortcuts(SkeletonGraphicsWidget* graphicsWidget);
    void makeDockWidgetsNonFocusable();
    QShortcut* createShortcut(QKeySequence key);
    QString strippedName(const QString& fullFileName);
    bool openFiles(const QStringList& pathList);
    void reset();
    void unifySnapshotEdgeLinkDirection(dust3d::Snapshot& snapshot);

    Document* m_document = nullptr;
    bool m_firstShow = true;
    bool m_documentSaved = true;
    std::vector<QWidget*> m_dialogs;
    bool m_isLastMeshGenerationSucceed = true;
    qint64 m_currentUpdatedMeshId = 0;
    quint64 m_currentUpdatedWireframeId = 0;
    quint64 m_currentTextureImageUpdateVersion = 0;
    QStringList m_waitingForExportToFilenames;

    QString m_currentFilename;

    ModelWidget* m_modelRenderWidget = nullptr;
    // Leave at once: windows away, exports under way finished, everything else dropped.
    static void quitNow();
    SkeletonGraphicsWidget* m_canvasGraphicsWidget = nullptr;
    SkeletonGraphicsWidget* m_frontCanvasWidget = nullptr;
    SkeletonGraphicsWidget* m_sideCanvasWidget = nullptr;
    SkeletonGraphicsWidget* m_topCanvasWidget = nullptr;
    SkeletonGraphicsWidget* m_cutFaceCanvasWidget = nullptr;
    std::vector<SkeletonGraphicsWidget*> m_allCanvasWidgets;
    std::map<SkeletonGraphicsWidget*, QFrame*> m_viewportFrames;
    GraphicsContainerWidget* m_graphicsContainerWidget = nullptr;
    TurnaroundOverlayWidget* m_turnaroundShortcutsOverlay = nullptr;
    QWidget* m_turnaroundRecentFilesContainer = nullptr;
    QVBoxLayout* m_turnaroundRecentFilesLayout = nullptr;
    QWidget* m_leftToolPanel = nullptr;
    QMenu* m_fileMenu = nullptr;
    QMenu* m_editMenu = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    QAction* m_cutAction = nullptr;
    QAction* m_copyAction = nullptr;
    QAction* m_pasteAction = nullptr;
    QAction* m_deleteAction = nullptr;
    QAction* m_selectAllAction = nullptr;
    QAction* m_keyboardShortcutsAction = nullptr;
    QAction* m_newDocumentAction = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_saveAsAction = nullptr;
    QAction* m_saveAllAction = nullptr;
    QAction* m_changeTurnaroundAction = nullptr;
    QAction* m_eraseTurnaroundAction = nullptr;
    std::vector<QAction*> m_recentFileActions;
    QAction* m_recentFileSeparatorAction = nullptr;
    QAction* m_clearRecentFilesAction = nullptr;
    QAction* m_quitAction = nullptr;

    QAction* m_exportAsObjAction = nullptr;
    QAction* m_exportAsGlbAction = nullptr;
    QAction* m_exportAsFbxAction = nullptr;
    QAction* m_exportAsGlbAndWavsAction = nullptr;
    QAction* m_exportAsFbxAndWavsAction = nullptr;

    QMenu* m_viewMenu = nullptr;
    QAction* m_toggleWireframeAction = nullptr;
    QAction* m_toggleColorAction = nullptr;
    QAction* m_toggleSnapToGridAction = nullptr;
    bool m_modelRemoveColor = false;
    bool m_snapToGrid = false;

    QMenu* m_windowMenu = nullptr;
    QAction* m_showPartsListAction = nullptr;
    QAction* m_showPropertiesAction = nullptr;
    QAction* m_showCutFacesListAction = nullptr;
    QAction* m_showBonesListAction = nullptr;
    QAction* m_showAnimationsListAction = nullptr;
    QAction* m_showDebugDialogAction = nullptr;
    QAction* m_workflowReplayAction = nullptr;

    QMenu* m_helpMenu = nullptr;
    QAction* m_gotoHomepageAction = nullptr;
    QAction* m_aboutAction = nullptr;
    QAction* m_reportIssuesAction = nullptr;
    QAction* m_seeContributorsAction = nullptr;
    QAction* m_seeSupportersAction = nullptr;
    QAction* m_seeAcknowlegementsAction = nullptr;
    QAction* m_seeReferenceGuideAction = nullptr;

    ToolbarButton* m_addModeButton = nullptr;
    ToolbarButton* m_selectModeButton = nullptr;
    ToolbarButton* m_xLockButton = nullptr;
    ToolbarButton* m_yLockButton = nullptr;
    ToolbarButton* m_zLockButton = nullptr;
    ToolbarButton* m_radiusLockButton = nullptr;

    MeshPreviewImagesGenerator* m_componentPreviewImagesGenerator = nullptr;
    // Batch export (no window shown): skip work that only feeds the on-screen UI.
    bool m_headless = false;
    bool m_isComponentPreviewImagesObsolete = false;

    std::unique_ptr<ComponentPreviewImagesDecorator> m_componentPreviewImagesDecorator;
    bool m_isComponentPreviewImageDecorationsObsolete = false;

    PartManageWidget* m_partManageWidget = nullptr;
    CutFaceManageWidget* m_cutFaceManageWidget = nullptr;
    InspectorWidget* m_inspectorWidget = nullptr;
    BoneManageWidget* m_boneManageWidget = nullptr;
    AnimationManageWidget* m_animationManageWidget = nullptr;
    QSplitter* m_mainHorizontalSplitter = nullptr;
    QWidget* m_unifiedSidebar = nullptr;
    QTabWidget* m_sidebarTabWidget = nullptr;

    QStackedWidget* m_workspaceStack = nullptr;
    QSplitter* m_quadVerticalSplitter = nullptr;
    QSplitter* m_topRowSplitter = nullptr;
    QSplitter* m_bottomRowSplitter = nullptr;
    QFrame* m_frontFrame = nullptr;
    QFrame* m_sideFrame = nullptr;
    QFrame* m_topFrame = nullptr;
    QFrame* m_perspectiveFrame = nullptr;
    QFrame* m_activeViewportFrame = nullptr;
    QFrame* m_maximizedViewportFrame = nullptr;
    std::map<QFrame*, QToolButton*> m_viewportMaxButtons;
    QList<int> m_savedTopSplitterSizes;
    QList<int> m_savedBottomSplitterSizes;
    QList<int> m_savedVerticalSplitterSizes;
    QToolButton* m_toolbarQuadViewButton = nullptr;
    QToolButton* m_toolbarFrontViewButton = nullptr;
    QToolButton* m_toolbarSideViewButton = nullptr;
    QToolButton* m_toolbarTopViewButton = nullptr;
    QToolButton* m_toolbar3dViewButton = nullptr;
    QToolButton* m_toolbarWireframeButton = nullptr;
    QToolButton* m_toolbarColorButton = nullptr;
    QToolButton* m_toolbarSnapGridButton = nullptr;
    QToolButton* m_toolbarSidebarButton = nullptr;
    bool m_syncingSelection = false;
    bool m_syncingSplitters = false;

    QWidget* m_cutFaceBanner = nullptr;
    QLabel* m_cutFaceBannerLabel = nullptr;

    QLabel* m_statusSelectionLabel = nullptr;
    QLabel* m_statusMeshLabel = nullptr;
    size_t m_lastMeshVertexCount = 0;
    size_t m_lastMeshFaceCount = 0;

    bool m_savedXlockState = false;
    bool m_savedYlockState = false;
    bool m_savedZlockState = false;
    bool m_savedRadiusLockState = false;

    SpinnableToolbarIcon* m_inprogressIndicator = nullptr;
    std::unique_ptr<QMenu> m_nodePropertyMenu;

    std::map<QKeySequence, QShortcut*> m_shortcutMap;

private:
    static void ensureFileExtension(QString* filename, const QString& extension);
    static QString exportedFilename(const QString& filename, const QString& extension);
};

#endif
