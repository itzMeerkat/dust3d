#include "skeleton_graphics_widget.h"
#include "skeleton_graphics_edge_item.h"
#include "skeleton_graphics_node_item.h"
#include "skeleton_graphics_origin_item.h"
#include "skeleton_graphics_selection_item.h"
#include "theme.h"
#include <QApplication>
#include <QBitmap>
#include <QDebug>
#include <QGuiApplication>
#include <QMatrix4x4>
#include <QMenu>
#include <QScrollBar>
#include <QTimer>
#include <QVector2D>
#include <QtGlobal>
#include <algorithm>
#include <cmath>
#include <queue>

namespace {
constexpr double kCanonicalCanvasSize = 1000.0;
constexpr double kGridSnapStepUnified = 0.05;
const QColor kViewportBackgroundColor(0x30, 0x30, 0x30);
}

SkeletonGraphicsWidget::SkeletonGraphicsWidget(const Document* document)
    : m_document(document)
{
    setRenderHint(QPainter::Antialiasing, false);
    setBackgroundBrush(QBrush(kViewportBackgroundColor, Qt::SolidPattern));
    setContentsMargins(0, 0, 0, 0);
    setFrameStyle(QFrame::NoFrame);

    setAlignment(Qt::AlignCenter);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setResizeAnchor(QGraphicsView::AnchorViewCenter);

    setScene(new QGraphicsScene());

    // (the view covers the whole pane and is moved by fitting or panning/zooming, never by scroll bars)
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_canvasSize = QSizeF(kCanonicalCanvasSize, kCanonicalCanvasSize);

    // Reference image canvas sheet: only shown when a turnaround image is loaded in this view.
    m_canvasItem = new QGraphicsRectItem(QRectF(0.0, 0.0, kCanonicalCanvasSize, kCanonicalCanvasSize));
    m_canvasItem->setBrush(QBrush(Theme::altDarkBackground.darker(125)));
    QPen canvasPen(Theme::separator);
    canvasPen.setCosmetic(true);
    m_canvasItem->setPen(canvasPen);
    m_canvasItem->setAcceptedMouseButtons(Qt::NoButton);
    m_canvasItem->setZValue(-10.0);
    m_canvasItem->hide();
    scene()->addItem(m_canvasItem);

    m_backgroundItem = new QGraphicsPixmapItem();
    m_backgroundItem->setZValue(-5.0);
    m_backgroundItem->hide();
    enableBackgroundBlur();
    scene()->addItem(m_backgroundItem);

    m_cursorNodeItem = new SkeletonGraphicsNodeItem();
    m_cursorNodeItem->setBaseColor(viewPlaneNodeColor());
    m_cursorNodeItem->hide();
    m_cursorNodeItem->setData(0, "cursorNode");
    scene()->addItem(m_cursorNodeItem);

    m_cursorEdgeItem = new SkeletonGraphicsEdgeItem();
    m_cursorEdgeItem->hide();
    m_cursorEdgeItem->setData(0, "cursorEdge");
    scene()->addItem(m_cursorEdgeItem);

    m_selectionItem = new SkeletonGraphicsSelectionItem();
    m_selectionItem->hide();
    scene()->addItem(m_selectionItem);

    m_mainOriginItem = new SkeletonGraphicsOriginItem(Document::Profile::Main);
    m_mainOriginItem->setRotated(m_rotated);
    m_mainOriginItem->hide();
    scene()->addItem(m_mainOriginItem);

    m_sideOriginItem = new SkeletonGraphicsOriginItem(Document::Profile::Side);
    m_sideOriginItem->hide();
    scene()->addItem(m_sideOriginItem);

    m_cutFaceHorizontalAxisItem = new QGraphicsLineItem();
    m_cutFaceHorizontalAxisItem->setAcceptedMouseButtons(Qt::NoButton);
    m_cutFaceHorizontalAxisItem->setZValue(-1.0);
    m_cutFaceHorizontalAxisItem->hide();
    scene()->addItem(m_cutFaceHorizontalAxisItem);

    m_cutFaceSymmetryAxisItem = new QGraphicsLineItem();
    m_cutFaceSymmetryAxisItem->setAcceptedMouseButtons(Qt::NoButton);
    m_cutFaceSymmetryAxisItem->setZValue(-1.0);
    m_cutFaceSymmetryAxisItem->hide();
    scene()->addItem(m_cutFaceSymmetryAxisItem);

    m_modelSymmetryAxisItem = new QGraphicsLineItem();
    m_modelSymmetryAxisItem->setAcceptedMouseButtons(Qt::NoButton);
    m_modelSymmetryAxisItem->setZValue(-1.0);
    m_modelSymmetryAxisItem->hide();
    scene()->addItem(m_modelSymmetryAxisItem);

    m_cutFaceEmptyHintItem = new QGraphicsSimpleTextItem(tr("No Cut Face yet.\nClick '+' in the Cut Faces panel to create one."));
    m_cutFaceEmptyHintItem->setBrush(QBrush(QColor(170, 170, 170)));
    m_cutFaceEmptyHintItem->setAcceptedMouseButtons(Qt::NoButton);
    m_cutFaceEmptyHintItem->setZValue(1.0);
    m_cutFaceEmptyHintItem->hide();
    scene()->addItem(m_cutFaceEmptyHintItem);

    scene()->setSceneRect(QRectF(-10.0 * kCanonicalCanvasSize, -10.0 * kCanonicalCanvasSize, 21.0 * kCanonicalCanvasSize, 21.0 * kCanonicalCanvasSize));

    setMouseTracking(true);

    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &SkeletonGraphicsWidget::customContextMenuRequested, this, &SkeletonGraphicsWidget::showContextMenu);

    setAcceptDrops(true);
}

SkeletonGraphicsWidget::~SkeletonGraphicsWidget()
{
    m_backgroundTasks.waitForDone();
    delete m_ikMover;
    delete m_turnaroundLoader;
    delete m_backgroundImage;
}

void SkeletonGraphicsWidget::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        for (const auto& url : event->mimeData()->urls()) {
            QString suffix = url.toLocalFile().toLower();
            if (suffix.endsWith(".png") || suffix.endsWith(".jpg") || suffix.endsWith(".jpeg") || suffix.endsWith(".bmp") || suffix.endsWith(".ds3")) {
                event->acceptProposedAction();
                return;
            }
        }
    }
}

void SkeletonGraphicsWidget::dragMoveEvent(QDragMoveEvent* event)
{
    event->acceptProposedAction();
}

void SkeletonGraphicsWidget::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }
    QStringList fileNames;
    for (const auto& url : event->mimeData()->urls()) {
        QString filePath = url.toLocalFile();
        QString lower = filePath.toLower();
        if (lower.endsWith(".png") || lower.endsWith(".jpg") || lower.endsWith(".jpeg") || lower.endsWith(".bmp")) {
            fileNames.append(filePath);
        }
    }
    if (!fileNames.isEmpty()) {
        emit loadedTurnaroundImageFiles(fileNames);
        event->acceptProposedAction();
        return;
    }

    for (const auto& url : event->mimeData()->urls()) {
        QString filePath = url.toLocalFile();
        if (filePath.toLower().endsWith(".ds3")) {
            emit droppedDs3File(filePath);
            event->acceptProposedAction();
            return;
        }
    }

    event->ignore();
}

void SkeletonGraphicsWidget::setRotated(bool rotated)
{
    if (m_rotated == rotated)
        return;
    m_rotated = rotated;
    if (nullptr != m_mainOriginItem)
        m_mainOriginItem->setRotated(m_rotated);
    updateItems();
}

void SkeletonGraphicsWidget::setModelWidget(ModelWidget* modelWidget)
{
    m_modelWidget = modelWidget;
}

void SkeletonGraphicsWidget::enableBackgroundBlur()
{
    m_backgroundItem->setOpacity(m_turnaroundOpacity);
}

void SkeletonGraphicsWidget::disableBackgroundBlur()
{
    m_backgroundItem->setOpacity(1);
}

void SkeletonGraphicsWidget::setBackgroundBlur(float turnaroundOpacity)
{
    m_turnaroundOpacity = turnaroundOpacity;
    m_backgroundItem->setOpacity(m_turnaroundOpacity);
}

void SkeletonGraphicsWidget::shortcutEscape()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select != m_document->editMode) {
        emit setEditMode(Document::EditMode::Select);
        return;
    }
}

void SkeletonGraphicsWidget::shortcutShowComponentProperty()
{
    if (!isVisible())
        return;

    std::set<dust3d::Uuid> partIds;
    for (const auto& item : m_rangeSelectionSet) {
        if (item->data(0) == "node") {
            const auto* node = m_document->findNode(((SkeletonGraphicsNodeItem*)item)->id());
            if (nullptr != node)
                partIds.insert(node->partId);
        } else if (item->data(0) == "edge") {
            const auto* edge = m_document->findEdge(((SkeletonGraphicsEdgeItem*)item)->id());
            if (nullptr != edge)
                partIds.insert(edge->partId);
        }
    }
    if (nullptr != m_hoveredNodeItem) {
        const auto* node = m_document->findNode(m_hoveredNodeItem->id());
        if (nullptr != node)
            partIds.insert(node->partId);
    } else if (nullptr != m_hoveredEdgeItem) {
        const auto* edge = m_document->findEdge(m_hoveredEdgeItem->id());
        if (nullptr != edge)
            partIds.insert(edge->partId);
    }
    if (partIds.empty())
        return;

    emit showComponentPropertyRequested(partIds);
}

void SkeletonGraphicsWidget::showContextMenu(const QPoint& pos)
{
    if (Document::EditMode::Add == m_document->editMode) {
        emit setEditMode(Document::EditMode::Select);
        return;
    }

    if (Document::EditMode::Select != m_document->editMode) {
        return;
    }

    m_contextMenu.reset(new QMenu(this));

    QAction* addAction = new QAction(tr("Add..."), m_contextMenu.get());
    connect(addAction, &QAction::triggered, [=]() {
        emit setEditMode(Document::EditMode::Add);
    });
    m_contextMenu->addAction(addAction);

    if (hasNodeSelection()) {
        QPoint globalPos = mapToGlobal(pos);
        QAction* nodePropertyAction = new QAction(tr("Node Properties..."), m_contextMenu.get());
        connect(nodePropertyAction, &QAction::triggered, this, [this, globalPos]() {
            std::set<dust3d::Uuid> nodeIdSet;
            readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIdSet);
            if (nodeIdSet.empty())
                return;
            std::vector<dust3d::Uuid> nodeIds(nodeIdSet.begin(), nodeIdSet.end());
            emit showNodePropertyRequested(nodeIds, globalPos);
        });
        m_contextMenu->addAction(nodePropertyAction);
    }

    m_contextMenu->addSeparator();

    QAction* undoAction = new QAction(tr("Undo\tCtrl+Z"), m_contextMenu.get());
    if (m_document->undoable()) {
        connect(undoAction, &QAction::triggered, m_document, &Document::undo);
        m_contextMenu->addAction(undoAction);
    }

    QAction* redoAction = new QAction(tr("Redo\tCtrl+Y"), m_contextMenu.get());
    if (m_document->redoable()) {
        connect(redoAction, &QAction::triggered, m_document, &Document::redo);
        m_contextMenu->addAction(redoAction);
    }

    if (m_document->undoable() || m_document->redoable())
        m_contextMenu->addSeparator();

    QAction* deleteAction = new QAction(tr("Delete\tDel"), m_contextMenu.get());
    if (hasSelection()) {
        connect(deleteAction, &QAction::triggered, this, &SkeletonGraphicsWidget::deleteSelected);
        m_contextMenu->addAction(deleteAction);
    }

    QAction* breakAction = new QAction(tr("Split"), m_contextMenu.get());
    if (hasEdgeSelection()) {
        connect(breakAction, &QAction::triggered, this, &SkeletonGraphicsWidget::breakSelected);
        m_contextMenu->addAction(breakAction);
    }

    QAction* reduceAction = new QAction(tr("Reduce"), m_contextMenu.get());
    if (hasSelection()) {
        connect(reduceAction, &QAction::triggered, this, &SkeletonGraphicsWidget::reduceSelected);
        m_contextMenu->addAction(reduceAction);
    }

    QAction* reverseAction = new QAction(tr("Reverse"), m_contextMenu.get());
    if (hasEdgeSelection()) {
        connect(reverseAction, &QAction::triggered, this, &SkeletonGraphicsWidget::reverseSelectedEdges);
        m_contextMenu->addAction(reverseAction);
    }

    QAction* connectAction = new QAction(tr("Connect"), m_contextMenu.get());
    if (hasTwoDisconnectedNodesSelection()) {
        connect(connectAction, &QAction::triggered, this, &SkeletonGraphicsWidget::connectSelected);
        m_contextMenu->addAction(connectAction);
    }

    if (hasSelection())
        m_contextMenu->addSeparator();

    QAction* cutAction = new QAction(tr("Cut\tCtrl+X"), m_contextMenu.get());
    if (hasSelection()) {
        connect(cutAction, &QAction::triggered, this, &SkeletonGraphicsWidget::cut);
        m_contextMenu->addAction(cutAction);
    }

    QAction* copyAction = new QAction(tr("Copy\tCtrl+C"), m_contextMenu.get());
    if (hasNodeSelection()) {
        connect(copyAction, &QAction::triggered, this, &SkeletonGraphicsWidget::copy);
        m_contextMenu->addAction(copyAction);
    }

    QAction* pasteAction = new QAction(tr("Paste\tCtrl+V"), m_contextMenu.get());
    if (m_document->hasPastableNodesInClipboard()) {
        connect(pasteAction, &QAction::triggered, m_document, &Document::paste);
        m_contextMenu->addAction(pasteAction);
    }

    if (hasMultipleSelection() || hasSelection())
        m_contextMenu->addSeparator();

    QAction* flipHorizontallyAction = new QAction(tr("H Flip"), m_contextMenu.get());
    if (hasMultipleSelection()) {
        connect(flipHorizontallyAction, &QAction::triggered, this, &SkeletonGraphicsWidget::flipHorizontally);
        m_contextMenu->addAction(flipHorizontallyAction);
    }

    QAction* flipVerticallyAction = new QAction(tr("V Flip"), m_contextMenu.get());
    if (hasMultipleSelection()) {
        connect(flipVerticallyAction, &QAction::triggered, this, &SkeletonGraphicsWidget::flipVertically);
        m_contextMenu->addAction(flipVerticallyAction);
    }

    QAction* rotateClockwiseAction = new QAction(tr("Rotate 90D CW"), m_contextMenu.get());
    if (hasMultipleSelection()) {
        connect(rotateClockwiseAction, &QAction::triggered, this, &SkeletonGraphicsWidget::rotateClockwise90Degree);
        m_contextMenu->addAction(rotateClockwiseAction);
    }

    QAction* rotateCounterclockwiseAction = new QAction(tr("Rotate 90D CCW"), m_contextMenu.get());
    if (hasMultipleSelection()) {
        connect(rotateCounterclockwiseAction, &QAction::triggered, this, &SkeletonGraphicsWidget::rotateCounterclockwise90Degree);
        m_contextMenu->addAction(rotateCounterclockwiseAction);
    }

    {
        bool hasMainProfileNodes = false;
        bool hasSideProfileNodes = false;
        for (const auto& it : m_rangeSelectionSet) {
            if (it->data(0) == "node") {
                auto nodeItem = static_cast<SkeletonGraphicsNodeItem*>(it);
                if (Document::Profile::Main == nodeItem->profile())
                    hasMainProfileNodes = true;
                else
                    hasSideProfileNodes = true;
            }
        }
        if (hasSideProfileNodes && !hasMainProfileNodes) {
            QAction* rotateZAxisAction = new QAction(tr("Rotate 90D Around Z-Axis"), m_contextMenu.get());
            connect(rotateZAxisAction, &QAction::triggered, this, &SkeletonGraphicsWidget::rotateSelectedAroundZAxis90Degree);
            m_contextMenu->addAction(rotateZAxisAction);

            QAction* rotateZAxisMinusAction = new QAction(tr("Rotate -90D Around Z-Axis"), m_contextMenu.get());
            connect(rotateZAxisMinusAction, &QAction::triggered, this, &SkeletonGraphicsWidget::rotateSelectedAroundZAxisMinus90Degree);
            m_contextMenu->addAction(rotateZAxisMinusAction);
        } else if (hasMainProfileNodes && !hasSideProfileNodes) {
            QAction* rotateXAxisAction = new QAction(tr("Rotate 90D Around X-Axis"), m_contextMenu.get());
            connect(rotateXAxisAction, &QAction::triggered, this, &SkeletonGraphicsWidget::rotateSelectedAroundXAxis90Degree);
            m_contextMenu->addAction(rotateXAxisAction);

            QAction* rotateXAxisMinusAction = new QAction(tr("Rotate -90D Around X-Axis"), m_contextMenu.get());
            connect(rotateXAxisMinusAction, &QAction::triggered, this, &SkeletonGraphicsWidget::rotateSelectedAroundXAxisMinus90Degree);
            m_contextMenu->addAction(rotateXAxisMinusAction);
        }
    }

    QAction* switchXzAction = new QAction(tr("Switch XZ"), m_contextMenu.get());
    if (hasSelection()) {
        connect(switchXzAction, &QAction::triggered, this, &SkeletonGraphicsWidget::switchSelectedXZ);
        m_contextMenu->addAction(switchXzAction);
    }

    QAction* alignToLocalCenterAction = new QAction(tr("Local Center"), m_contextMenu.get());
    QAction* alignToLocalVerticalCenterAction = new QAction(tr("Local Vertical Center"), m_contextMenu.get());
    QAction* alignToLocalHorizontalCenterAction = new QAction(tr("Local Horizontal Center"), m_contextMenu.get());
    QAction* alignToGlobalCenterAction = new QAction(tr("Global Center"), m_contextMenu.get());
    QAction* alignToGlobalVerticalCenterAction = new QAction(tr("Global Vertical Center"), m_contextMenu.get());
    QAction* alignToGlobalHorizontalCenterAction = new QAction(tr("Global Horizontal Center"), m_contextMenu.get());
    if (((hasSelection() && m_document->originSettled()) || hasMultipleSelection())) {
        QMenu* subMenu = m_contextMenu->addMenu(tr("Align To"));

        if (hasMultipleSelection()) {
            connect(alignToLocalCenterAction, &QAction::triggered, this, &SkeletonGraphicsWidget::alignSelectedToLocalCenter);
            subMenu->addAction(alignToLocalCenterAction);

            connect(alignToLocalVerticalCenterAction, &QAction::triggered, this, &SkeletonGraphicsWidget::alignSelectedToLocalVerticalCenter);
            subMenu->addAction(alignToLocalVerticalCenterAction);

            connect(alignToLocalHorizontalCenterAction, &QAction::triggered, this, &SkeletonGraphicsWidget::alignSelectedToLocalHorizontalCenter);
            subMenu->addAction(alignToLocalHorizontalCenterAction);
        }

        if (hasSelection() && m_document->originSettled()) {
            connect(alignToGlobalCenterAction, &QAction::triggered, this, &SkeletonGraphicsWidget::alignSelectedToGlobalCenter);
            subMenu->addAction(alignToGlobalCenterAction);

            connect(alignToGlobalVerticalCenterAction, &QAction::triggered, this, &SkeletonGraphicsWidget::alignSelectedToGlobalVerticalCenter);
            subMenu->addAction(alignToGlobalVerticalCenterAction);

            connect(alignToGlobalHorizontalCenterAction, &QAction::triggered, this, &SkeletonGraphicsWidget::alignSelectedToGlobalHorizontalCenter);
            subMenu->addAction(alignToGlobalHorizontalCenterAction);
        }
    }

    QAction* colorizeAsBlankAction = new QAction(tr("Blank"), m_contextMenu.get());
    QAction* colorizeAsAutoColorAction = new QAction(tr("Auto Color"), m_contextMenu.get());
    if (hasNodeSelection()) {
        QMenu* subMenu = m_contextMenu->addMenu(tr("Colorize"));

        connect(colorizeAsBlankAction, &QAction::triggered, this, &SkeletonGraphicsWidget::fadeSelected);
        subMenu->addAction(colorizeAsBlankAction);

        connect(colorizeAsAutoColorAction, &QAction::triggered, this, &SkeletonGraphicsWidget::colorizeSelected);
        subMenu->addAction(colorizeAsAutoColorAction);
    }

    if (hasItems())
        m_contextMenu->addSeparator();

    QAction* selectAllAction = new QAction(tr("Select All\tCtrl+A"), m_contextMenu.get());
    if (hasItems()) {
        connect(selectAllAction, &QAction::triggered, this, &SkeletonGraphicsWidget::selectAll);
        m_contextMenu->addAction(selectAllAction);
    }

    QAction* selectPartAllAction = new QAction(tr("Select Part"), m_contextMenu.get());
    if (hasItems()) {
        connect(selectPartAllAction, &QAction::triggered, this, &SkeletonGraphicsWidget::selectPartAll);
        m_contextMenu->addAction(selectPartAllAction);
    }

    QAction* unselectAllAction = new QAction(tr("Unselect All"), m_contextMenu.get());
    if (hasSelection()) {
        connect(unselectAllAction, &QAction::triggered, this, &SkeletonGraphicsWidget::unselectAll);
        m_contextMenu->addAction(unselectAllAction);
    }

    m_contextMenu->popup(mapToGlobal(pos));
}

bool SkeletonGraphicsWidget::hasSelection()
{
    return !m_rangeSelectionSet.empty();
}

bool SkeletonGraphicsWidget::hasItems()
{
    return !nodeItemMap.empty();
}

bool SkeletonGraphicsWidget::hasMultipleSelection()
{
    return !m_rangeSelectionSet.empty() && !isSingleNodeSelected();
}

bool SkeletonGraphicsWidget::hasEdgeSelection()
{
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "edge")
            return true;
    }
    return false;
}

bool SkeletonGraphicsWidget::hasNodeSelection()
{
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "node")
            return true;
    }
    return false;
}

std::set<dust3d::Uuid> SkeletonGraphicsWidget::getSelectedEdgeIds()
{
    std::set<dust3d::Uuid> edgeIds;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "edge") {
            edgeIds.insert(((SkeletonGraphicsEdgeItem*)it)->id());
        }
    }
    return edgeIds;
}

bool SkeletonGraphicsWidget::hasTwoDisconnectedNodesSelection()
{
    std::vector<dust3d::Uuid> nodeIds;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "node") {
            nodeIds.push_back(((SkeletonGraphicsNodeItem*)it)->id());
        }
    }
    if (nodeIds.size() != 2)
        return false;
    if (m_document->findEdgeByNodes(nodeIds[0], nodeIds[1]))
        return false;
    if (!m_document->isNodeConnectable(nodeIds[0]))
        return false;
    if (!m_document->isNodeConnectable(nodeIds[1]))
        return false;
    return true;
}

void SkeletonGraphicsWidget::fadeSelected()
{
    std::set<dust3d::Uuid> partIds;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "node") {
            SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)it;
            const Document::Node* node = m_document->findNode(nodeItem->id());
            if (nullptr == node)
                continue;
            if (partIds.find(node->partId) != partIds.end())
                continue;
            partIds.insert(node->partId);
        }
    }
    if (partIds.empty())
        return;
    emit batchChangeBegin();
    for (const auto& it : partIds) {
        emit setPartColorState(it, false, Qt::white);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::colorizeSelected()
{
    if (nullptr == m_backgroundImage)
        return;
    std::map<dust3d::Uuid, std::map<QString, size_t>> sumOfColor;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "node") {
            SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)it;
            const Document::Node* node = m_document->findNode(nodeItem->id());
            if (nullptr == node)
                continue;
            const auto& position = nodeItem->origin();
            sumOfColor[node->partId][m_backgroundImage->pixelColor(position.x(), position.y()).name()]++;
        } else if (it->data(0) == "edge") {
            SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)it;
            const Document::Edge* edge = m_document->findEdge(edgeItem->id());
            if (nullptr == edge)
                continue;
            const auto position = (edgeItem->firstItem()->origin() + edgeItem->secondItem()->origin()) / 2;
            sumOfColor[edge->partId][m_backgroundImage->pixelColor(position.x(), position.y()).name()]++;
        }
    }
    if (sumOfColor.empty())
        return;
    emit batchChangeBegin();
    for (const auto& it : sumOfColor) {
        int r = 0;
        int g = 0;
        int b = 0;
        for (const auto& freq : it.second) {
            QColor color(freq.first);
            r += color.red();
            g += color.green();
            b += color.blue();
        }
        QColor color(r / it.second.size(), g / it.second.size(), b / it.second.size());
        emit setPartColorState(it.first, true, color);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::breakSelected()
{
    std::set<dust3d::Uuid> edgeIds;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "edge")
            edgeIds.insert(((SkeletonGraphicsEdgeItem*)it)->id());
    }
    if (edgeIds.empty())
        return;
    emit batchChangeBegin();
    for (const auto& it : edgeIds) {
        emit breakEdge(it);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::reduceSelected()
{
    std::set<dust3d::Uuid> nodeIds;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "node")
            nodeIds.insert(((SkeletonGraphicsNodeItem*)it)->id());
    }
    if (nodeIds.empty())
        return;
    emit batchChangeBegin();
    for (const auto& it : nodeIds) {
        emit reduceNode(it);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::reverseSelectedEdges()
{
    std::set<dust3d::Uuid> edgeIds;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "edge")
            edgeIds.insert(((SkeletonGraphicsEdgeItem*)it)->id());
    }
    if (edgeIds.empty())
        return;
    emit batchChangeBegin();
    for (const auto& it : edgeIds) {
        emit reverseEdge(it);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::connectSelected()
{
    std::vector<dust3d::Uuid> nodeIds;
    for (const auto& it : m_rangeSelectionSet) {
        if (it->data(0) == "node") {
            nodeIds.push_back(((SkeletonGraphicsNodeItem*)it)->id());
        }
    }
    if (nodeIds.size() != 2)
        return;
    if (m_document->findEdgeByNodes(nodeIds[0], nodeIds[1]))
        return;
    if (!m_document->isNodeConnectable(nodeIds[0]))
        return;
    if (!m_document->isNodeConnectable(nodeIds[1]))
        return;
    emit addEdge(nodeIds[0], nodeIds[1]);
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::alignSelectedToLocal(bool alignToVerticalCenter, bool alignToHorizontalCenter)
{
    if (!hasMultipleSelection())
        return;
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;
    if (nodeItems.size() < 2)
        return;
    emit batchChangeBegin();
    QVector2D center = centerOfNodeItemSet(nodeItems);
    for (const auto& it : nodeItems) {
        SkeletonGraphicsNodeItem* nodeItem = it;
        QPointF nodeOrigin = nodeItem->origin();
        float byX = alignToHorizontalCenter ? sceneRadiusToUnified(center.x() - nodeOrigin.x()) : 0;
        float byY = alignToVerticalCenter ? sceneRadiusToUnified(center.y() - nodeOrigin.y()) : 0;
        moveNodeInViewPlane(nodeItem->id(), byX, byY);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::alignSelectedToGlobal(bool alignToVerticalCenter, bool alignToHorizontalCenter)
{
    if (!m_document->originSettled())
        return;
    if (!hasSelection())
        return;
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;
    emit batchChangeBegin();
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node) {
            qDebug() << "Find node id failed:" << nodeItem->id();
            continue;
        }
        QPointF currUnified = scenePosToUnified(projectNodeToScene(node->getX(), node->getY(), node->getZ()));
        QPointF originUnified = scenePosToUnified(projectNodeToScene(m_document->getOriginX(), m_document->getOriginY(), m_document->getOriginZ()));
        float dx = alignToHorizontalCenter ? static_cast<float>(originUnified.x() - currUnified.x()) : 0.0f;
        float dy = alignToVerticalCenter ? static_cast<float>(originUnified.y() - currUnified.y()) : 0.0f;
        moveNodeInViewPlane(node->id, dx, dy);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::alignSelectedToGlobalVerticalCenter()
{
    alignSelectedToGlobal(true, false);
}

void SkeletonGraphicsWidget::alignSelectedToGlobalHorizontalCenter()
{
    alignSelectedToGlobal(false, true);
}

void SkeletonGraphicsWidget::alignSelectedToGlobalCenter()
{
    alignSelectedToGlobal(true, true);
}

void SkeletonGraphicsWidget::alignSelectedToLocalVerticalCenter()
{
    alignSelectedToLocal(true, false);
}

void SkeletonGraphicsWidget::alignSelectedToLocalHorizontalCenter()
{
    alignSelectedToLocal(false, true);
}

void SkeletonGraphicsWidget::alignSelectedToLocalCenter()
{
    alignSelectedToLocal(true, true);
}

void SkeletonGraphicsWidget::updateItems()
{
    for (auto nodeItemIt = nodeItemMap.begin(); nodeItemIt != nodeItemMap.end(); nodeItemIt++) {
        nodeRadiusChanged(nodeItemIt->first);
        nodeOriginChanged(nodeItemIt->first);
    }
    originChanged();
}

QColor SkeletonGraphicsWidget::viewPlaneNodeColor() const
{
    switch (m_viewPlane) {
    case ViewPlane::Side:
        return Theme::green;
    case ViewPlane::Top:
        return Theme::blue;
    case ViewPlane::Front:
    case ViewPlane::CutFace:
    default:
        return Theme::red;
    }
}

void SkeletonGraphicsWidget::setViewPlane(ViewPlane plane)
{
    if (m_viewPlane == plane)
        return;
    m_viewPlane = plane;
    QColor nodeColor = viewPlaneNodeColor();
    if (m_cursorNodeItem)
        m_cursorNodeItem->setBaseColor(nodeColor);
    for (auto& it : nodeItemMap)
        it.second.first->setBaseColor(nodeColor);
    for (auto& it : edgeItemMap)
        it.second.first->updateAppearance();
    for (const auto& partEntry : m_document->partMap)
        partVisibleStateChanged(partEntry.first);
    updateItems();
    updateTurnaround();
    updateCutFaceGuides();
    updateCutFaceMirrorPreview();
    updateModelMirrorPreview();
    scheduleFitContentInView();
}

void SkeletonGraphicsWidget::resetViewTransform()
{
    m_userTransformed = false;
    fitContentInView();
}

QPointF SkeletonGraphicsWidget::projectNodeToScene(float x, float y, float z)
{
    switch (m_viewPlane) {
    case ViewPlane::Side:
        return scenePosFromUnified(QPointF(z - 1.0f, y));
    case ViewPlane::Top:
        return scenePosFromUnified(QPointF(x, z - 1.0f));
    case ViewPlane::Front:
    case ViewPlane::CutFace:
    default:
        return scenePosFromUnified(QPointF(x, y));
    }
}

void SkeletonGraphicsWidget::moveNodeInViewPlane(dust3d::Uuid nodeId, float dxUnified, float dyUnified)
{
    switch (m_viewPlane) {
    case ViewPlane::Side:
        emit moveNodeBy(nodeId, 0.0f, dyUnified, dxUnified);
        break;
    case ViewPlane::Top:
        emit moveNodeBy(nodeId, dxUnified, 0.0f, dyUnified);
        break;
    case ViewPlane::Front:
    case ViewPlane::CutFace:
    default:
        emit moveNodeBy(nodeId, dxUnified, dyUnified, 0.0f);
        break;
    }
}

void SkeletonGraphicsWidget::setSelectionIds(const std::set<dust3d::Uuid>& nodeIds, const std::set<dust3d::Uuid>& edgeIds)
{
    const QSignalBlocker blocker(this);
    unselectAll();
    for (const auto& nodeId : nodeIds) {
        auto it = nodeItemMap.find(nodeId);
        if (it != nodeItemMap.end() && it->second.first->isVisible())
            addItemToRangeSelection(it->second.first);
    }
    for (const auto& edgeId : edgeIds) {
        auto it = edgeItemMap.find(edgeId);
        if (it != edgeItemMap.end() && it->second.first->isVisible())
            addItemToRangeSelection(it->second.first);
    }
    updateCursor();
}

void SkeletonGraphicsWidget::resizeEvent(QResizeEvent* event)
{
    QGraphicsView::resizeEvent(event);
    if (!m_userTransformed)
        fitContentInView();
}

void SkeletonGraphicsWidget::canvasResized()
{
    if (!m_userTransformed)
        fitContentInView();
}

void SkeletonGraphicsWidget::turnaroundChanged()
{
    updateTurnaround();
}

bool SkeletonGraphicsWidget::hasTurnaroundInView() const
{
    return nullptr != m_document && !m_document->turnaround.isNull()
        && (ViewPlane::Front == m_viewPlane || ViewPlane::Side == m_viewPlane)
        && !m_document->isCutFaceEditMode();
}

void SkeletonGraphicsWidget::setSnapToGrid(bool enabled)
{
    m_snapToGrid = enabled;
}

QPointF SkeletonGraphicsWidget::gridOriginUnified() const
{
    if (ViewPlane::CutFace == m_viewPlane || nullptr == m_document)
        return QPointF(0.5, 0.5);
    float originX = m_document->originSettled() ? m_document->getOriginX(false) : 0.5f;
    float originY = m_document->originSettled() ? m_document->getOriginY(false) : 0.5f;
    float originZ = m_document->originSettled() ? m_document->getOriginZ(false) : 1.5f;
    if (ViewPlane::Side == m_viewPlane)
        return QPointF(originZ - 1.0f, originY);
    if (ViewPlane::Top == m_viewPlane)
        return QPointF(originX, originZ - 1.0f);
    return QPointF(originX, originY);
}

QPointF SkeletonGraphicsWidget::snapUnifiedToGrid(const QPointF& unifiedPos) const
{
    QPointF origin = gridOriginUnified();
    double snappedX = origin.x() + std::round((unifiedPos.x() - origin.x()) / kGridSnapStepUnified) * kGridSnapStepUnified;
    double snappedY = origin.y() + std::round((unifiedPos.y() - origin.y()) / kGridSnapStepUnified) * kGridSnapStepUnified;
    return QPointF(snappedX, snappedY);
}

bool SkeletonGraphicsWidget::isEffectiveSnapToGrid() const
{
    bool ctrlHeld = QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier);
    return m_snapToGrid != ctrlHeld;
}

void SkeletonGraphicsWidget::drawBackground(QPainter* painter, const QRectF& rect)
{
    painter->fillRect(rect, backgroundBrush());

    if (!m_canvasAreaVisible || isCutFaceEmptyState() || m_canvasSize.height() <= 0)
        return;

    QPointF originScene = scenePosFromUnified(gridOriginUnified());

    double minorStep = 0.05 * m_canvasSize.height();
    double majorStep = 0.10 * m_canvasSize.height();
    double viewScale = std::max(1e-6, std::abs(transform().m11()));
    int guard = 0;
    while (majorStep * viewScale < 24.0 && guard < 12) {
        minorStep *= 2.0;
        majorStep *= 2.0;
        ++guard;
    }

    auto drawGridPass = [&](double step, const QPen& pen) {
        if (step <= 0.0)
            return;
        painter->setPen(pen);
        double startX = originScene.x() + std::floor((rect.left() - originScene.x()) / step) * step;
        for (double x = startX; x <= rect.right(); x += step)
            painter->drawLine(QPointF(x, rect.top()), QPointF(x, rect.bottom()));
        double startY = originScene.y() + std::floor((rect.top() - originScene.y()) / step) * step;
        for (double y = startY; y <= rect.bottom(); y += step)
            painter->drawLine(QPointF(rect.left(), y), QPointF(rect.right(), y));
    };

    if (minorStep * viewScale >= 10.0) {
        QPen minorPen(QColor(255, 255, 255, 16), 1.0);
        minorPen.setCosmetic(true);
        drawGridPass(minorStep, minorPen);
    }

    QPen majorPen(QColor(255, 255, 255, 36), 1.0);
    majorPen.setCosmetic(true);
    drawGridPass(majorStep, majorPen);

    // Primary axes through the grid origin (Blender-style subtle axis colors)
    QColor hAxisColor(215, 95, 95, 115); // X axis (red)
    QColor vAxisColor(100, 190, 100, 115); // Y axis (green)
    if (ViewPlane::Side == m_viewPlane) {
        hAxisColor = QColor(95, 150, 225, 115); // Z axis (blue)
        vAxisColor = QColor(100, 190, 100, 115); // Y axis (green)
    } else if (ViewPlane::Top == m_viewPlane) {
        hAxisColor = QColor(215, 95, 95, 115); // X axis (red)
        vAxisColor = QColor(95, 150, 225, 115); // Z axis (blue)
    } else if (ViewPlane::CutFace == m_viewPlane) {
        hAxisColor = QColor(160, 160, 160, 100);
        vAxisColor = QColor(160, 160, 160, 100);
    }

    if (originScene.y() >= rect.top() && originScene.y() <= rect.bottom()) {
        QPen hAxisPen(hAxisColor, 1.0);
        hAxisPen.setCosmetic(true);
        painter->setPen(hAxisPen);
        painter->drawLine(QPointF(rect.left(), originScene.y()), QPointF(rect.right(), originScene.y()));
    }
    if (originScene.x() >= rect.left() && originScene.x() <= rect.right()) {
        QPen vAxisPen(vAxisColor, 1.0);
        vAxisPen.setCosmetic(true);
        painter->setPen(vAxisPen);
        painter->drawLine(QPointF(originScene.x(), rect.top()), QPointF(originScene.x(), rect.bottom()));
    }
}

void SkeletonGraphicsWidget::setCanvasAreaVisible(bool visible)
{
    m_canvasAreaVisible = visible;
    bool showTurnaround = m_canvasAreaVisible && hasTurnaroundInView();
    if (nullptr != m_canvasItem)
        m_canvasItem->setVisible(showTurnaround);
    if (nullptr != m_backgroundItem)
        m_backgroundItem->setVisible(showTurnaround);
    // (the start screen's card is drawn in the dark background colour: it lies on the same)
    setBackgroundBrush(QBrush(m_canvasAreaVisible ? kViewportBackgroundColor : Theme::darkBackground, Qt::SolidPattern));
    updateCutFaceGuides();
    if (viewport())
        viewport()->update();
}

void SkeletonGraphicsWidget::scheduleFitContentInView()
{
    if (m_fitScheduled)
        return;
    m_fitScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        m_fitScheduled = false;
        if (!m_userTransformed)
            fitContentInView();
    });
}

void SkeletonGraphicsWidget::fitContentInView()
{
    // Everything in the document stays in sight: its own area, and every node, wherever it is.
    // A node keeps its coordinates; the view is drawn back until it shows them all.
    if (m_canvasSize.isEmpty())
        return;
    double side = m_canvasSize.height();
    QRectF canvas(QPointF(0.0, 0.0), QSizeF(side, side));
    if (ViewPlane::CutFace == m_viewPlane) {
        if (isCutFaceEmptyState()) {
            double margin = 0.04 * side;
            QRectF content = canvas.adjusted(-margin, -margin, margin, margin);
            fitInView(content, Qt::KeepAspectRatio);
            return;
        }
        QRectF content = canvas;
        dust3d::Uuid activePartId = m_document->editingCutFacePartId();
        bool mirrored = isActiveCutFaceMirrored();
        float axisX = cutFaceSymmetryAxisX();
        for (const auto& it : nodeItemMap) {
            const Document::Node* node = m_document->findNode(it.first);
            if (nullptr == node || node->partId != activePartId)
                continue;
            float radius = sceneRadiusFromUnified(node->radius);
            float x = node->getX();
            float y = node->getY();
            QPointF centre = scenePosFromUnified(QPointF(x, y));
            content = content.united(QRectF(centre.x() - radius, centre.y() - radius, radius * 2.0, radius * 2.0));
            if (mirrored) {
                QPointF mirrorCentre = scenePosFromUnified(QPointF(2.0f * axisX - x, y));
                content = content.united(QRectF(mirrorCentre.x() - radius, mirrorCentre.y() - radius, radius * 2.0, radius * 2.0));
            }
        }
        double margin = 0.04 * side;
        content.adjust(-margin, -margin, margin, margin);
        fitInView(content, Qt::KeepAspectRatio);
        return;
    }
    QRectF content = canvas;
    for (const auto& it : nodeItemMap) {
        const Document::Node* node = m_document->findNode(it.first);
        if (nullptr == node)
            continue;
        const Document::Part* part = m_document->findPart(node->partId);
        if (!isPartVisibleInCurrentMode(part))
            continue;
        float radius = sceneRadiusFromUnified(node->radius);
        QPointF centre = projectNodeToScene(node->getX(), node->getY(), node->getZ());
        content = content.united(QRectF(centre.x() - radius, centre.y() - radius, radius * 2.0, radius * 2.0));
        if (part->xMirrored && dust3d::PartTarget::CutFace != part->target
            && (ViewPlane::Front == m_viewPlane || ViewPlane::Top == m_viewPlane)) {
            float axisX = modelSymmetryAxisX();
            QPointF mirrorCentre = projectNodeToScene(2.0f * axisX - node->getX(), node->getY(), node->getZ());
            content = content.united(QRectF(mirrorCentre.x() - radius, mirrorCentre.y() - radius, radius * 2.0, radius * 2.0));
        }
    }
    double margin = 0.02 * side;
    content.adjust(-margin, -margin, margin, margin);
    fitInView(content, Qt::KeepAspectRatio);
}

void SkeletonGraphicsWidget::updateTurnaround()
{
    const QImage* turnaroundImage = &m_document->turnaround;
    if (turnaroundImage->isNull() || ViewPlane::Top == m_viewPlane || ViewPlane::CutFace == m_viewPlane) {
        delete m_backgroundImage;
        m_backgroundImage = nullptr;
        if (m_canvasItem)
            m_canvasItem->hide();
        if (m_backgroundItem) {
            m_backgroundItem->setPixmap(QPixmap());
            m_backgroundItem->hide();
        }
        updateCutFaceGuides();
        updateCutFaceMirrorPreview();
        updateModelMirrorPreview();
        if (!m_userTransformed)
            scheduleFitContentInView();
        return;
    }

    QImage croppedImage;
    if (ViewPlane::Front == m_viewPlane && turnaroundImage->width() >= 2) {
        croppedImage = turnaroundImage->copy(0, 0, turnaroundImage->width() / 2, turnaroundImage->height());
        turnaroundImage = &croppedImage;
    } else if (ViewPlane::Side == m_viewPlane && turnaroundImage->width() >= 2) {
        int halfW = turnaroundImage->width() / 2;
        croppedImage = turnaroundImage->copy(halfW, 0, turnaroundImage->width() - halfW, turnaroundImage->height());
        turnaroundImage = &croppedImage;
    }

    m_turnaroundChanged = true;
    if (m_turnaroundLoader)
        return;

    m_turnaroundChanged = false;

    QThread* thread = new QThread;
    m_backgroundTasks.add(thread);
    m_turnaroundLoader = new TurnaroundLoader(*turnaroundImage, QSize(static_cast<int>(kCanonicalCanvasSize), static_cast<int>(kCanonicalCanvasSize)));
    m_turnaroundLoader->moveToThread(thread);
    connect(thread, SIGNAL(started()), m_turnaroundLoader, SLOT(process()));
    connect(thread, &QThread::finished, this, &SkeletonGraphicsWidget::turnaroundImageReady);
    connect(m_turnaroundLoader, &TurnaroundLoader::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, SIGNAL(finished()), thread, SLOT(deleteLater()));
    thread->start();
}

void SkeletonGraphicsWidget::turnaroundImageReady()
{
    delete m_backgroundImage;
    m_backgroundImage = m_turnaroundLoader->takeResultImage();
    if (m_backgroundImage && m_backgroundImage->width() > 0 && m_backgroundImage->height() > 0) {
        m_canvasSize = QSizeF(kCanonicalCanvasSize, kCanonicalCanvasSize);
        m_canvasItem->setRect(QRectF(0.0, 0.0, kCanonicalCanvasSize, kCanonicalCanvasSize));
        double maxDim = std::max(m_backgroundImage->width(), m_backgroundImage->height());
        double s = kCanonicalCanvasSize / maxDim;
        m_backgroundItem->setPixmap(QPixmap::fromImage(*m_backgroundImage));
        m_backgroundItem->setScale(s);
        m_backgroundItem->setPos((kCanonicalCanvasSize - m_backgroundImage->width() * s) * 0.5,
            (kCanonicalCanvasSize - m_backgroundImage->height() * s) * 0.5);
        bool showTurnaround = m_canvasAreaVisible && hasTurnaroundInView();
        m_canvasItem->setVisible(showTurnaround);
        m_backgroundItem->setVisible(showTurnaround);
        updateItems();
        updateCutFaceGuides();
        updateCutFaceMirrorPreview();
        updateModelMirrorPreview();
        if (!m_userTransformed)
            fitContentInView();
    } else {
        qDebug() << "Fit turnaround failed";
    }
    delete m_turnaroundLoader;
    m_turnaroundLoader = nullptr;

    emit loadedTurnaroundImageChanged();

    if (m_turnaroundChanged) {
        updateTurnaround();
    }
}

const QImage* SkeletonGraphicsWidget::loadedTurnaroundImage() const
{
    return m_backgroundImage;
}

void SkeletonGraphicsWidget::updateCursor()
{
    if (Document::EditMode::Add != m_document->editMode) {
        m_cursorEdgeItem->hide();
        m_cursorNodeItem->hide();
    }

    // Set cursor here if needed
    switch (m_document->editMode) {
    case Document::EditMode::Pick:
        setCursor(Qt::CrossCursor);
        break;
    default:
        setCursor(Qt::ArrowCursor);
    }

    emit cursorChanged();
}

void SkeletonGraphicsWidget::editModeChanged()
{
    updateCursor();
    if (Document::EditMode::Add == m_document->editMode) {
        SkeletonGraphicsNodeItem* choosenNodeItem = nullptr;
        if (!m_rangeSelectionSet.empty()) {
            std::set<SkeletonGraphicsNodeItem*> nodeItems;
            readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
            if (nodeItems.size() == 1) {
                choosenNodeItem = *nodeItems.begin();
                if (!m_document->isNodeConnectable(choosenNodeItem->id()))
                    choosenNodeItem = nullptr;
            }
        }
        m_addFromNodeItem = choosenNodeItem;
    }
}

void SkeletonGraphicsWidget::mouseMoveEvent(QMouseEvent* event)
{
    QGraphicsView::mouseMoveEvent(event);
    mouseMove(event);
}

bool SkeletonGraphicsWidget::rotated()
{
    return m_rotated;
}

bool SkeletonGraphicsWidget::inputWheelEventFromOtherWidget(QWheelEvent* event)
{
    return wheel(event);
}

void SkeletonGraphicsWidget::wheelEvent(QWheelEvent* event)
{
    if (!QGuiApplication::queryKeyboardModifiers().testFlag(Qt::AltModifier) && wheel(event)) {
        event->accept();
        return;
    }
    int deltaY = event->angleDelta().y();
    if (deltaY != 0) {
        double factor = deltaY > 0 ? 1.15 : (1.0 / 1.15);
        double currentScale = transform().m11();
        double nextScale = currentScale * factor;
        if (nextScale >= 0.1 && nextScale <= 20.0) {
            scale(factor, factor);
            m_userTransformed = true;
        }
        event->accept();
    }
}

void SkeletonGraphicsWidget::mouseReleaseEvent(QMouseEvent* event)
{
    QGraphicsView::mouseReleaseEvent(event);
    mouseRelease(event);
}

void SkeletonGraphicsWidget::mousePressEvent(QMouseEvent* event)
{
    emit viewportActivated(this);

    QGraphicsView::mousePressEvent(event);
    m_mouseEventFromSelf = true;
    if (mousePress(event)) {
        m_mouseEventFromSelf = false;
        return;
    }
    m_mouseEventFromSelf = false;
}

void SkeletonGraphicsWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    QGraphicsView::mouseDoubleClickEvent(event);
    mouseDoubleClick(event);
}

void SkeletonGraphicsWidget::keyPressEvent(QKeyEvent* event)
{
    if (keyPress(event))
        return;
    QGraphicsView::keyPressEvent(event);
}

void SkeletonGraphicsWidget::keyReleaseEvent(QKeyEvent* event)
{
    if (keyRelease(event))
        return;
    QGraphicsView::keyReleaseEvent(event);
}

bool SkeletonGraphicsWidget::mouseMove(QMouseEvent* event)
{
    if (nullptr != m_rotatingNodeItem) {
        QPointF scenePos = mouseEventScenePos(event);
        QPointF delta = scenePos - m_rotatingNodeItem->origin();
        if (delta.x() * delta.x() + delta.y() * delta.y() > 4.0) {
            double angle = std::atan2(delta.y(), delta.x()) + M_PI * 0.5;
            while (angle > M_PI)
                angle -= 2.0 * M_PI;
            while (angle < -M_PI)
                angle += 2.0 * M_PI;
            double degrees = angle * 180.0 / M_PI;
            if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ShiftModifier))
                degrees = std::round(degrees / 15.0) * 15.0;
            degrees = std::clamp(degrees, -180.0, 180.0);
            float normalizedRot = static_cast<float>(degrees / 180.0);
            emit setNodeCutRotation(m_rotatingNodeItem->id(), normalizedRot);
            if (scene())
                scene()->update(m_rotatingNodeItem->sceneBoundingRect().adjusted(-40, -40, 40, 40));
            m_rotationDragMoved = true;
        }
        return true;
    }

    if (m_dragStarted) {
        QPoint currentGlobalPos = event->globalPos();
        if (verticalScrollBar())
            verticalScrollBar()->setValue(verticalScrollBar()->value() + m_lastGlobalPos.y() - currentGlobalPos.y());
        if (horizontalScrollBar())
            horizontalScrollBar()->setValue(horizontalScrollBar()->value() + m_lastGlobalPos.x() - currentGlobalPos.x());
        m_lastGlobalPos = currentGlobalPos;
        return true;
    }

    if (Document::EditMode::Select == m_document->editMode) {
        if (m_rangeSelectionStarted) {
            QPointF mouseScenePos = mouseEventScenePos(event);
            m_selectionItem->addPoint(mouseScenePos);
            if (!m_selectionItem->isVisible())
                m_selectionItem->setVisible(true);
            checkRangeSelection();
            return true;
        }
    }

    if (Document::EditMode::Select == m_document->editMode || Document::EditMode::Add == m_document->editMode || Document::EditMode::Pick == m_document->editMode) {

        //
        // > For overlapping nodes, you can make it a bit better by selecting the node center nearest the mouse, rather than simply checking against the wider circle.
        // > https://www.reddit.com/user/hdu
        //

        SkeletonGraphicsNodeItem* newHoverNodeItem = nullptr;
        SkeletonGraphicsEdgeItem* newHoverEdgeItem = nullptr;
        SkeletonGraphicsOriginItem* newHoverOriginItem = nullptr;
        QPointF scenePos = mouseEventScenePos(event);
        QList<QGraphicsItem*> items = scene()->items(scenePos);
        std::vector<std::pair<QGraphicsItem*, float>> itemDistance2MapWithMouse;
        for (auto it = items.begin(); it != items.end(); it++) {
            QGraphicsItem* item = *it;
            if (item->data(0) == "node") {
                SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)item;
                if (!nodeItem->isVisible() || nodeItem->deactivated())
                    continue;
                QPointF origin = nodeItem->origin();
                float distance2 = pow(origin.x() - scenePos.x(), 2) + pow(origin.y() - scenePos.y(), 2);
                itemDistance2MapWithMouse.push_back(std::make_pair(item, distance2));
            } else if (item->data(0) == "edge") {
                SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)item;
                if (!edgeItem->isVisible() || edgeItem->deactivated())
                    continue;
                if (edgeItem->firstItem() && edgeItem->secondItem()) {
                    QPointF firstOrigin = edgeItem->firstItem()->origin();
                    QPointF secondOrigin = edgeItem->secondItem()->origin();
                    QPointF origin = (firstOrigin + secondOrigin) / 2;
                    float distance2 = pow(origin.x() - scenePos.x(), 2) + pow(origin.y() - scenePos.y(), 2);
                    itemDistance2MapWithMouse.push_back(std::make_pair(item, distance2));
                }
            } else if (item->data(0) == "origin") {
                newHoverOriginItem = (SkeletonGraphicsOriginItem*)item;
            }
        }
        if (!itemDistance2MapWithMouse.empty()) {
            std::sort(itemDistance2MapWithMouse.begin(), itemDistance2MapWithMouse.end(),
                [](const std::pair<QGraphicsItem*, float>& a, const std::pair<QGraphicsItem*, float>& b) {
                    return a.second < b.second;
                });
            QGraphicsItem* pickedNearestItem = itemDistance2MapWithMouse[0].first;
            if (pickedNearestItem->data(0) == "node") {
                newHoverNodeItem = (SkeletonGraphicsNodeItem*)pickedNearestItem;
            } else if (pickedNearestItem->data(0) == "edge") {
                newHoverEdgeItem = (SkeletonGraphicsEdgeItem*)pickedNearestItem;
            }
        }
        if (newHoverNodeItem) {
            newHoverEdgeItem = nullptr;
        }
        if (newHoverOriginItem != m_hoveredOriginItem) {
            if (nullptr != m_hoveredOriginItem) {
                m_hoveredOriginItem->setHovered(false);
            }
            m_hoveredOriginItem = newHoverOriginItem;
            if (nullptr != m_hoveredOriginItem) {
                m_hoveredOriginItem->setHovered(true);
            }
        }
        dust3d::Uuid hoveredPartId;
        if (newHoverNodeItem != m_hoveredNodeItem) {
            if (nullptr != m_hoveredNodeItem) {
                setItemHoveredOnAllProfiles(m_hoveredNodeItem, false);
            }
            m_hoveredNodeItem = newHoverNodeItem;
            if (nullptr != m_hoveredNodeItem) {
                hoveredPartId = querySkeletonItemPartId(m_hoveredNodeItem);
                setItemHoveredOnAllProfiles(m_hoveredNodeItem, true);
            }
        }
        if (newHoverEdgeItem != m_hoveredEdgeItem) {
            if (nullptr != m_hoveredEdgeItem) {
                setItemHoveredOnAllProfiles(m_hoveredEdgeItem, false);
            }
            m_hoveredEdgeItem = newHoverEdgeItem;
            if (nullptr != m_hoveredEdgeItem) {
                hoveredPartId = querySkeletonItemPartId(m_hoveredEdgeItem);
                setItemHoveredOnAllProfiles(m_hoveredEdgeItem, true);
            }
        }
        if (m_hoveredNodeItem) {
            hoveredPartId = querySkeletonItemPartId(m_hoveredNodeItem);
        } else if (m_hoveredEdgeItem) {
            hoveredPartId = querySkeletonItemPartId(m_hoveredEdgeItem);
        }
        hoverPart(hoveredPartId);
    }

    if (Document::EditMode::Add == m_document->editMode) {
        if (isCutFaceEmptyState()) {
            m_cursorNodeItem->hide();
            m_cursorEdgeItem->hide();
            return true;
        }
        QPointF mouseScenePos = mouseEventScenePos(event);
        if (isEffectiveSnapToGrid())
            mouseScenePos = scenePosFromUnified(snapUnifiedToGrid(scenePosToUnified(mouseScenePos)));
        m_cursorNodeItem->setOrigin(mouseScenePos);
        if (m_addFromNodeItem) {
            m_cursorEdgeItem->setEndpoints(m_addFromNodeItem, m_cursorNodeItem);
            if (!m_cursorNodeItem->isVisible())
                m_cursorNodeItem->setRadius(m_addFromNodeItem->radius());
            if (!m_cursorEdgeItem->isVisible()) {
                m_cursorEdgeItem->show();
            }
        }
        if (!m_cursorNodeItem->isVisible()) {
            m_cursorNodeItem->show();
        }
        return true;
    }

    if (Document::EditMode::Select == m_document->editMode) {
        if (m_moveStarted) {
            if (m_checkedOriginItem) {
                QPointF mouseScenePos = mouseEventScenePos(event);
                float byX = mouseScenePos.x() - m_lastScenePos.x();
                float byY = mouseScenePos.y() - m_lastScenePos.y();
                moveCheckedOrigin(byX, byY);
                m_lastScenePos = mouseScenePos;
                m_moveHappened = true;
                return true;
            } else if (!m_rangeSelectionSet.empty()) {
                QPointF mouseScenePos = mouseEventScenePos(event);
                float byX = mouseScenePos.x() - m_lastScenePos.x();
                float byY = mouseScenePos.y() - m_lastScenePos.y();
                if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ShiftModifier)) {
                    std::set<SkeletonGraphicsNodeItem*> nodeItems;
                    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
                    bool ikMoved = false;
                    if (nodeItems.size() == 1) {
                        auto& nodeItem = *nodeItems.begin();
                        const Document::Node* node = m_document->findNode(nodeItem->id());
                        if (node && node->edgeIds.size() == 1) {
                            const auto origin = nodeItem->origin();
                            float dx = sceneRadiusToUnified(mouseScenePos.x() - origin.x());
                            float dy = sceneRadiusToUnified(mouseScenePos.y() - origin.y());
                            QVector3D target = QVector3D(node->getX(), node->getY(), node->getZ());
                            if (ViewPlane::Side == m_viewPlane) {
                                target.setZ(target.z() + dx);
                                target.setY(target.y() + dy);
                            } else if (ViewPlane::Top == m_viewPlane) {
                                target.setX(target.x() + dx);
                                target.setZ(target.z() + dy);
                            } else {
                                target.setX(target.x() + dx);
                                target.setY(target.y() + dy);
                            }
                            emit ikMove(nodeItem->id(), target);
                            ikMoved = true;
                        }
                    }
                    if (!ikMoved)
                        rotateSelected(byX);
                } else {
                    if (isEffectiveSnapToGrid()) {
                        std::set<SkeletonGraphicsNodeItem*> nodeItems;
                        readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
                        if (1 == nodeItems.size()) {
                            SkeletonGraphicsNodeItem* nodeItem = *nodeItems.begin();
                            QPointF currUnified = scenePosToUnified(nodeItem->origin());
                            QPointF snappedUnified = snapUnifiedToGrid(scenePosToUnified(mouseScenePos));
                            byX = sceneRadiusFromUnified(snappedUnified.x() - currUnified.x());
                            byY = sceneRadiusFromUnified(snappedUnified.y() - currUnified.y());
                            m_dragSnapAccumulatedDelta = QPointF(0.0, 0.0);
                            moveSelected(byX, byY);
                        } else {
                            m_dragSnapAccumulatedDelta += QPointF(sceneRadiusToUnified(byX), sceneRadiusToUnified(byY));
                            double stepX = std::trunc(m_dragSnapAccumulatedDelta.x() / kGridSnapStepUnified) * kGridSnapStepUnified;
                            double stepY = std::trunc(m_dragSnapAccumulatedDelta.y() / kGridSnapStepUnified) * kGridSnapStepUnified;
                            m_dragSnapAccumulatedDelta -= QPointF(stepX, stepY);
                            if (std::fabs(stepX) > 1e-6 || std::fabs(stepY) > 1e-6)
                                moveSelected(sceneRadiusFromUnified(stepX), sceneRadiusFromUnified(stepY));
                        }
                    } else {
                        m_dragSnapAccumulatedDelta = QPointF(0.0, 0.0);
                        moveSelected(byX, byY);
                    }
                }
                m_lastScenePos = mouseScenePos;
                m_moveHappened = true;
                return true;
            }
        }
    }

    return false;
}

void SkeletonGraphicsWidget::rotateSelected(int degree)
{
    if (m_rangeSelectionSet.empty())
        return;

    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);

    QVector2D center;

    if (1 == nodeItems.size() && m_document->originSettled()) {
        // Rotate all children nodes around this node
        // 1. Pick who is the parent from neighbors
        // 2. Rotate all the remaining neighbor nodes and their children exlucde the picked parent
        QVector3D worldOrigin = QVector3D(m_document->getOriginX(m_rotated), m_document->getOriginY(m_rotated), m_document->getOriginZ(m_rotated));
        SkeletonGraphicsNodeItem* centerNodeItem = *nodeItems.begin();
        const auto& centerNode = m_document->findNode(centerNodeItem->id());
        if (nullptr == centerNode) {
            qDebug() << "findNode:" << centerNodeItem->id() << " failed while rotate";
            return;
        }
        std::vector<std::pair<dust3d::Uuid, float>> directNeighborDists;
        for (const auto& neighborId : centerNode->edgeIds) {
            const auto& neighborEdge = m_document->findEdge(neighborId);
            if (nullptr == neighborEdge) {
                qDebug() << "findEdge:" << neighborId << " failed while rotate";
                continue;
            }
            const auto& neighborNodeId = neighborEdge->neighborOf(centerNodeItem->id());
            const auto& neighborNode = m_document->findNode(neighborNodeId);
            if (nullptr == centerNode) {
                qDebug() << "findNode:" << neighborNodeId << " failed while rotate";
                continue;
            }
            QVector3D nodeOrigin(neighborNode->getX(m_rotated), neighborNode->getY(m_rotated), neighborNode->getZ(m_rotated));
            directNeighborDists.push_back(std::make_pair(neighborNodeId, (nodeOrigin - worldOrigin).lengthSquared()));
        }
        std::sort(directNeighborDists.begin(), directNeighborDists.end(), [](const std::pair<dust3d::Uuid, float>& a, const std::pair<dust3d::Uuid, float>& b) {
            return a.second < b.second;
        });
        int skippedNum = 1;
        if (directNeighborDists.size() == 1) {
            skippedNum = 0;
        }
        std::set<dust3d::Uuid> neighborIds;
        // Adding self to force the neighbor finding not reverse
        neighborIds.insert(centerNodeItem->id());
        for (int i = skippedNum; i < (int)directNeighborDists.size(); i++) {
            neighborIds.insert(directNeighborDists[i].first);
            m_document->findAllNeighbors(directNeighborDists[i].first, neighborIds);
        }
        center = QVector2D(centerNodeItem->origin().x(), centerNodeItem->origin().y());
        nodeItems.clear();
        for (const auto& neighborId : neighborIds) {
            const auto& findItemResult = nodeItemMap.find(neighborId);
            if (findItemResult == nodeItemMap.end()) {
                qDebug() << "find node item:" << neighborId << "failed";
                continue;
            }
            nodeItems.insert(findItemResult->second.first);
        }
    } else {
        center = centerOfNodeItemSet(nodeItems);
    }

    rotateItems(nodeItems, degree, center);
}

void SkeletonGraphicsWidget::rotateItems(const std::set<SkeletonGraphicsNodeItem*>& nodeItems, int degree, QVector2D center)
{
    emit disableAllPositionRelatedLocks();
    QVector3D centerPoint(center.x(), center.y(), 0);
    for (const auto& it : nodeItems) {
        SkeletonGraphicsNodeItem* nodeItem = it;
        QMatrix4x4 mat;
        QPointF nodeOrigin = nodeItem->origin();
        QVector3D nodeOriginPoint(nodeOrigin.x(), nodeOrigin.y(), 0);
        QVector3D p = nodeOriginPoint - centerPoint;
        mat.rotate(degree, 0, 0, 1);
        p = mat * p;
        QVector3D finalPoint = p + centerPoint;
        float byX = sceneRadiusToUnified(finalPoint.x() - nodeOrigin.x());
        float byY = sceneRadiusToUnified(finalPoint.y() - nodeOrigin.y());
        moveNodeInViewPlane(nodeItem->id(), byX, byY);
    }
    emit enableAllPositionRelatedLocks();
}

void SkeletonGraphicsWidget::rotateAllSideProfile(int degree)
{
    std::set<SkeletonGraphicsNodeItem*> items;
    for (const auto& item : nodeItemMap) {
        items.insert(item.second.first);
    }
    QVector2D center(scenePosFromUnified(QPointF(m_document->getOriginZ(), m_document->getOriginY())));
    rotateItems(items, degree, center);
}

void SkeletonGraphicsWidget::moveCheckedOrigin(float byX, float byY)
{
    if (!m_checkedOriginItem)
        return;
    byX = sceneRadiusToUnified(byX);
    byY = sceneRadiusToUnified(byY);
    switch (m_viewPlane) {
    case ViewPlane::Side:
        emit moveOriginBy(0.0f, byY, byX);
        break;
    case ViewPlane::Top:
        emit moveOriginBy(byX, 0.0f, byY);
        break;
    case ViewPlane::Front:
    case ViewPlane::CutFace:
    default:
        emit moveOriginBy(byX, byY, 0.0f);
        break;
    }
}

void SkeletonGraphicsWidget::moveSelected(float byX, float byY)
{
    if (m_rangeSelectionSet.empty())
        return;

    m_ikMoveEndEffectorId = dust3d::Uuid();

    byX = sceneRadiusToUnified(byX);
    byY = sceneRadiusToUnified(byY);
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);

    for (const auto& it : nodeItems) {
        moveNodeInViewPlane(it->id(), byX, byY);
    }
}

void SkeletonGraphicsWidget::switchSelectedXZ()
{
    if (m_rangeSelectionSet.empty())
        return;

    std::set<dust3d::Uuid> nodeIdSet;
    readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIdSet);
    if (nodeIdSet.empty())
        return;

    emit batchChangeBegin();
    for (const auto nodeId : nodeIdSet) {
        emit switchNodeXZ(nodeId);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::zoomSelected(float delta)
{
    if (m_rangeSelectionSet.empty())
        return;

    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);

    float unifiedDelta = sceneRadiusToUnified(delta);
    for (const auto& it : nodeItems) {
        SkeletonGraphicsNodeItem* nodeItem = it;
        emit scaleNodeByAddRadius(nodeItem->id(), unifiedDelta);
    }
}

void SkeletonGraphicsWidget::getOtherProfileNodeItems(const std::set<SkeletonGraphicsNodeItem*>& nodeItemSet,
    std::set<SkeletonGraphicsNodeItem*>* otherProfileNodeItemSet)
{
    for (const auto& nodeItem : nodeItemSet) {
        auto findNodeItem = nodeItemMap.find(nodeItem->id());
        if (findNodeItem == nodeItemMap.end())
            continue;
        if (nodeItem == findNodeItem->second.first)
            otherProfileNodeItemSet->insert(findNodeItem->second.second);
        else
            otherProfileNodeItemSet->insert(findNodeItem->second.first);
    }
}

void SkeletonGraphicsWidget::scaleSelected(float delta)
{
    if (m_rangeSelectionSet.empty())
        return;

    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);

    std::set<SkeletonGraphicsNodeItem*> otherProfileNodeItems;
    getOtherProfileNodeItems(nodeItems, &otherProfileNodeItems);

    QVector2D center = centerOfNodeItemSet(nodeItems);
    QVector2D otherCenter = centerOfNodeItemSet(otherProfileNodeItems);
    std::map<dust3d::Uuid, std::tuple<float, float, float>> moveByMap;
    float scale = sceneRadiusToUnified(delta);
    for (const auto& nodeItem : nodeItems) {
        QVector2D origin = QVector2D(nodeItem->origin());
        QVector2D ray = (center - origin) * scale;
        float byX = -sceneRadiusToUnified(ray.x());
        float byY = -sceneRadiusToUnified(ray.y());
        if (Document::Profile::Main == nodeItem->profile()) {
            moveByMap[nodeItem->id()] = std::make_tuple(byX, byY, 0.0);
        } else {
            moveByMap[nodeItem->id()] = std::make_tuple(0.0, byY, byX);
        }
    }
    for (const auto& nodeItem : otherProfileNodeItems) {
        QVector2D origin = QVector2D(nodeItem->origin());
        QVector2D ray = (otherCenter - origin) * scale;
        float byX = -sceneRadiusToUnified(ray.x());
        if (Document::Profile::Main == nodeItem->profile()) {
            std::get<0>(moveByMap[nodeItem->id()]) = byX;
        } else {
            std::get<2>(moveByMap[nodeItem->id()]) = byX;
        }
    }
    for (const auto& it : moveByMap) {
        if (m_rotated)
            emit moveNodeBy(it.first, std::get<1>(it.second), std::get<0>(it.second), std::get<2>(it.second));
        else
            emit moveNodeBy(it.first, std::get<0>(it.second), std::get<1>(it.second), std::get<2>(it.second));
    }
}

bool SkeletonGraphicsWidget::wheel(QWheelEvent* event)
{
    float delta = 0;
    if (event->angleDelta().y() > 0)
        delta = 1;
    else
        delta = -1;
    if (Document::EditMode::Add == m_document->editMode) {
        if (m_cursorNodeItem->isVisible()) {
            m_cursorNodeItem->setRadius(m_cursorNodeItem->radius() + delta);
            return true;
        }
    } else if (Document::EditMode::Select == m_document->editMode) {
        if (!m_rangeSelectionSet.empty()) {
            if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ShiftModifier) && hasNodeSelection()) {
                std::set<dust3d::Uuid> nodeIdSet;
                readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIdSet);
                if (!nodeIdSet.empty()) {
                    float step = (event->angleDelta().y() > 0 ? 5.0f : -5.0f) / 180.0f;
                    emit batchChangeBegin();
                    for (const auto& nodeId : nodeIdSet) {
                        const Document::Node* node = m_document->findNode(nodeId);
                        if (nullptr == node)
                            continue;
                        float nextRotation = std::clamp(node->cutRotation + step, -1.0f, 1.0f);
                        emit setNodeCutRotation(nodeId, nextRotation);
                    }
                    emit batchChangeEnd();
                    emit groupOperationAdded();
                    return true;
                }
            }
            if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier)) {
                scaleSelected(delta);
            } else {
                zoomSelected(delta);
            }
            emit groupOperationAdded();
            return true;
        } else if (m_hoveredNodeItem) {
            if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ShiftModifier)) {
                const Document::Node* node = m_document->findNode(m_hoveredNodeItem->id());
                if (nullptr != node) {
                    float step = (event->angleDelta().y() > 0 ? 5.0f : -5.0f) / 180.0f;
                    float nextRotation = std::clamp(node->cutRotation + step, -1.0f, 1.0f);
                    emit batchChangeBegin();
                    emit setNodeCutRotation(m_hoveredNodeItem->id(), nextRotation);
                    emit batchChangeEnd();
                    emit groupOperationAdded();
                    return true;
                }
            }
            float unifiedDelta = sceneRadiusToUnified(delta);
            emit scaleNodeByAddRadius(m_hoveredNodeItem->id(), unifiedDelta);
            emit groupOperationAdded();
            return true;
        }
    }
    return false;
}

QVector2D SkeletonGraphicsWidget::centerOfNodeItemSet(const std::set<SkeletonGraphicsNodeItem*>& set)
{
    QVector2D center;
    for (const auto& nodeItem : set) {
        center += QVector2D(nodeItem->origin());
    }
    center /= set.size();
    return center;
}

void SkeletonGraphicsWidget::flipHorizontally()
{
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;
    QVector2D center = centerOfNodeItemSet(nodeItems);
    emit batchChangeBegin();
    for (const auto& nodeItem : nodeItems) {
        QPointF origin = nodeItem->origin();
        float offset = origin.x() - center.x();
        float unifiedOffset = -sceneRadiusToUnified(offset * 2);
        moveNodeInViewPlane(nodeItem->id(), unifiedOffset, 0.0f);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::flipVertically()
{
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;
    QVector2D center = centerOfNodeItemSet(nodeItems);
    emit batchChangeBegin();
    for (const auto& nodeItem : nodeItems) {
        QPointF origin = nodeItem->origin();
        float offset = origin.y() - center.y();
        float unifiedOffset = -sceneRadiusToUnified(offset * 2);
        moveNodeInViewPlane(nodeItem->id(), 0.0f, unifiedOffset);
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateClockwise90Degree()
{
    emit batchChangeBegin();
    emit rotateSelected(90);
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateCounterclockwise90Degree()
{
    emit batchChangeBegin();
    emit rotateSelected(360 - 90);
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateSelectedAroundZAxis90Degree()
{
    if (m_rangeSelectionSet.empty())
        return;
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;

    // Compute 3D centroid
    float cx = 0, cy = 0, cz = 0;
    int count = 0;
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        cx += node->getX();
        cy += node->getY();
        cz += node->getZ();
        ++count;
    }
    if (count == 0)
        return;
    cx /= count;
    cy /= count;
    cz /= count;

    // Rotate 90° around Z-axis: (x,y,z) -> (y, -x, z), relative to centroid
    emit batchChangeBegin();
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        float rx = node->getX() - cx;
        float ry = node->getY() - cy;
        float newX = cx + ry;
        float newY = cy + (-rx);
        float newZ = node->getZ();
        emit moveNodeBy(nodeItem->id(), newX - node->getX(), newY - node->getY(), newZ - node->getZ());
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateSelectedAroundZAxisMinus90Degree()
{
    if (m_rangeSelectionSet.empty())
        return;
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;

    // Compute 3D centroid
    float cx = 0, cy = 0, cz = 0;
    int count = 0;
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        cx += node->getX();
        cy += node->getY();
        cz += node->getZ();
        ++count;
    }
    if (count == 0)
        return;
    cx /= count;
    cy /= count;
    cz /= count;

    // Rotate -90° around Z-axis: (x,y,z) -> (-y, x, z), relative to centroid
    emit batchChangeBegin();
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        float rx = node->getX() - cx;
        float ry = node->getY() - cy;
        float newX = cx + (-ry);
        float newY = cy + rx;
        float newZ = node->getZ();
        emit moveNodeBy(nodeItem->id(), newX - node->getX(), newY - node->getY(), newZ - node->getZ());
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateSelectedAroundXAxis90Degree()
{
    if (m_rangeSelectionSet.empty())
        return;
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;

    // Compute 3D centroid
    float cx = 0, cy = 0, cz = 0;
    int count = 0;
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        cx += node->getX();
        cy += node->getY();
        cz += node->getZ();
        ++count;
    }
    if (count == 0)
        return;
    cx /= count;
    cy /= count;
    cz /= count;

    // Rotate 90° around X-axis: (x,y,z) -> (x, -z, y), relative to centroid
    emit batchChangeBegin();
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        float ry = node->getY() - cy;
        float rz = node->getZ() - cz;
        float newX = node->getX();
        float newY = cy + (-rz);
        float newZ = cz + ry;
        emit moveNodeBy(nodeItem->id(), newX - node->getX(), newY - node->getY(), newZ - node->getZ());
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateSelectedAroundXAxisMinus90Degree()
{
    if (m_rangeSelectionSet.empty())
        return;
    std::set<SkeletonGraphicsNodeItem*> nodeItems;
    readMergedSkeletonNodeSetFromRangeSelection(&nodeItems);
    if (nodeItems.empty())
        return;

    // Compute 3D centroid
    float cx = 0, cy = 0, cz = 0;
    int count = 0;
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        cx += node->getX();
        cy += node->getY();
        cz += node->getZ();
        ++count;
    }
    if (count == 0)
        return;
    cx /= count;
    cy /= count;
    cz /= count;

    // Rotate -90° around X-axis: (x,y,z) -> (x, z, -y), relative to centroid
    emit batchChangeBegin();
    for (const auto& nodeItem : nodeItems) {
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node)
            continue;
        float ry = node->getY() - cy;
        float rz = node->getZ() - cz;
        float newX = node->getX();
        float newY = cy + rz;
        float newZ = cz + (-ry);
        emit moveNodeBy(nodeItem->id(), newX - node->getX(), newY - node->getY(), newZ - node->getZ());
    }
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateAllMainProfileClockwise90DegreeAlongOrigin()
{
    if (!m_document->originSettled())
        return;
    emit batchChangeBegin();
    emit rotateAllSideProfile(90);
    emit batchChangeEnd();
    emit groupOperationAdded();
}

void SkeletonGraphicsWidget::rotateAllMainProfileCounterclockwise90DegreeAlongOrigin()
{
    if (!m_document->originSettled())
        return;
    emit batchChangeBegin();
    emit rotateAllSideProfile(360 - 90);
    emit batchChangeEnd();
    emit groupOperationAdded();
}

bool SkeletonGraphicsWidget::mouseRelease(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton) {
        if (event->button() == Qt::LeftButton && nullptr != m_rotatingNodeItem) {
            if (scene())
                scene()->update(m_rotatingNodeItem->sceneBoundingRect().adjusted(-40, -40, 40, 40));
            m_rotatingNodeItem = nullptr;
            if (m_rotationDragMoved)
                emit groupOperationAdded();
            m_rotationDragMoved = false;
            return true;
        }
        bool processed = m_dragStarted || m_moveStarted || m_rangeSelectionStarted;
        if (m_dragStarted) {
            m_dragStarted = false;
            updateCursor();
        }
        if (event->button() == Qt::MiddleButton)
            return processed;
        if (m_moveStarted) {
            m_moveStarted = false;
            m_dragSnapAccumulatedDelta = QPointF(0.0, 0.0);
            m_lastRot = 0;
            if (m_moveHappened)
                emit groupOperationAdded();
        }
        if (m_rangeSelectionStarted) {
            m_selectionItem->hide();
            m_rangeSelectionStarted = false;
        }
        return processed;
    }
    return false;
}

QPointF SkeletonGraphicsWidget::mouseEventScenePos(QMouseEvent* event)
{
    return mapToScene(mapFromGlobal(event->globalPos()));
}

bool SkeletonGraphicsWidget::mousePress(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && QGuiApplication::queryKeyboardModifiers().testFlag(Qt::AltModifier))) {
        m_dragStarted = true;
        m_lastGlobalPos = event->globalPos();
        m_userTransformed = true;
        setCursor(Qt::ClosedHandCursor);
        return true;
    }
    if (event->button() == Qt::LeftButton) {
        if (Document::EditMode::Add == m_document->editMode) {
            if (isCutFaceEmptyState()) {
                m_cursorNodeItem->hide();
                m_cursorEdgeItem->hide();
                return true;
            }
            if (m_cursorNodeItem->isVisible()) {
                if (m_addFromNodeItem) {
                    if (m_hoveredNodeItem && m_addFromNodeItem && m_hoveredNodeItem != m_addFromNodeItem && !m_document->findEdgeByNodes(m_addFromNodeItem->id(), m_hoveredNodeItem->id()) && m_document->isNodeEditable(m_hoveredNodeItem->id())) {
                        if (m_document->isNodeConnectable(m_hoveredNodeItem->id())) {
                            emit addEdge(m_addFromNodeItem->id(), m_hoveredNodeItem->id());
                            emit groupOperationAdded();
                            emit setEditMode(Document::EditMode::Select);
                            return true;
                        }
                    }
                }
                QPointF unifiedCursor = scenePosToUnified(m_cursorNodeItem->origin());
                if (isEffectiveSnapToGrid())
                    unifiedCursor = snapUnifiedToGrid(unifiedCursor);
                float u = static_cast<float>(unifiedCursor.x());
                float v = static_cast<float>(unifiedCursor.y());

                const Document::Node* fromNode = m_addFromNodeItem ? m_document->findNode(m_addFromNodeItem->id()) : nullptr;
                float defaultX = m_document->originSettled() ? m_document->getOriginX() : 0.5f;
                float defaultY = m_document->originSettled() ? m_document->getOriginY() : 0.5f;
                float defaultZ = m_document->originSettled() ? m_document->getOriginZ() : 1.5f;

                float targetX = defaultX;
                float targetY = defaultY;
                float targetZ = defaultZ;
                if (ViewPlane::CutFace == m_viewPlane) {
                    targetX = u;
                    targetY = v;
                    targetZ = defaultZ;
                } else if (ViewPlane::Side == m_viewPlane) {
                    targetX = fromNode ? fromNode->getX() : defaultX;
                    targetY = v;
                    targetZ = u + 1.0f;
                } else if (ViewPlane::Top == m_viewPlane) {
                    targetX = u;
                    targetY = fromNode ? fromNode->getY() : defaultY;
                    targetZ = v + 1.0f;
                } else {
                    targetX = u;
                    targetY = v;
                    targetZ = fromNode ? fromNode->getZ() : defaultZ;
                }

                if (isFloatEqual(m_lastAddedX, targetX) && isFloatEqual(m_lastAddedY, targetY) && isFloatEqual(m_lastAddedZ, targetZ))
                    return true;
                m_lastAddedX = targetX;
                m_lastAddedY = targetY;
                m_lastAddedZ = targetZ;
                emit addNode(targetX, targetY, targetZ, sceneRadiusToUnified(m_cursorNodeItem->radius()), nullptr == m_addFromNodeItem ? dust3d::Uuid() : m_addFromNodeItem->id());
                emit groupOperationAdded();
                return true;
            }
        } else if (Document::EditMode::Select == m_document->editMode) {
            // Check direct drag on the rotation handle tip of a selected single node
            if (!m_document->isCutFaceEditMode()) {
                SkeletonGraphicsNodeItem* candidateNode = nullptr;
                size_t selectedNodesCount = 0;
                for (QGraphicsItem* item : m_rangeSelectionSet) {
                    if (item->data(0) == "node") {
                        candidateNode = static_cast<SkeletonGraphicsNodeItem*>(item);
                        ++selectedNodesCount;
                    }
                }
                if (selectedNodesCount == 1 && nullptr != candidateNode && candidateNode->isVisible() && !candidateNode->deactivated()) {
                    QPointF scenePos = mouseEventScenePos(event);
                    QPointF tip = candidateNode->rotationHandleTip();
                    double dx = scenePos.x() - tip.x();
                    double dy = scenePos.y() - tip.y();
                    double hitRadius = std::max<double>(9.0, static_cast<double>(candidateNode->radius()) * 0.35);
                    if ((dx * dx + dy * dy) <= (hitRadius * hitRadius)) {
                        m_rotatingNodeItem = candidateNode;
                        m_rotationDragMoved = false;
                        return true;
                    }
                }
            }
            bool processed = false;
            if (m_hoveredOriginItem != m_checkedOriginItem) {
                if (m_checkedOriginItem) {
                    m_checkedOriginItem->setChecked(false);
                    m_checkedOriginItem->setHovered(false);
                }
                m_checkedOriginItem = m_hoveredOriginItem;
                if (m_checkedOriginItem) {
                    m_checkedOriginItem->setChecked(true);
                }
            }
            if (m_checkedOriginItem) {
                if (!m_moveStarted) {
                    m_moveStarted = true;
                    m_lastScenePos = mouseEventScenePos(event);
                    m_moveHappened = false;
                    processed = true;
                }
            } else {
                if ((nullptr == m_hoveredNodeItem || m_rangeSelectionSet.find(m_hoveredNodeItem) == m_rangeSelectionSet.end()) && (nullptr == m_hoveredEdgeItem || m_rangeSelectionSet.find(m_hoveredEdgeItem) == m_rangeSelectionSet.end())) {
                    if (!QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier)) {
                        clearRangeSelection();
                    }
                    if (!QGuiApplication::queryKeyboardModifiers().testFlag(Qt::AltModifier)) {
                        if (m_hoveredNodeItem) {
                            addItemToRangeSelection(m_hoveredNodeItem);
                        } else if (m_hoveredEdgeItem) {
                            addItemToRangeSelection(m_hoveredEdgeItem);
                        }
                    }
                }
                if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::AltModifier)) {
                    if (m_hoveredNodeItem) {
                        removeItemFromRangeSelection(m_hoveredNodeItem);
                    } else if (m_hoveredEdgeItem) {
                        removeItemFromRangeSelection(m_hoveredEdgeItem);
                    }
                }
                if (!m_rangeSelectionSet.empty()) {
                    if (!QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier)) {
                        if (!m_moveStarted) {
                            m_moveStarted = true;
                            m_dragSnapAccumulatedDelta = QPointF(0.0, 0.0);
                            m_lastScenePos = mouseEventScenePos(event);
                            m_moveHappened = false;
                            processed = true;
                        }
                    }
                }
            }
            if (processed) {
                return true;
            }
        } else if (Document::EditMode::Pick == m_document->editMode) {
            if (m_hoveredNodeItem) {
                emit nodePicked(m_hoveredNodeItem->id());
            }
        }
    }

    if (event->button() == Qt::LeftButton) {
        if (Document::EditMode::Select == m_document->editMode) {
            if (!m_rangeSelectionStarted) {
                m_rangeSelectionStartPos = mouseEventScenePos(event);
                m_selectionItem->reset(m_rangeSelectionStartPos);
                m_rangeSelectionStarted = true;
            }
        }
    }
    return false;
}

bool SkeletonGraphicsWidget::isFloatEqual(float a, float b)
{
    return fabs(a - b) <= 0.000001;
}

float SkeletonGraphicsWidget::sceneRadiusToUnified(float radius)
{
    if (m_canvasSize.height() <= 0)
        return 0;
    return radius / m_canvasSize.height();
}

float SkeletonGraphicsWidget::sceneRadiusFromUnified(float radius)
{
    return radius * m_canvasSize.height();
}

QPointF SkeletonGraphicsWidget::scenePosToUnified(QPointF pos)
{
    if (m_canvasSize.height() <= 0)
        return QPointF(0, 0);
    return QPointF(pos.x() / m_canvasSize.height(), pos.y() / m_canvasSize.height());
}

QPointF SkeletonGraphicsWidget::scenePosFromUnified(QPointF pos)
{
    return QPointF(pos.x() * m_canvasSize.height(), pos.y() * m_canvasSize.height());
}

bool SkeletonGraphicsWidget::mouseDoubleClick(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton) {
        resetViewTransform();
        return true;
    }
    if (m_hoveredNodeItem || m_hoveredEdgeItem) {
        if (Document::EditMode::Select == m_document->editMode)
            selectPartAll();
        return true;
    }
    if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier)) {
        emit open();
        return true;
    }
    return false;
}

void SkeletonGraphicsWidget::timeToRemoveDeferredNodesAndEdges()
{
    delete m_deferredRemoveTimer;
    m_deferredRemoveTimer = nullptr;

    bool committed = false;

    if (!committed && !m_deferredRemoveEdgeIds.empty()) {
        const auto& it = m_deferredRemoveEdgeIds.begin();
        const auto edgeId = *it;
        m_deferredRemoveEdgeIds.erase(it);
        emit removeEdge(edgeId);
        committed = true;
    }

    if (!committed && !m_deferredRemoveNodeIds.empty()) {
        const auto& it = m_deferredRemoveNodeIds.begin();
        const auto nodeId = *it;
        m_deferredRemoveNodeIds.erase(it);
        emit removeNode(nodeId);
        committed = true;
    }

    if (committed) {
        m_deferredRemoveTimer = new QTimer(this);
        connect(m_deferredRemoveTimer, &QTimer::timeout, this, &SkeletonGraphicsWidget::timeToRemoveDeferredNodesAndEdges);
        m_deferredRemoveTimer->start(0);
    } else {
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::deleteSelected()
{
    if (m_rangeSelectionSet.empty())
        return;

    std::set<dust3d::Uuid> nodeIdSet;
    std::set<dust3d::Uuid> edgeIdSet;
    readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIdSet, &edgeIdSet);

    std::set<dust3d::Uuid> partIds;
    for (const auto& it : nodeIdSet) {
        const Document::Node* node = m_document->findNode(it);
        if (nullptr == node)
            continue;
        partIds.insert(node->partId);
    }
    for (const auto& it : edgeIdSet) {
        const Document::Edge* edge = m_document->findEdge(it);
        if (nullptr == edge)
            continue;
        partIds.insert(edge->partId);
    }
    std::set<dust3d::Uuid> cleanupPartIds;
    for (const auto& partId : partIds) {
        const Document::Part* part = m_document->findPart(partId);
        if (nullptr != part) {
            bool allNodesSelected = true;
            for (const auto& it : part->nodeIds) {
                if (nodeIdSet.find(it) == nodeIdSet.end()) {
                    allNodesSelected = false;
                    break;
                }
            }
            if (allNodesSelected) {
                cleanupPartIds.insert(partId);
            }
        }
    }
    for (const auto& partId : cleanupPartIds) {
        for (auto it = nodeIdSet.begin(); it != nodeIdSet.end();) {
            const Document::Node* node = m_document->findNode(*it);
            if (nullptr != node && node->partId == partId) {
                it = nodeIdSet.erase(it);
                continue;
            }
            ++it;
        }
        for (auto it = edgeIdSet.begin(); it != edgeIdSet.end();) {
            const Document::Edge* edge = m_document->findEdge(*it);
            if (nullptr != edge && edge->partId == partId) {
                it = edgeIdSet.erase(it);
                continue;
            }
            ++it;
        }
    }

    for (const auto& partId : cleanupPartIds) {
        emit removePart(partId);
    }

    for (const auto& it : nodeIdSet) {
        m_deferredRemoveNodeIds.insert(it);
    }
    for (const auto& it : edgeIdSet) {
        m_deferredRemoveEdgeIds.insert(it);
    }

    if (!nodeIdSet.empty() || !edgeIdSet.empty()) {
        if (nullptr == m_deferredRemoveTimer) {
            timeToRemoveDeferredNodesAndEdges();
        }
    }
}

void SkeletonGraphicsWidget::shortcutDelete()
{
    if (!isVisible())
        return;

    bool processed = false;
    if (!m_rangeSelectionSet.empty()) {
        deleteSelected();
        processed = true;
    }
    if (processed) {
        emit groupOperationAdded();
        return;
    }
}

void SkeletonGraphicsWidget::shortcutAddMode()
{
    if (Document::EditMode::Add == m_document->editMode) {
        emit setEditMode(Document::EditMode::Select);
    } else {
        emit setEditMode(Document::EditMode::Add);
    }
}

void SkeletonGraphicsWidget::shortcutUndo()
{
    if (!isVisible())
        return;

    emit undo();
}

void SkeletonGraphicsWidget::shortcutRedo()
{
    if (!isVisible())
        return;

    emit redo();
}

void SkeletonGraphicsWidget::shortcutXlock()
{
    emit setXlockState(!m_document->xlocked);
}

void SkeletonGraphicsWidget::shortcutYlock()
{
    emit setYlockState(!m_document->ylocked);
}

void SkeletonGraphicsWidget::shortcutZlock()
{
    emit setZlockState(!m_document->zlocked);
}

void SkeletonGraphicsWidget::shortcutCut()
{
    if (!isVisible())
        return;

    cut();
}

void SkeletonGraphicsWidget::shortcutCopy()
{
    if (!isVisible())
        return;

    copy();
}

void SkeletonGraphicsWidget::shortcutPaste()
{
    if (!isVisible())
        return;

    emit paste();
}

void SkeletonGraphicsWidget::shortcutSelectMode()
{
    emit setEditMode(Document::EditMode::Select);
}

void SkeletonGraphicsWidget::shortcutZoomRenderedModelByMinus10()
{
    if (!isVisible())
        return;

    emit zoomRenderedModelBy(-10);
}

void SkeletonGraphicsWidget::shortcutZoomSelectedByMinus1()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode && hasSelection()) {
        zoomSelected(-1);
        emit groupOperationAdded();
    } else if (Document::EditMode::Add == m_document->editMode) {
        if (m_cursorNodeItem->isVisible()) {
            m_cursorNodeItem->setRadius(m_cursorNodeItem->radius() + -1);
        }
    }
}

void SkeletonGraphicsWidget::shortcutZoomRenderedModelBy10()
{
    if (!isVisible())
        return;

    emit zoomRenderedModelBy(10);
}

void SkeletonGraphicsWidget::shortcutZoomSelectedBy1()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode && hasSelection()) {
        zoomSelected(1);
        emit groupOperationAdded();
    } else if (Document::EditMode::Add == m_document->editMode) {
        if (m_cursorNodeItem->isVisible()) {
            m_cursorNodeItem->setRadius(m_cursorNodeItem->radius() + 1);
        }
    }
}

void SkeletonGraphicsWidget::shortcutRotateSelectedByMinus1()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && hasSelection()) {
        rotateSelected(-1);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutRotateSelectedBy1()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && hasSelection()) {
        rotateSelected(1);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutMoveSelectedToLeft()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode) {
        if (m_checkedOriginItem) {
            moveCheckedOrigin(-1, 0);
            emit groupOperationAdded();
        } else if (hasSelection()) {
            moveSelected(-1, 0);
            emit groupOperationAdded();
        }
    }
}

void SkeletonGraphicsWidget::shortcutMoveSelectedToRight()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode) {
        if (m_checkedOriginItem) {
            moveCheckedOrigin(1, 0);
            emit groupOperationAdded();
        } else if (hasSelection()) {
            moveSelected(1, 0);
            emit groupOperationAdded();
        }
    }
}

void SkeletonGraphicsWidget::shortcutMoveSelectedToUp()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode) {
        if (m_checkedOriginItem) {
            moveCheckedOrigin(0, -1);
            emit groupOperationAdded();
        } else if (hasSelection()) {
            moveSelected(0, -1);
            emit groupOperationAdded();
        }
    }
}

void SkeletonGraphicsWidget::shortcutMoveSelectedToDown()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode) {
        if (m_checkedOriginItem) {
            moveCheckedOrigin(0, 1);
            emit groupOperationAdded();
        } else if (hasSelection()) {
            moveSelected(0, 1);
            emit groupOperationAdded();
        }
    }
}

void SkeletonGraphicsWidget::shortcutScaleSelectedByMinus1()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && hasSelection()) {
        scaleSelected(-10);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutScaleSelectedBy1()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && hasSelection()) {
        scaleSelected(10);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutSwitchProfileOnSelected()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && hasSelection()) {
        switchProfileOnRangeSelection();
    }
}

void SkeletonGraphicsWidget::shortcutShowOrHideSelectedPart()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode) {
        if (!m_lastCheckedPart.isNull()) {
            const Document::Part* part = m_document->findPart(m_lastCheckedPart);
            bool partVisible = part && part->visible;
            emit setPartVisibleState(m_lastCheckedPart, !partVisible);
            emit groupOperationAdded();
        } else {
            emit showOrHideAllComponents();
        }
    }
}

void SkeletonGraphicsWidget::shortcutHideOtherParts()
{
    if (!isVisible())
        return;

    if (Document::EditMode::Select == m_document->editMode) {
        if (!m_lastCheckedPart.isNull()) {
            const Document::Part* part = m_document->findPart(m_lastCheckedPart);
            if (part) {
                emit showAllOrHideOtherComponents(part->componentId);
                emit groupOperationAdded();
            }
        }
    }
}

void SkeletonGraphicsWidget::shortcutEnableOrDisableSelectedPart()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && !m_lastCheckedPart.isNull()) {
        const Document::Part* part = m_document->findPart(m_lastCheckedPart);
        bool partDisabled = part && part->disabled;
        emit setPartDisableState(m_lastCheckedPart, !partDisabled);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutLockOrUnlockSelectedPart()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && !m_lastCheckedPart.isNull()) {
        const Document::Part* part = m_document->findPart(m_lastCheckedPart);
        bool partLocked = part && part->locked;
        emit setPartLockState(m_lastCheckedPart, !partLocked);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutXmirrorOnOrOffSelectedPart()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && !m_lastCheckedPart.isNull()) {
        const Document::Part* part = m_document->findPart(m_lastCheckedPart);
        bool partXmirrored = part && part->xMirrored;
        emit setPartXmirrorState(m_lastCheckedPart, !partXmirrored);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutSubdivedOrNotSelectedPart()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && !m_lastCheckedPart.isNull()) {
        const Document::Part* part = m_document->findPart(m_lastCheckedPart);
        bool partSubdived = part && part->subdived;
        emit setPartSubdivState(m_lastCheckedPart, !partSubdived);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutChamferedOrNotSelectedPart()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && !m_lastCheckedPart.isNull()) {
        const Document::Part* part = m_document->findPart(m_lastCheckedPart);
        bool partChamfered = part && part->chamfered;
        emit setPartChamferState(m_lastCheckedPart, !partChamfered);
        emit groupOperationAdded();
    }
}

void SkeletonGraphicsWidget::shortcutSelectAll()
{
    if (!isVisible())
        return;

    selectAll();
}

void SkeletonGraphicsWidget::shortcutRoundEndOrNotSelectedPart()
{
    if (!isVisible())
        return;

    if ((Document::EditMode::Select == m_document->editMode) && !m_lastCheckedPart.isNull()) {
        const Document::Part* part = m_document->findPart(m_lastCheckedPart);
        bool partRounded = part && part->rounded;
        emit setPartRoundState(m_lastCheckedPart, !partRounded);
        emit groupOperationAdded();
    }
}

bool SkeletonGraphicsWidget::keyPress(QKeyEvent* event)
{
    return false;
}

bool SkeletonGraphicsWidget::keyRelease(QKeyEvent* event)
{
    return false;
}

void SkeletonGraphicsWidget::originChanged()
{
    m_sideOriginItem->hide();
    if (ViewPlane::CutFace == m_viewPlane || m_document->isCutFaceEditMode() || !m_document->originSettled()) {
        m_mainOriginItem->hide();
        updateCutFaceGuides();
        updateCutFaceMirrorPreview();
        updateModelMirrorPreview();
        return;
    }
    m_mainOriginItem->setOrigin(projectNodeToScene(m_document->getOriginX(), m_document->getOriginY(), m_document->getOriginZ()));
    m_mainOriginItem->show();
    updateCutFaceGuides();
    updateCutFaceMirrorPreview();
    updateModelMirrorPreview();
    if (viewport())
        viewport()->update();
}

void SkeletonGraphicsWidget::nodeAdded(dust3d::Uuid nodeId)
{
    const Document::Node* node = m_document->findNode(nodeId);
    if (nullptr == node) {
        qDebug() << "New node added but node id not exist:" << nodeId;
        return;
    }
    if (nodeItemMap.find(nodeId) != nodeItemMap.end()) {
        qDebug() << "New node added but node item already exist:" << nodeId;
        return;
    }
    QPointF projectedScenePos = projectNodeToScene(node->getX(), node->getY(), node->getZ());
    {
        // a node outside the document's area (a loaded model larger than it): draw the view back
        float radius = node->radius;
        QPointF projectedUnified = scenePosToUnified(projectedScenePos);
        if (projectedUnified.x() - radius < 0.0f || projectedUnified.x() + radius > 1.0f
            || projectedUnified.y() - radius < 0.0f || projectedUnified.y() + radius > 1.0f)
            scheduleFitContentInView();
    }
    SkeletonGraphicsNodeItem* mainProfileItem = new SkeletonGraphicsNodeItem(Document::Profile::Main);
    mainProfileItem->setBaseColor(viewPlaneNodeColor());
    mainProfileItem->setRotated(m_rotated);
    SkeletonGraphicsNodeItem* sideProfileItem = new SkeletonGraphicsNodeItem(Document::Profile::Side);
    sideProfileItem->setRotated(m_rotated);
    mainProfileItem->setOrigin(projectedScenePos);
    sideProfileItem->setOrigin(projectedScenePos);
    mainProfileItem->setRadius(sceneRadiusFromUnified(node->radius));
    sideProfileItem->setRadius(sceneRadiusFromUnified(node->radius));
    mainProfileItem->setId(nodeId);
    sideProfileItem->setId(nodeId);
    mainProfileItem->setCutRotation(node->cutRotation);
    sideProfileItem->setCutRotation(node->cutRotation);
    const Document::Part* part = m_document->findPart(node->partId);
    bool mainVisible = isPartVisibleInCurrentMode(part);
    mainProfileItem->setVisible(mainVisible);
    sideProfileItem->setVisible(false);
    scene()->addItem(mainProfileItem);
    scene()->addItem(sideProfileItem);
    nodeItemMap[nodeId] = std::make_pair(mainProfileItem, sideProfileItem);

    if (ViewPlane::CutFace == m_viewPlane && m_document->isCutFaceEditMode() && node->partId == m_document->editingCutFacePartId())
        updateCutFaceMirrorPreview();
    else if (ViewPlane::CutFace != m_viewPlane && !m_document->isCutFaceEditMode() && nullptr != part && part->xMirrored)
        updateModelMirrorPreview();

    if (nullptr == m_addFromNodeItem) {
        m_addFromNodeItem = mainProfileItem;
    } else {
        m_addFromNodeItem = mainProfileItem;
        m_cursorEdgeItem->setEndpoints(m_addFromNodeItem, m_cursorNodeItem);
    }
}

void SkeletonGraphicsWidget::edgeReversed(dust3d::Uuid edgeId)
{
    const Document::Edge* edge = m_document->findEdge(edgeId);
    if (nullptr == edge) {
        qDebug() << "Edge changed but edge id not exist:" << edgeId;
        return;
    }
    auto edgeItemIt = edgeItemMap.find(edgeId);
    if (edgeItemIt == edgeItemMap.end()) {
        qDebug() << "Edge removed but edge id not exist:" << edgeId;
        return;
    }
    edgeItemIt->second.first->reverse();
    edgeItemIt->second.second->reverse();
}

void SkeletonGraphicsWidget::edgeNodeChanged(const dust3d::Uuid& edgeId)
{
    const Document::Edge* edge = m_document->findEdge(edgeId);
    if (nullptr == edge) {
        qDebug() << "New edge added but edge id not exist:" << edgeId;
        return;
    }
    if (edge->nodeIds.size() != 2) {
        qDebug() << "Invalid node count of edge:" << edgeId;
        return;
    }
    dust3d::Uuid fromNodeId = edge->nodeIds[0];
    dust3d::Uuid toNodeId = edge->nodeIds[1];
    auto fromIt = nodeItemMap.find(fromNodeId);
    if (fromIt == nodeItemMap.end()) {
        qDebug() << "Node not found:" << fromNodeId;
        return;
    }
    auto toIt = nodeItemMap.find(toNodeId);
    if (toIt == nodeItemMap.end()) {
        qDebug() << "Node not found:" << toNodeId;
        return;
    }
    auto edgeIt = edgeItemMap.find(edgeId);
    if (edgeIt == edgeItemMap.end()) {
        qDebug() << "Edge not found:" << toNodeId;
        return;
    }
    edgeIt->second.first->setEndpoints(fromIt->second.first, toIt->second.first);
    edgeIt->second.second->setEndpoints(fromIt->second.second, toIt->second.second);
}

void SkeletonGraphicsWidget::edgeAdded(dust3d::Uuid edgeId)
{
    const Document::Edge* edge = m_document->findEdge(edgeId);
    if (nullptr == edge) {
        qDebug() << "New edge added but edge id not exist:" << edgeId;
        return;
    }
    if (edge->nodeIds.size() != 2) {
        qDebug() << "Invalid node count of edge:" << edgeId;
        return;
    }
    dust3d::Uuid fromNodeId = edge->nodeIds[0];
    dust3d::Uuid toNodeId = edge->nodeIds[1];
    auto fromIt = nodeItemMap.find(fromNodeId);
    if (fromIt == nodeItemMap.end()) {
        qDebug() << "Node not found:" << fromNodeId;
        return;
    }
    auto toIt = nodeItemMap.find(toNodeId);
    if (toIt == nodeItemMap.end()) {
        qDebug() << "Node not found:" << toNodeId;
        return;
    }
    if (edgeItemMap.find(edgeId) != edgeItemMap.end()) {
        qDebug() << "New edge added but edge item already exist:" << edgeId;
        return;
    }
    SkeletonGraphicsEdgeItem* mainProfileEdgeItem = new SkeletonGraphicsEdgeItem();
    mainProfileEdgeItem->setRotated(m_rotated);
    SkeletonGraphicsEdgeItem* sideProfileEdgeItem = new SkeletonGraphicsEdgeItem();
    sideProfileEdgeItem->setRotated(m_rotated);
    mainProfileEdgeItem->setId(edgeId);
    sideProfileEdgeItem->setId(edgeId);
    mainProfileEdgeItem->setEndpoints(fromIt->second.first, toIt->second.first);
    sideProfileEdgeItem->setEndpoints(fromIt->second.second, toIt->second.second);
    const Document::Part* part = m_document->findPart(edge->partId);
    bool mainVisible = isPartVisibleInCurrentMode(part);
    mainProfileEdgeItem->setVisible(mainVisible);
    sideProfileEdgeItem->setVisible(false);
    scene()->addItem(mainProfileEdgeItem);
    scene()->addItem(sideProfileEdgeItem);
    edgeItemMap[edgeId] = std::make_pair(mainProfileEdgeItem, sideProfileEdgeItem);
    if (ViewPlane::CutFace == m_viewPlane && m_document->isCutFaceEditMode() && edge->partId == m_document->editingCutFacePartId())
        updateCutFaceMirrorPreview();
    else if (ViewPlane::CutFace != m_viewPlane && !m_document->isCutFaceEditMode() && nullptr != part && part->xMirrored)
        updateModelMirrorPreview();
}

void SkeletonGraphicsWidget::removeItem(QGraphicsItem* item)
{
    if (m_hoveredNodeItem == item)
        m_hoveredNodeItem = nullptr;
    if (m_addFromNodeItem == item)
        m_addFromNodeItem = nullptr;
    if (m_hoveredEdgeItem == item)
        m_hoveredEdgeItem = nullptr;
    if (m_rotatingNodeItem == item)
        m_rotatingNodeItem = nullptr;
    if (m_rangeSelectionSet.erase(item) > 0)
        emit skeletonSelectionChanged();
    scene()->removeItem(item);
}

void SkeletonGraphicsWidget::nodeRemoved(dust3d::Uuid nodeId)
{
    m_lastAddedX = 0;
    m_lastAddedY = 0;
    m_lastAddedZ = 0;
    auto nodeItemIt = nodeItemMap.find(nodeId);
    if (nodeItemIt == nodeItemMap.end()) {
        qDebug() << "Node removed but node id not exist:" << nodeId;
        return;
    }
    removeItem(nodeItemIt->second.first);
    removeItem(nodeItemIt->second.second);
    delete nodeItemIt->second.first;
    delete nodeItemIt->second.second;
    nodeItemMap.erase(nodeItemIt);
    if (m_document->isCutFaceEditMode())
        updateCutFaceMirrorPreview();
    else
        updateModelMirrorPreview();
}

void SkeletonGraphicsWidget::edgeRemoved(dust3d::Uuid edgeId)
{
    auto edgeItemIt = edgeItemMap.find(edgeId);
    if (edgeItemIt == edgeItemMap.end()) {
        qDebug() << "Edge removed but edge id not exist:" << edgeId;
        return;
    }
    removeItem(edgeItemIt->second.first);
    removeItem(edgeItemIt->second.second);
    delete edgeItemIt->second.first;
    delete edgeItemIt->second.second;
    edgeItemMap.erase(edgeItemIt);
    if (m_document->isCutFaceEditMode())
        updateCutFaceMirrorPreview();
    else
        updateModelMirrorPreview();
}

void SkeletonGraphicsWidget::nodeRadiusChanged(dust3d::Uuid nodeId)
{
    const Document::Node* node = m_document->findNode(nodeId);
    if (nullptr == node) {
        qDebug() << "Node changed but node id not exist:" << nodeId;
        return;
    }
    auto it = nodeItemMap.find(nodeId);
    if (it == nodeItemMap.end()) {
        qDebug() << "Node not found:" << nodeId;
        return;
    }
    float sceneRadius = sceneRadiusFromUnified(node->radius);
    it->second.first->setRadius(sceneRadius);
    it->second.second->setRadius(sceneRadius);
    if (m_document->isCutFaceEditMode() && node->partId == m_document->editingCutFacePartId()) {
        updateCutFaceMirrorPreview();
    } else if (!m_document->isCutFaceEditMode()) {
        const Document::Part* part = m_document->findPart(node->partId);
        if (nullptr != part && part->xMirrored)
            updateModelMirrorPreview();
    }
}

void SkeletonGraphicsWidget::nodeOriginChanged(dust3d::Uuid nodeId)
{
    const Document::Node* node = m_document->findNode(nodeId);
    if (nullptr == node) {
        qDebug() << "Node changed but node id not exist:" << nodeId;
        return;
    }
    auto it = nodeItemMap.find(nodeId);
    if (it == nodeItemMap.end()) {
        qDebug() << "Node not found:" << nodeId;
        return;
    }
    QPointF projectedPos = projectNodeToScene(node->getX(), node->getY(), node->getZ());
    it->second.first->setOrigin(projectedPos);
    it->second.first->setRotated(m_rotated);
    it->second.first->updateAppearance();
    it->second.second->setOrigin(projectedPos);
    it->second.second->setRotated(m_rotated);
    it->second.second->updateAppearance();
    for (auto edgeIt = node->edgeIds.begin(); edgeIt != node->edgeIds.end(); edgeIt++) {
        auto edgeItemIt = edgeItemMap.find(*edgeIt);
        if (edgeItemIt == edgeItemMap.end()) {
            qDebug() << "Edge item not found:" << *edgeIt;
            continue;
        }
        edgeItemIt->second.first->setRotated(m_rotated);
        edgeItemIt->second.first->updateAppearance();
        edgeItemIt->second.second->setRotated(m_rotated);
        edgeItemIt->second.second->updateAppearance();
    }
    if (ViewPlane::CutFace == m_viewPlane && m_document->isCutFaceEditMode() && node->partId == m_document->editingCutFacePartId()) {
        updateCutFaceMirrorPreview();
    } else if (ViewPlane::CutFace != m_viewPlane && !m_document->isCutFaceEditMode()) {
        const Document::Part* part = m_document->findPart(node->partId);
        if (nullptr != part && part->xMirrored)
            updateModelMirrorPreview();
    }
}

void SkeletonGraphicsWidget::nodeCutRotationChanged(dust3d::Uuid nodeId)
{
    const Document::Node* node = m_document->findNode(nodeId);
    if (nullptr == node)
        return;
    auto it = nodeItemMap.find(nodeId);
    if (it == nodeItemMap.end())
        return;
    it->second.first->setCutRotation(node->cutRotation);
    it->second.second->setCutRotation(node->cutRotation);
}

void SkeletonGraphicsWidget::partVisibleStateChanged(dust3d::Uuid partId)
{
    const Document::Part* part = m_document->findPart(partId);
    if (nullptr == part)
        return;
    bool mainVisible = isPartVisibleInCurrentMode(part);
    for (const auto& nodeId : part->nodeIds) {
        const Document::Node* node = m_document->findNode(nodeId);
        if (nullptr == node)
            continue;
        for (auto edgeIt = node->edgeIds.begin(); edgeIt != node->edgeIds.end(); edgeIt++) {
            auto edgeItemIt = edgeItemMap.find(*edgeIt);
            if (edgeItemIt == edgeItemMap.end()) {
                qDebug() << "Edge item not found:" << *edgeIt;
                continue;
            }
            edgeItemIt->second.first->setVisible(mainVisible);
            edgeItemIt->second.second->setVisible(false);
        }
        auto nodeItemIt = nodeItemMap.find(nodeId);
        if (nodeItemIt == nodeItemMap.end()) {
            qDebug() << "Node item not found:" << nodeId;
            continue;
        }
        nodeItemIt->second.first->setVisible(mainVisible);
        nodeItemIt->second.second->setVisible(false);
    }
    if (ViewPlane::CutFace != m_viewPlane && !m_document->isCutFaceEditMode())
        updateModelMirrorPreview();
}

bool SkeletonGraphicsWidget::isPartVisibleInCurrentMode(const Document::Part* part) const
{
    if (nullptr == part)
        return false;
    if (ViewPlane::CutFace == m_viewPlane)
        return m_document->isCutFaceEditMode() && part->id == m_document->editingCutFacePartId();
    return dust3d::PartTarget::CutFace != part->target && part->isEditVisible();
}

bool SkeletonGraphicsWidget::isCutFaceEmptyState() const
{
    return ViewPlane::CutFace == m_viewPlane && m_document->isCutFaceEditMode() && m_document->editingCutFacePartId().isNull();
}

bool SkeletonGraphicsWidget::isActiveCutFaceMirrored() const
{
    if (ViewPlane::CutFace != m_viewPlane || !m_document->isCutFaceEditMode() || m_document->editingCutFacePartId().isNull())
        return false;
    const Document::Part* part = m_document->findPart(m_document->editingCutFacePartId());
    return nullptr != part && dust3d::PartTarget::CutFace == part->target && part->xMirrored;
}

float SkeletonGraphicsWidget::cutFaceSymmetryAxisX() const
{
    return 0.5f;
}

float SkeletonGraphicsWidget::modelSymmetryAxisX() const
{
    return m_document->originSettled() ? m_document->getOriginX(false) : 0.5f;
}

void SkeletonGraphicsWidget::updateCutFaceGuides()
{
    if (nullptr == m_cutFaceHorizontalAxisItem || nullptr == m_cutFaceSymmetryAxisItem
        || nullptr == m_modelSymmetryAxisItem || nullptr == m_cutFaceEmptyHintItem)
        return;

    if (isCutFaceEmptyState()) {
        m_cutFaceHorizontalAxisItem->hide();
        m_cutFaceSymmetryAxisItem->hide();
        m_modelSymmetryAxisItem->hide();
        if (m_canvasSize.height() > 0) {
            QRectF bounds = m_cutFaceEmptyHintItem->boundingRect();
            m_cutFaceEmptyHintItem->setPos(
                m_canvasSize.height() * 0.5 - bounds.width() * 0.5,
                m_canvasSize.height() * 0.5 - bounds.height() * 0.5);
            m_cutFaceEmptyHintItem->show();
        } else {
            m_cutFaceEmptyHintItem->hide();
        }
        return;
    }

    m_cutFaceEmptyHintItem->hide();

    if (ViewPlane::CutFace == m_viewPlane) {
        m_modelSymmetryAxisItem->hide();
        if (!m_document->isCutFaceEditMode() || m_canvasSize.height() <= 0) {
            m_cutFaceHorizontalAxisItem->hide();
            m_cutFaceSymmetryAxisItem->hide();
            return;
        }
        double h = m_canvasSize.height();
        double topY = scene() ? scene()->sceneRect().top() : 0.0;
        double bottomY = scene() ? scene()->sceneRect().bottom() : h;

        QPointF originScene = scenePosFromUnified(QPointF(cutFaceSymmetryAxisX(), 0.5f));
        m_cutFaceHorizontalAxisItem->hide();

        if (isActiveCutFaceMirrored()) {
            QPen symmetryPen(QColor(80, 190, 255, 220), 2.0, Qt::DashLine);
            symmetryPen.setCosmetic(true);
            m_cutFaceSymmetryAxisItem->setPen(symmetryPen);
            m_cutFaceSymmetryAxisItem->setLine(originScene.x(), topY, originScene.x(), bottomY);
            m_cutFaceSymmetryAxisItem->show();
        } else {
            m_cutFaceSymmetryAxisItem->hide();
        }
        return;
    }

    m_cutFaceHorizontalAxisItem->hide();
    m_cutFaceSymmetryAxisItem->hide();
    bool hasMirroredVisiblePart = false;
    if (nullptr != m_document) {
        for (const auto& partEntry : m_document->partMap) {
            const Document::Part& part = partEntry.second;
            if (part.xMirrored && dust3d::PartTarget::CutFace != part.target && isPartVisibleInCurrentMode(&part)) {
                hasMirroredVisiblePart = true;
                break;
            }
        }
    }
    if (hasMirroredVisiblePart && (ViewPlane::Front == m_viewPlane || ViewPlane::Top == m_viewPlane) && m_canvasSize.height() > 0 && m_canvasAreaVisible) {
        double topY = scene() ? scene()->sceneRect().top() : 0.0;
        double bottomY = scene() ? scene()->sceneRect().bottom() : m_canvasSize.height();
        QPen modelSymmetryPen(QColor(80, 190, 255, 160), 1.5, Qt::DashLine);
        modelSymmetryPen.setCosmetic(true);
        m_modelSymmetryAxisItem->setPen(modelSymmetryPen);
        double axisXScene = scenePosFromUnified(QPointF(modelSymmetryAxisX(), 0.5f)).x();
        m_modelSymmetryAxisItem->setLine(axisXScene, topY, axisXScene, bottomY);
        m_modelSymmetryAxisItem->show();
    } else {
        m_modelSymmetryAxisItem->hide();
    }
}

void SkeletonGraphicsWidget::updateCutFaceMirrorPreview()
{
    for (QGraphicsItem* item : m_cutFaceMirrorPreviewItems) {
        scene()->removeItem(item);
        delete item;
    }
    m_cutFaceMirrorPreviewItems.clear();

    if (!isActiveCutFaceMirrored() || m_canvasSize.height() <= 0)
        return;

    const Document::Part* part = m_document->findPart(m_document->editingCutFacePartId());
    if (nullptr == part)
        return;

    float axisX = cutFaceSymmetryAxisX();
    constexpr float axisSnapEpsilon = 0.005f;

    QPen mirrorPen(QColor(80, 190, 255, 190), 1.5, Qt::DashLine);
    mirrorPen.setCosmetic(true);
    QBrush mirrorBrush(QColor(80, 190, 255, 35));
    QPen bridgePen(QColor(80, 190, 255, 130), 1.2, Qt::DotLine);
    bridgePen.setCosmetic(true);

    std::set<dust3d::Uuid> edgeIds;
    for (const auto& nodeId : part->nodeIds) {
        const Document::Node* node = m_document->findNode(nodeId);
        if (nullptr == node)
            continue;
        for (const auto& edgeId : node->edgeIds)
            edgeIds.insert(edgeId);

        float x = node->getX(m_rotated);
        float y = node->getY(m_rotated);
        float mirroredX = 2.0f * axisX - x;
        QPointF mirrorCenter = scenePosFromUnified(QPointF(mirroredX, y));
        float sceneRadius = std::max(2.0f, sceneRadiusFromUnified(node->radius));

        auto* ellipse = new QGraphicsEllipseItem(mirrorCenter.x() - sceneRadius, mirrorCenter.y() - sceneRadius,
            sceneRadius * 2.0, sceneRadius * 2.0);
        ellipse->setPen(mirrorPen);
        ellipse->setBrush(mirrorBrush);
        ellipse->setAcceptedMouseButtons(Qt::NoButton);
        ellipse->setZValue(-0.5);
        scene()->addItem(ellipse);
        m_cutFaceMirrorPreviewItems.push_back(ellipse);

        if (node->edgeIds.size() <= 1 && std::fabs(x - axisX) > axisSnapEpsilon) {
            QPointF origCenter = scenePosFromUnified(QPointF(x, y));
            auto* bridgeLine = new QGraphicsLineItem(QLineF(origCenter, mirrorCenter));
            bridgeLine->setPen(bridgePen);
            bridgeLine->setAcceptedMouseButtons(Qt::NoButton);
            bridgeLine->setZValue(-0.5);
            scene()->addItem(bridgeLine);
            m_cutFaceMirrorPreviewItems.push_back(bridgeLine);
        }
    }

    for (const auto& edgeId : edgeIds) {
        const Document::Edge* edge = m_document->findEdge(edgeId);
        if (nullptr == edge || edge->nodeIds.size() != 2)
            continue;
        const Document::Node* n0 = m_document->findNode(edge->nodeIds[0]);
        const Document::Node* n1 = m_document->findNode(edge->nodeIds[1]);
        if (nullptr == n0 || nullptr == n1)
            continue;
        QPointF p0 = scenePosFromUnified(QPointF(2.0f * axisX - n0->getX(m_rotated), n0->getY(m_rotated)));
        QPointF p1 = scenePosFromUnified(QPointF(2.0f * axisX - n1->getX(m_rotated), n1->getY(m_rotated)));
        auto* edgeLine = new QGraphicsLineItem(QLineF(p0, p1));
        edgeLine->setPen(mirrorPen);
        edgeLine->setAcceptedMouseButtons(Qt::NoButton);
        edgeLine->setZValue(-0.5);
        scene()->addItem(edgeLine);
        m_cutFaceMirrorPreviewItems.push_back(edgeLine);
    }
}

void SkeletonGraphicsWidget::updateModelMirrorPreview()
{
    for (QGraphicsItem* item : m_modelMirrorPreviewItems) {
        scene()->removeItem(item);
        delete item;
    }
    m_modelMirrorPreviewItems.clear();

    if (ViewPlane::CutFace == m_viewPlane || ViewPlane::Side == m_viewPlane || m_document->isCutFaceEditMode() || m_canvasSize.height() <= 0)
        return;

    float axisX = modelSymmetryAxisX();
    QPen mirrorNodePen(QColor(175, 135, 255, 200), 1.5, Qt::SolidLine);
    mirrorNodePen.setCosmetic(true);
    QBrush mirrorNodeBrush(QColor(175, 135, 255, 45));
    QPen mirrorEdgePen(QColor(175, 135, 255, 170), 1.5, Qt::DashLine);
    mirrorEdgePen.setCosmetic(true);

    auto mirroredMainScenePos = [this, axisX](const Document::Node* node) {
        return projectNodeToScene(2.0f * axisX - node->getX(), node->getY(), node->getZ());
    };

    for (const auto& partEntry : m_document->partMap) {
        const Document::Part& part = partEntry.second;
        if (!part.xMirrored || dust3d::PartTarget::CutFace == part.target || !isPartVisibleInCurrentMode(&part))
            continue;

        std::set<dust3d::Uuid> edgeIds;
        for (const auto& nodeId : part.nodeIds) {
            const Document::Node* node = m_document->findNode(nodeId);
            if (nullptr == node)
                continue;
            for (const auto& edgeId : node->edgeIds)
                edgeIds.insert(edgeId);

            QPointF mirrorCenter = mirroredMainScenePos(node);
            float sceneRadius = std::max(2.0f, sceneRadiusFromUnified(node->radius));
            auto* ellipse = new QGraphicsEllipseItem(mirrorCenter.x() - sceneRadius, mirrorCenter.y() - sceneRadius,
                sceneRadius * 2.0, sceneRadius * 2.0);
            ellipse->setPen(mirrorNodePen);
            ellipse->setBrush(mirrorNodeBrush);
            ellipse->setAcceptedMouseButtons(Qt::NoButton);
            ellipse->setZValue(-0.5);
            scene()->addItem(ellipse);
            m_modelMirrorPreviewItems.push_back(ellipse);
        }

        for (const auto& edgeId : edgeIds) {
            const Document::Edge* edge = m_document->findEdge(edgeId);
            if (nullptr == edge || edge->nodeIds.size() != 2)
                continue;
            const Document::Node* n0 = m_document->findNode(edge->nodeIds[0]);
            const Document::Node* n1 = m_document->findNode(edge->nodeIds[1]);
            if (nullptr == n0 || nullptr == n1)
                continue;
            auto* edgeLine = new QGraphicsLineItem(QLineF(mirroredMainScenePos(n0), mirroredMainScenePos(n1)));
            edgeLine->setPen(mirrorEdgePen);
            edgeLine->setAcceptedMouseButtons(Qt::NoButton);
            edgeLine->setZValue(-0.5);
            scene()->addItem(edgeLine);
            m_modelMirrorPreviewItems.push_back(edgeLine);
        }
    }
}

void SkeletonGraphicsWidget::partXmirrorStateChanged(dust3d::Uuid partId)
{
    if (ViewPlane::CutFace == m_viewPlane && m_document->isCutFaceEditMode() && partId == m_document->editingCutFacePartId()) {
        updateCutFaceGuides();
        updateCutFaceMirrorPreview();
        fitContentInView();
    } else if (ViewPlane::CutFace != m_viewPlane && !m_document->isCutFaceEditMode()) {
        updateCutFaceGuides();
        updateModelMirrorPreview();
        scheduleFitContentInView();
    }
}

void SkeletonGraphicsWidget::onCutFaceEditModeChanged(bool enabled, dust3d::Uuid partId)
{
    Q_UNUSED(enabled);
    Q_UNUSED(partId);
    if (nullptr != m_hoveredOriginItem) {
        m_hoveredOriginItem->setHovered(false);
        m_hoveredOriginItem = nullptr;
    }
    if (nullptr != m_checkedOriginItem) {
        m_checkedOriginItem->setChecked(false);
        m_checkedOriginItem = nullptr;
    }
    unselectAll();
    m_addFromNodeItem = nullptr;
    m_cursorNodeItem->hide();
    m_cursorEdgeItem->hide();

    m_userTransformed = false;
    for (const auto& partEntry : m_document->partMap)
        partVisibleStateChanged(partEntry.first);

    if (!m_canvasSize.isEmpty() && nullptr != m_canvasItem)
        m_canvasItem->setRect(QRectF(0.0, 0.0, kCanonicalCanvasSize, kCanonicalCanvasSize));
    bool showTurnaround = m_canvasAreaVisible && hasTurnaroundInView();
    if (nullptr != m_canvasItem)
        m_canvasItem->setVisible(showTurnaround);
    if (nullptr != m_backgroundItem)
        m_backgroundItem->setVisible(showTurnaround);

    originChanged();
    updateCutFaceGuides();
    updateCutFaceMirrorPreview();
    updateModelMirrorPreview();
    fitContentInView();
}

bool SkeletonGraphicsWidget::checkSkeletonItem(QGraphicsItem* item, bool checked)
{
    if (checked) {
        if (!item->isVisible())
            return false;
    }
    if (item->data(0) == "node") {
        if (!m_nodeSelectionEnabled && checked) {
            return false;
        }
        SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)item;
        if (checked) {
            if (!m_document->isNodeEditable(nodeItem->id())) {
                return false;
            }
        }
        if (checked != nodeItem->checked())
            nodeItem->setChecked(checked);
        return true;
    } else if (item->data(0) == "edge") {
        SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)item;
        if (checked) {
            if (!m_document->isEdgeEditable(edgeItem->id())) {
                return false;
            }
        }
        if (checked != edgeItem->checked())
            edgeItem->setChecked(checked);
        return true;
    }
    return false;
}

void SkeletonGraphicsWidget::setNodeSelectionEnabled(bool enabled)
{
    if (m_nodeSelectionEnabled == enabled)
        return;

    m_nodeSelectionEnabled = enabled;

    if (!m_nodeSelectionEnabled) {
        // Deselect any currently selected nodes
        std::vector<QGraphicsItem*> nodeItems;
        for (auto item : m_rangeSelectionSet) {
            if (item->data(0) == "node")
                nodeItems.push_back(item);
        }
        for (auto item : nodeItems) {
            removeItemFromRangeSelection(item);
        }
    }
}

bool SkeletonGraphicsWidget::isNodeSelectionEnabled() const
{
    return m_nodeSelectionEnabled;
}

dust3d::Uuid SkeletonGraphicsWidget::querySkeletonItemPartId(QGraphicsItem* item)
{
    if (item->data(0) == "node") {
        SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)item;
        const Document::Node* node = m_document->findNode(nodeItem->id());
        if (!node) {
            qDebug() << "Find node id failed:" << nodeItem->id();
            return dust3d::Uuid();
        }
        return node->partId;
    } else if (item->data(0) == "edge") {
        SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)item;
        const Document::Edge* edge = m_document->findEdge(edgeItem->id());
        if (!edge) {
            qDebug() << "Find edge id failed:" << edgeItem->id();
            return dust3d::Uuid();
        }
        return edge->partId;
    }
    return dust3d::Uuid();
}

Document::Profile SkeletonGraphicsWidget::readSkeletonItemProfile(QGraphicsItem* item)
{
    if (item->data(0) == "node") {
        SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)item;
        return nodeItem->profile();
    } else if (item->data(0) == "edge") {
        SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)item;
        return edgeItem->profile();
    }
    return Document::Profile::Unknown;
}

void SkeletonGraphicsWidget::checkRangeSelection()
{
    std::set<QGraphicsItem*> newSet;
    std::set<QGraphicsItem*> deleteSet;
    std::set<QGraphicsItem*> forceDeleteSet;
    Document::Profile choosenProfile = Document::Profile::Unknown;
    if (!m_rangeSelectionSet.empty()) {
        auto it = m_rangeSelectionSet.begin();
        choosenProfile = readSkeletonItemProfile(*it);
    }
    if (m_selectionItem->isVisible()) {
        QList<QGraphicsItem*> items = scene()->items(m_selectionItem->selectionShape(), Qt::IntersectsItemShape);
        for (auto it = items.begin(); it != items.end(); it++) {
            QGraphicsItem* item = *it;
            if (QGuiApplication::queryKeyboardModifiers().testFlag(Qt::AltModifier)) {
                checkSkeletonItem(item, false);
                forceDeleteSet.insert(item);
            } else {
                if (Document::Profile::Unknown == choosenProfile) {
                    if (checkSkeletonItem(item, true)) {
                        choosenProfile = readSkeletonItemProfile(item);
                        newSet.insert(item);
                    }
                } else if (choosenProfile == readSkeletonItemProfile(item)) {
                    if (checkSkeletonItem(item, true))
                        newSet.insert(item);
                }
            }
        }
    }
    if (!QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier)) {
        for (const auto& item : m_rangeSelectionSet) {
            if (newSet.find(item) == newSet.end()) {
                checkSkeletonItem(item, false);
                deleteSet.insert(item);
            }
        }
    }
    bool selectionChanged = false;
    for (const auto& item : newSet) {
        if (m_rangeSelectionSet.insert(item).second)
            selectionChanged = true;
    }
    for (const auto& item : deleteSet) {
        if (m_rangeSelectionSet.erase(item) > 0)
            selectionChanged = true;
    }
    for (const auto& item : forceDeleteSet) {
        if (m_rangeSelectionSet.erase(item) > 0)
            selectionChanged = true;
    }
    if (selectionChanged)
        emit skeletonSelectionChanged();
}

void SkeletonGraphicsWidget::clearRangeSelection()
{
    for (const auto& item : m_rangeSelectionSet) {
        checkSkeletonItem(item, false);
    }
    if (!m_rangeSelectionSet.empty()) {
        m_rangeSelectionSet.clear();
        emit skeletonSelectionChanged();
    }
}

void SkeletonGraphicsWidget::readMergedSkeletonNodeSetFromRangeSelection(std::set<SkeletonGraphicsNodeItem*>* nodeItemSet)
{
    for (const auto& it : m_rangeSelectionSet) {
        QGraphicsItem* item = it;
        if (item->data(0) == "node") {
            nodeItemSet->insert((SkeletonGraphicsNodeItem*)item);
        } else if (item->data(0) == "edge") {
            SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)item;
            if (edgeItem->firstItem() && edgeItem->secondItem()) {
                nodeItemSet->insert(edgeItem->firstItem());
                nodeItemSet->insert(edgeItem->secondItem());
            }
        }
    }
}

void SkeletonGraphicsWidget::readSkeletonNodeAndEdgeIdSetFromRangeSelection(std::set<dust3d::Uuid>* nodeIdSet, std::set<dust3d::Uuid>* edgeIdSet)
{
    for (const auto& it : m_rangeSelectionSet) {
        QGraphicsItem* item = it;
        if (item->data(0) == "node") {
            nodeIdSet->insert(((SkeletonGraphicsNodeItem*)item)->id());
        } else if (item->data(0) == "edge") {
            if (nullptr != edgeIdSet)
                edgeIdSet->insert(((SkeletonGraphicsEdgeItem*)item)->id());
        }
    }
}

bool SkeletonGraphicsWidget::readSkeletonNodeAndAnyEdgeOfNodeFromRangeSelection(SkeletonGraphicsNodeItem** nodeItem, SkeletonGraphicsEdgeItem** edgeItem)
{
    SkeletonGraphicsNodeItem* choosenNodeItem = nullptr;
    SkeletonGraphicsEdgeItem* choosenEdgeItem = nullptr;
    for (const auto& it : m_rangeSelectionSet) {
        QGraphicsItem* item = it;
        if (item->data(0) == "node") {
            choosenNodeItem = (SkeletonGraphicsNodeItem*)item;
        } else if (item->data(0) == "edge") {
            choosenEdgeItem = (SkeletonGraphicsEdgeItem*)item;
        }
        if (choosenNodeItem && choosenEdgeItem)
            break;
    }
    if (!choosenNodeItem || !choosenEdgeItem)
        return false;
    if (choosenNodeItem->profile() != choosenEdgeItem->profile())
        return false;
    if (choosenNodeItem != choosenEdgeItem->firstItem() && choosenNodeItem != choosenEdgeItem->secondItem())
        return false;
    if (nodeItem)
        *nodeItem = choosenNodeItem;
    if (edgeItem)
        *edgeItem = choosenEdgeItem;
    if (m_rangeSelectionSet.size() != 2)
        return false;
    return true;
}

void SkeletonGraphicsWidget::selectPartAllById(dust3d::Uuid partId)
{
    unselectAll();
    for (const auto& it : nodeItemMap) {
        SkeletonGraphicsNodeItem* item = it.second.first;
        const Document::Node* node = m_document->findNode(item->id());
        if (!node)
            continue;
        if (node->partId != partId)
            continue;
        addItemToRangeSelection(item);
    }
    for (const auto& it : edgeItemMap) {
        SkeletonGraphicsEdgeItem* item = it.second.first;
        const Document::Edge* edge = m_document->findEdge(item->id());
        if (!edge)
            continue;
        if (edge->partId != partId)
            continue;
        addItemToRangeSelection(item);
    }
    hoverPart(dust3d::Uuid());
}

void SkeletonGraphicsWidget::addSelectNode(dust3d::Uuid nodeId)
{
    const auto& findResult = nodeItemMap.find(nodeId);
    if (findResult == nodeItemMap.end()) {
        qDebug() << "addSelectNode failed because of node id not exists:<<" << nodeId;
        return;
    }
    addItemToRangeSelection(findResult->second.first);
    hoverPart(dust3d::Uuid());
}

void SkeletonGraphicsWidget::addSelectEdge(dust3d::Uuid edgeId)
{
    const auto& findResult = edgeItemMap.find(edgeId);
    if (findResult == edgeItemMap.end()) {
        qDebug() << "addSelectEdge failed because of edge id not exists:<<" << edgeId;
        return;
    }
    addItemToRangeSelection(findResult->second.first);
    hoverPart(dust3d::Uuid());
}

void SkeletonGraphicsWidget::addSelectEdgeOnSideProfile(dust3d::Uuid edgeId)
{
    const auto& findResult = edgeItemMap.find(edgeId);
    if (findResult == edgeItemMap.end()) {
        qDebug() << "addSelectEdgeOnSideProfile failed because of edge id not exists:<<" << edgeId;
        return;
    }
    addItemToRangeSelection(findResult->second.first);
    hoverPart(dust3d::Uuid());
}

void SkeletonGraphicsWidget::highlightEdges(const std::set<dust3d::Uuid>& edgeIds)
{
    clearEdgeHighlights();
    for (const auto& edgeId : edgeIds) {
        const auto& findResult = edgeItemMap.find(edgeId);
        if (findResult == edgeItemMap.end())
            continue;
        if (findResult->second.first) {
            findResult->second.first->setHovered(true);
            m_highlightedEdgeItems.push_back(findResult->second.first);
        }
        if (findResult->second.second) {
            findResult->second.second->setHovered(true);
            m_highlightedEdgeItems.push_back(findResult->second.second);
        }
    }
}

void SkeletonGraphicsWidget::clearEdgeHighlights()
{
    for (auto* item : m_highlightedEdgeItems)
        item->setHovered(false);
    m_highlightedEdgeItems.clear();
}

void SkeletonGraphicsWidget::addPartToSelection(dust3d::Uuid partId)
{
    dust3d::Uuid choosenPartId = partId;
    for (const auto& it : nodeItemMap) {
        SkeletonGraphicsNodeItem* item = it.second.first;
        const Document::Node* node = m_document->findNode(item->id());
        if (!node)
            continue;
        if (choosenPartId.isNull()) {
            choosenPartId = node->partId;
        }
        if (node->partId != choosenPartId)
            continue;
        addItemToRangeSelection(item);
    }
    for (const auto& it : edgeItemMap) {
        SkeletonGraphicsEdgeItem* item = it.second.first;
        const Document::Edge* edge = m_document->findEdge(item->id());
        if (!edge)
            continue;
        if (choosenPartId.isNull()) {
            choosenPartId = edge->partId;
        }
        if (edge->partId != choosenPartId)
            continue;
        addItemToRangeSelection(item);
    }
}

void SkeletonGraphicsWidget::addNodeToSelection(const dust3d::Uuid& nodeId)
{
    auto findNodeItem = nodeItemMap.find(nodeId);
    if (findNodeItem == nodeItemMap.end())
        return;
    addItemToRangeSelection(findNodeItem->second.first);
}

void SkeletonGraphicsWidget::selectConnectedAll()
{
    unselectAll();
    dust3d::Uuid startNodeId;
    if (m_hoveredNodeItem) {
        const Document::Node* node = m_document->findNode(m_hoveredNodeItem->id());
        if (node)
            startNodeId = node->id;
    } else if (m_hoveredEdgeItem) {
        const Document::Edge* edge = m_document->findEdge(m_hoveredEdgeItem->id());
        if (edge && !edge->nodeIds.empty())
            startNodeId = *edge->nodeIds.begin();
    }
    if (startNodeId.isNull())
        return;
    std::set<dust3d::Uuid> visitedNodes;
    std::set<dust3d::Uuid> visitedEdges;
    std::queue<dust3d::Uuid> nodeIds;
    nodeIds.push(startNodeId);
    while (!nodeIds.empty()) {
        dust3d::Uuid nodeId = nodeIds.front();
        nodeIds.pop();
        if (visitedNodes.find(nodeId) != visitedNodes.end())
            continue;
        const Document::Node* node = m_document->findNode(nodeId);
        if (nullptr == node)
            continue;
        visitedNodes.insert(nodeId);
        for (const auto& edgeId : node->edgeIds) {
            const Document::Edge* edge = m_document->findEdge(edgeId);
            if (nullptr == edge)
                continue;
            visitedEdges.insert(edgeId);
            for (const auto& nodeIdOfEdge : edge->nodeIds) {
                if (visitedNodes.find(nodeIdOfEdge) != visitedNodes.end())
                    continue;
                nodeIds.push(nodeIdOfEdge);
            }
        }
    }
    for (const auto& it : nodeItemMap) {
        SkeletonGraphicsNodeItem* item = it.second.first;
        if (visitedNodes.find(item->id()) == visitedNodes.end())
            continue;
        addItemToRangeSelection(item);
    }
    for (const auto& it : edgeItemMap) {
        SkeletonGraphicsEdgeItem* item = it.second.first;
        if (visitedEdges.find(item->id()) == visitedEdges.end())
            continue;
        addItemToRangeSelection(item);
    }
}

void SkeletonGraphicsWidget::selectPartAll()
{
    unselectAll();
    dust3d::Uuid choosenPartId;
    if (m_hoveredNodeItem) {
        const Document::Node* node = m_document->findNode(m_hoveredNodeItem->id());
        if (node)
            choosenPartId = node->partId;
    } else if (m_hoveredEdgeItem) {
        const Document::Edge* edge = m_document->findEdge(m_hoveredEdgeItem->id());
        if (edge)
            choosenPartId = edge->partId;
    }
    for (const auto& it : nodeItemMap) {
        SkeletonGraphicsNodeItem* item = it.second.first;
        const Document::Node* node = m_document->findNode(item->id());
        if (!node)
            continue;
        if (choosenPartId.isNull()) {
            choosenPartId = node->partId;
        }
        if (node->partId != choosenPartId)
            continue;
        addItemToRangeSelection(item);
    }
    for (const auto& it : edgeItemMap) {
        SkeletonGraphicsEdgeItem* item = it.second.first;
        const Document::Edge* edge = m_document->findEdge(item->id());
        if (!edge)
            continue;
        if (choosenPartId.isNull()) {
            choosenPartId = edge->partId;
        }
        if (edge->partId != choosenPartId)
            continue;
        addItemToRangeSelection(item);
    }
    if (!choosenPartId.isNull()) {
        emit partComponentChecked(choosenPartId);
    }
}

void SkeletonGraphicsWidget::shortcutCheckPartComponent()
{
    if (!isVisible())
        return;

    dust3d::Uuid choosenPartId;
    if (m_hoveredNodeItem) {
        const Document::Node* node = m_document->findNode(m_hoveredNodeItem->id());
        if (node)
            choosenPartId = node->partId;
    } else if (m_hoveredEdgeItem) {
        const Document::Edge* edge = m_document->findEdge(m_hoveredEdgeItem->id());
        if (edge)
            choosenPartId = edge->partId;
    }
    if (!choosenPartId.isNull()) {
        emit partComponentChecked(choosenPartId);
    }
}

void SkeletonGraphicsWidget::selectAll()
{
    unselectAll();
    for (const auto& it : nodeItemMap) {
        addItemToRangeSelection(it.second.first);
    }
    for (const auto& it : edgeItemMap) {
        addItemToRangeSelection(it.second.first);
    }
}

void SkeletonGraphicsWidget::addItemToRangeSelection(QGraphicsItem* item)
{
    if (!item->isVisible())
        return;
    if (checkSkeletonItem(item, true)) {
        bool inserted = m_rangeSelectionSet.insert(item).second;
        if (inserted)
            emit skeletonSelectionChanged();
    }
}

void SkeletonGraphicsWidget::removeItemFromRangeSelection(QGraphicsItem* item)
{
    checkSkeletonItem(item, false);
    if (m_rangeSelectionSet.erase(item) > 0)
        emit skeletonSelectionChanged();
}

void SkeletonGraphicsWidget::unselectAll()
{
    for (const auto& item : m_rangeSelectionSet) {
        checkSkeletonItem(item, false);
    }
    if (!m_rangeSelectionSet.empty()) {
        m_rangeSelectionSet.clear();
        emit skeletonSelectionChanged();
    }
}

void SkeletonGraphicsWidget::cut()
{
    copy();
    deleteSelected();
}

void SkeletonGraphicsWidget::copy()
{
    std::set<dust3d::Uuid> nodeIdSet;
    std::set<dust3d::Uuid> edgeIdSet;
    readSkeletonNodeAndEdgeIdSetFromRangeSelection(&nodeIdSet, &edgeIdSet);
    if (nodeIdSet.empty())
        return;
    m_document->copyNodes(nodeIdSet);
}

void SkeletonGraphicsWidget::removeAllContent()
{
    m_userTransformed = false;
    nodeItemMap.clear();
    scheduleFitContentInView();
    edgeItemMap.clear();
    m_rangeSelectionSet.clear();
    m_hoveredEdgeItem = nullptr;
    m_hoveredNodeItem = nullptr;
    m_addFromNodeItem = nullptr;
    m_cursorEdgeItem->hide();
    m_cursorNodeItem->hide();
    std::vector<QGraphicsItem*> contentItems;
    for (const auto& it : items()) {
        QGraphicsItem* item = it;
        if (item->data(0) == "node") {
            contentItems.push_back(item);
        } else if (item->data(0) == "edge") {
            contentItems.push_back(item);
        }
    }
    for (size_t i = 0; i < contentItems.size(); i++) {
        QGraphicsItem* item = contentItems[i];
        Q_ASSERT(item != m_cursorEdgeItem);
        Q_ASSERT(item != m_cursorNodeItem);
        delete item;
    }
    updateCutFaceMirrorPreview();
    updateModelMirrorPreview();
}

bool SkeletonGraphicsWidget::isSingleNodeSelected()
{
    if (m_rangeSelectionSet.size() != 1)
        return false;
    const auto& it = m_rangeSelectionSet.begin();
    QGraphicsItem* item = *it;
    return item->data(0) == "node";
}

void SkeletonGraphicsWidget::hoverPart(dust3d::Uuid partId)
{
    if (partId.isNull()) {
        if (!m_rangeSelectionSet.empty()) {
            const auto& it = m_rangeSelectionSet.begin();
            partId = querySkeletonItemPartId(*it);
        }
    }

    if (m_lastCheckedPart == partId)
        return;

    if (!m_lastCheckedPart.isNull())
        emit partUnchecked(m_lastCheckedPart);
    m_lastCheckedPart = partId;
    if (!m_lastCheckedPart.isNull())
        emit partChecked(m_lastCheckedPart);
}

void SkeletonGraphicsWidget::switchProfileOnRangeSelection()
{
    auto copiedSet = m_rangeSelectionSet;
    for (const auto& item : copiedSet) {
        if (item->data(0) == "node") {
            SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)item;
            const auto& find = nodeItemMap.find(nodeItem->id());
            if (find == nodeItemMap.end()) {
                qDebug() << "Node item map key not found:" << nodeItem->id();
                return;
            }
            checkSkeletonItem(nodeItem, false);
            m_rangeSelectionSet.erase(nodeItem);
            SkeletonGraphicsNodeItem* altNodeItem = nodeItem == find->second.first ? find->second.second : find->second.first;
            if (checkSkeletonItem(altNodeItem, true))
                m_rangeSelectionSet.insert(altNodeItem);
        } else if (item->data(0) == "edge") {
            SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)item;
            const auto& find = edgeItemMap.find(edgeItem->id());
            if (find == edgeItemMap.end()) {
                qDebug() << "Edge item map key not found:" << edgeItem->id();
                return;
            }
            checkSkeletonItem(edgeItem, false);
            m_rangeSelectionSet.erase(edgeItem);
            SkeletonGraphicsEdgeItem* altEdgeItem = edgeItem == find->second.first ? find->second.second : find->second.first;
            if (checkSkeletonItem(altEdgeItem, true))
                m_rangeSelectionSet.insert(altEdgeItem);
        }
    }
}

void SkeletonGraphicsWidget::setItemHoveredOnAllProfiles(QGraphicsItem* item, bool hovered)
{
    if (item->data(0) == "node") {
        SkeletonGraphicsNodeItem* nodeItem = (SkeletonGraphicsNodeItem*)item;
        const auto& find = nodeItemMap.find(nodeItem->id());
        if (find == nodeItemMap.end()) {
            qDebug() << "Node item map key not found:" << nodeItem->id();
            return;
        }
        find->second.first->setHovered(hovered);
        find->second.second->setHovered(hovered);
    } else if (item->data(0) == "edge") {
        SkeletonGraphicsEdgeItem* edgeItem = (SkeletonGraphicsEdgeItem*)item;
        const auto& find = edgeItemMap.find(edgeItem->id());
        if (find == edgeItemMap.end()) {
            qDebug() << "Edge item map key not found:" << edgeItem->id();
            return;
        }
        find->second.first->setHovered(hovered);
        find->second.second->setHovered(hovered);
    }
}

void SkeletonGraphicsWidget::ikMoveReady()
{
    unsigned long long movedUpdateVersion = m_ikMover->getUpdateVersion();

    if (movedUpdateVersion == m_ikMoveUpdateVersion && !m_ikMoveEndEffectorId.isNull()) {
        emit batchChangeBegin();
        for (const auto& it : m_ikMover->ikNodes()) {
            if (m_rotated)
                emit setNodeOrigin(it.id, it.newPosition.y(), it.newPosition.x(), it.newPosition.z());
            else
                emit setNodeOrigin(it.id, it.newPosition.x(), it.newPosition.y(), it.newPosition.z());
        }
        emit batchChangeEnd();
        emit groupOperationAdded();
    }

    delete m_ikMover;
    m_ikMover = nullptr;

    if (movedUpdateVersion != m_ikMoveUpdateVersion && !m_ikMoveEndEffectorId.isNull()) {
        ikMove(m_ikMoveEndEffectorId, m_ikMoveTarget);
    }
}

void SkeletonGraphicsWidget::ikMove(dust3d::Uuid endEffectorId, QVector3D target)
{
    m_ikMoveEndEffectorId = endEffectorId;
    m_ikMoveTarget = target;
    m_ikMoveUpdateVersion++;
    if (nullptr != m_ikMover) {
        return;
    }

    QThread* thread = new QThread;
    m_backgroundTasks.add(thread);

    m_ikMover = new SkeletonIkMover();
    m_ikMover->setUpdateVersion(m_ikMoveUpdateVersion);
    m_ikMover->setTarget(m_ikMoveTarget);
    dust3d::Uuid nodeId = endEffectorId;
    std::set<dust3d::Uuid> historyNodeIds;
    std::vector<std::pair<dust3d::Uuid, QVector3D>> appendNodes;
    for (;;) {
        historyNodeIds.insert(nodeId);
        const auto node = m_document->findNode(nodeId);
        if (nullptr == node)
            break;
        appendNodes.push_back(std::make_pair(nodeId, QVector3D(node->getX(m_rotated), node->getY(m_rotated), node->getZ(m_rotated))));
        if (node->edgeIds.size() < 1 || node->edgeIds.size() > 2)
            break;
        dust3d::Uuid choosenNodeId;
        for (const auto& edgeId : node->edgeIds) {
            const auto edge = m_document->findEdge(edgeId);
            if (nullptr == edge)
                break;
            dust3d::Uuid neighborNodeId = edge->neighborOf(nodeId);
            if (historyNodeIds.find(neighborNodeId) != historyNodeIds.end())
                continue;
            choosenNodeId = neighborNodeId;
            break;
        }
        if (choosenNodeId.isNull())
            break;
        nodeId = choosenNodeId;
    }
    qDebug() << "ik move nodes:";
    for (int i = appendNodes.size() - 1; i >= 0; i--) {
        qDebug() << i << appendNodes[i].first << appendNodes[i].second;
        m_ikMover->addNode(appendNodes[i].first, appendNodes[i].second);
    }
    qDebug() << "target:" << m_ikMoveTarget;
    m_ikMover->moveToThread(thread);
    connect(thread, &QThread::started, m_ikMover, &SkeletonIkMover::process);
    connect(thread, &QThread::finished, this, &SkeletonGraphicsWidget::ikMoveReady);
    connect(m_ikMover, &SkeletonIkMover::finished, thread, &QThread::quit, Qt::DirectConnection);
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);
    thread->start();
}
