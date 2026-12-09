#include "part_manage_widget.h"
#include "component_breadcrumb_widget.h"
#include "component_list_model.h"
#include "component_preview_grid_widget.h"
#include "component_property_widget.h"
#include "document.h"
#include "theme.h"
#include <QFile>
#include <QHeaderView>
#include <QMenu>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <functional>

PartManageWidget::PartManageWidget(Document* document, QWidget* parent)
    : QWidget(parent)
    , m_document(document)
{
    setContextMenuPolicy(Qt::CustomContextMenu);

    QHBoxLayout* toolsLayout = new QHBoxLayout;
    toolsLayout->setSpacing(0);
    toolsLayout->setContentsMargins(0, 0, 0, 0);

    setStyleSheet("QPushButton:disabled {border: 0; color: " + Theme::gray.name() + "}");

    auto createButton = [](QIcon icon, const QString& title) {
        QPushButton* button = new QPushButton(icon, "");
        Theme::initIconButton(button);
        button->setToolTip(title);
        return button;
    };

    m_viewModeButton = createButton(Theme::awesome()->icon(fa::listul), tr("Switch Grid / Outliner Tree View"));
    m_levelUpButton = createButton(Theme::awesome()->icon(fa::levelup), tr("Go level up"));
    m_selectButton = createButton(Theme::awesome()->icon(fa::objectgroup), tr("Select them on canvas"));
    m_lockButton = createButton(Theme::awesome()->icon(fa::lock), tr("Lock them on canvas (L)"));
    m_unlockButton = createButton(Theme::awesome()->icon(fa::unlock), tr("Unlock them on canvas (L)"));
    m_showButton = createButton(Theme::awesome()->icon(fa::eye), tr("Show them on canvas (H)"));
    m_hideButton = createButton(Theme::awesome()->icon(fa::eyeslash), tr("Hide them on canvas (H)"));
    m_unlinkButton = createButton(Theme::awesome()->icon(fa::unlink), tr("Exclude them from result generation (J)"));
    m_linkButton = createButton(Theme::awesome()->icon(fa::link), tr("Include them in result generation (J)"));
    m_propertyButton = createButton(Theme::awesome()->icon(fa::sliders), tr("Configure properties"));

    toolsLayout->addWidget(m_viewModeButton);
    toolsLayout->addWidget(m_levelUpButton);
    toolsLayout->addWidget(m_selectButton);
    toolsLayout->addWidget(m_hideButton);
    toolsLayout->addWidget(m_showButton);
    toolsLayout->addWidget(m_lockButton);
    toolsLayout->addWidget(m_unlockButton);
    toolsLayout->addWidget(m_unlinkButton);
    toolsLayout->addWidget(m_linkButton);
    toolsLayout->addWidget(m_propertyButton);
    toolsLayout->addStretch();

    QWidget* toolsWidget = new QWidget();
    toolsWidget->setObjectName("tools");
    toolsWidget->setStyleSheet("QWidget#tools {background: qlineargradient( x1:0 y1:0, x2:1 y2:0, stop:0 transparent, stop:0.5 " + Theme::black.name() + ", stop:1 transparent)};");
    toolsWidget->setLayout(toolsLayout);

    m_componentPreviewGridWidget = new ComponentPreviewGridWidget(document);

    m_breadcrumbWidget = new ComponentBreadcrumbWidget(document);
    m_breadcrumbWidget->setCurrentComponentId(dust3d::Uuid());

    QWidget* gridPage = new QWidget;
    QVBoxLayout* gridPageLayout = new QVBoxLayout(gridPage);
    gridPageLayout->setContentsMargins(0, 0, 0, 0);
    gridPageLayout->setSpacing(4);
    gridPageLayout->addWidget(m_breadcrumbWidget);
    gridPageLayout->addWidget(m_componentPreviewGridWidget, 1);

    m_outlinerTreeWidget = new QTreeWidget;
    m_outlinerTreeWidget->setColumnCount(3);
    m_outlinerTreeWidget->setHeaderHidden(true);
    m_outlinerTreeWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_outlinerTreeWidget->setIconSize(QSize(22, 22));
    m_outlinerTreeWidget->setIndentation(14);
    m_outlinerTreeWidget->header()->setStretchLastSection(false);
    m_outlinerTreeWidget->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_outlinerTreeWidget->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_outlinerTreeWidget->header()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_outlinerTreeWidget->setColumnWidth(1, 26);
    m_outlinerTreeWidget->setColumnWidth(2, 26);
    m_outlinerTreeWidget->setStyleSheet("QTreeWidget { border: none; background: transparent; } QTreeWidget::item { padding: 2px 0; }");

    m_viewStack = new QStackedWidget;
    m_viewStack->addWidget(gridPage);
    m_viewStack->addWidget(m_outlinerTreeWidget);

    connect(m_viewModeButton, &QPushButton::clicked, this, [this]() {
        setOutlinerMode(!m_outlinerMode);
    });

    connect(m_componentPreviewGridWidget->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PartManageWidget::updateToolButtons);
    connect(m_componentPreviewGridWidget->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        if (!m_outlinerMode)
            emit componentSelectionChanged(currentSelectedComponentIds());
    });
    connect(m_outlinerTreeWidget, &QTreeWidget::itemSelectionChanged, this, [this]() {
        if (m_isRebuildingOutliner)
            return;
        updateToolButtons();
        if (m_outlinerMode)
            emit componentSelectionChanged(currentSelectedComponentIds());
    });
    connect(m_outlinerTreeWidget, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (nullptr == item)
            return;
        dust3d::Uuid compId(item->data(0, Qt::UserRole).toString().toUtf8().constData());
        if (compId.isNull())
            return;
        std::vector<dust3d::Uuid> partIds;
        m_document->collectComponentDescendantParts(compId, partIds);
        emit unselectAllOnCanvas();
        for (const auto& partId : partIds)
            emit selectPartOnCanvas(partId);
    });
    connect(m_componentPreviewGridWidget->componentListModel(), &ComponentListModel::listingComponentChanged, this, &PartManageWidget::updateLevelUpButton);
    connect(m_componentPreviewGridWidget->componentListModel(), &ComponentListModel::listingComponentChanged, [this](const dust3d::Uuid& componentId) {
        m_breadcrumbWidget->setCurrentComponentId(componentId);
    });
    connect(m_breadcrumbWidget, &ComponentBreadcrumbWidget::navigateToComponent, [this](const dust3d::Uuid& componentId) {
        m_componentPreviewGridWidget->componentListModel()->setListingComponentId(componentId);
    });
    connect(m_document, &Document::componentPreviewPixmapChanged, [this](const dust3d::Uuid&) {
        m_breadcrumbWidget->updateThumbnails();
    });
    connect(m_componentPreviewGridWidget, &ComponentPreviewGridWidget::unselectAllOnCanvas, this, &PartManageWidget::unselectAllOnCanvas);
    connect(m_componentPreviewGridWidget, &ComponentPreviewGridWidget::selectPartOnCanvas, this, &PartManageWidget::selectPartOnCanvas);

    //connect(m_componentPreviewGridWidget->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PartManageWidget::showSelectedComponentProperties);

    connect(m_levelUpButton, &QPushButton::clicked, [this]() {
        const auto& parent = m_document->findComponentParent(this->m_componentPreviewGridWidget->componentListModel()->listingComponentId());
        if (nullptr == parent)
            return;
        this->m_componentPreviewGridWidget->componentListModel()->setListingComponentId(parent->id);
    });

    connect(m_hideButton, &QPushButton::clicked, [this]() {
        for (const auto& partId : this->currentSelectedPartIds())
            this->m_document->setPartVisibleState(partId, false);
        this->m_document->saveSnapshot();
    });
    connect(m_showButton, &QPushButton::clicked, [this]() {
        for (const auto& partId : this->currentSelectedPartIds())
            this->m_document->setPartVisibleState(partId, true);
        this->m_document->saveSnapshot();
    });

    connect(m_unlockButton, &QPushButton::clicked, [this]() {
        for (const auto& partId : this->currentSelectedPartIds())
            this->m_document->setPartLockState(partId, false);
        this->m_document->saveSnapshot();
    });
    connect(m_lockButton, &QPushButton::clicked, [this]() {
        for (const auto& partId : this->currentSelectedPartIds())
            this->m_document->setPartLockState(partId, true);
        this->m_document->saveSnapshot();
    });

    connect(m_unlinkButton, &QPushButton::clicked, [this]() {
        for (const auto& partId : this->currentSelectedPartIds())
            this->m_document->setPartDisableState(partId, true);
        this->m_document->saveSnapshot();
    });
    connect(m_linkButton, &QPushButton::clicked, [this]() {
        for (const auto& partId : this->currentSelectedPartIds())
            this->m_document->setPartDisableState(partId, false);
        this->m_document->saveSnapshot();
    });

    connect(m_selectButton, &QPushButton::clicked, [this]() {
        for (const auto& componentId : this->currentSelectedComponentIds()) {
            std::vector<dust3d::Uuid> partIds;
            this->m_document->collectComponentDescendantParts(componentId, partIds);
            for (const auto& partId : partIds)
                emit this->selectPartOnCanvas(partId);
        }
    });

    connect(m_propertyButton, &QPushButton::clicked, this, &PartManageWidget::showSelectedComponentProperties);

    connect(m_document, &Document::partLockStateChanged, this, &PartManageWidget::updateToolButtons);
    connect(m_document, &Document::partVisibleStateChanged, this, &PartManageWidget::updateToolButtons);
    connect(m_document, &Document::partDisableStateChanged, this, &PartManageWidget::updateToolButtons);
    connect(m_document, &Document::componentChildrenChanged, this, &PartManageWidget::updateToolButtons);

    connect(m_document, &Document::componentChildrenChanged, this, &PartManageWidget::reloadOutlinerTree);
    connect(m_document, &Document::componentAdded, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::componentRemoved, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::componentNameChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::componentCombineModeChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::componentPreviewPixmapChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::partVisibleStateChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::partLockStateChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::partDisableStateChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::partXmirrorStateChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::partTargetChanged, this, [this](dust3d::Uuid) { reloadOutlinerTree(); });
    connect(m_document, &Document::cleanup, this, &PartManageWidget::reloadOutlinerTree);

    connect(this, &PartManageWidget::groupComponents, m_document, &Document::groupComponents);
    connect(this, &PartManageWidget::removeComponent, m_document, &Document::removeComponent);
    connect(this, &PartManageWidget::ungroupComponent, m_document, &Document::ungroupComponent);
    connect(this, &PartManageWidget::moveComponentUp, m_document, &Document::moveComponentUp);
    connect(this, &PartManageWidget::moveComponentDown, m_document, &Document::moveComponentDown);
    connect(this, &PartManageWidget::moveComponentToTop, m_document, &Document::moveComponentToTop);
    connect(this, &PartManageWidget::moveComponentToBottom, m_document, &Document::moveComponentToBottom);
    connect(this, &PartManageWidget::setPartTarget, m_document, &Document::setPartTarget);
    connect(this, &PartManageWidget::groupOperationAdded, m_document, &Document::saveSnapshot);

    connect(this, &PartManageWidget::customContextMenuRequested, this, &PartManageWidget::showContextMenu);

    QVBoxLayout* mainLayout = new QVBoxLayout;
    mainLayout->addWidget(toolsWidget);
    mainLayout->addWidget(m_viewStack, 1);

    setLayout(mainLayout);

    reloadOutlinerTree();
    updateToolButtons();
    updateLevelUpButton();
}

void PartManageWidget::setOutlinerMode(bool enabled)
{
    if (m_outlinerMode == enabled)
        return;
    m_outlinerMode = enabled;
    m_viewStack->setCurrentIndex(enabled ? 1 : 0);
    m_viewModeButton->setIcon(Theme::awesome()->icon(enabled ? fa::th : fa::listul));
    m_viewModeButton->setToolTip(enabled ? tr("Switch to Grid View") : tr("Switch to Outliner Tree View"));
    updateLevelUpButton();
    updateToolButtons();
    emit componentSelectionChanged(currentSelectedComponentIds());
}

std::vector<dust3d::Uuid> PartManageWidget::currentSelectedComponentIds() const
{
    if (!m_outlinerMode)
        return m_componentPreviewGridWidget->getSelectedComponentIds();
    std::vector<dust3d::Uuid> ids;
    for (QTreeWidgetItem* item : m_outlinerTreeWidget->selectedItems()) {
        dust3d::Uuid id(item->data(0, Qt::UserRole).toString().toUtf8().constData());
        if (!id.isNull())
            ids.push_back(id);
    }
    return ids;
}

std::vector<dust3d::Uuid> PartManageWidget::currentSelectedPartIds() const
{
    if (!m_outlinerMode)
        return m_componentPreviewGridWidget->getSelectedPartIds();
    std::vector<dust3d::Uuid> partIds;
    for (QTreeWidgetItem* item : m_outlinerTreeWidget->selectedItems()) {
        dust3d::Uuid compId(item->data(0, Qt::UserRole).toString().toUtf8().constData());
        if (!compId.isNull())
            m_document->collectComponentDescendantParts(compId, partIds);
    }
    return partIds;
}

std::vector<const Document::Component*> PartManageWidget::currentSelectedComponents() const
{
    if (!m_outlinerMode)
        return m_componentPreviewGridWidget->getSelectedComponents();
    std::vector<const Document::Component*> components;
    for (const auto& id : currentSelectedComponentIds()) {
        const Document::Component* comp = m_document->findComponent(id);
        if (nullptr != comp)
            components.push_back(comp);
    }
    return components;
}

void PartManageWidget::reloadOutlinerTree()
{
    if (nullptr == m_outlinerTreeWidget || nullptr == m_document)
        return;

    m_isRebuildingOutliner = true;
    QSignalBlocker blocker(m_outlinerTreeWidget);

    std::set<dust3d::Uuid> prevSelected;
    for (QTreeWidgetItem* item : m_outlinerTreeWidget->selectedItems()) {
        dust3d::Uuid id(item->data(0, Qt::UserRole).toString().toUtf8().constData());
        if (!id.isNull())
            prevSelected.insert(id);
    }

    m_outlinerTreeWidget->clear();

    std::function<void(const dust3d::Uuid&, QTreeWidgetItem*)> addNode;
    addNode = [&](const dust3d::Uuid& compId, QTreeWidgetItem* parentItem) {
        const Document::Component* comp = m_document->findComponent(compId);
        if (nullptr == comp)
            return;

        const Document::Part* part = comp->linkToPartId.isNull() ? nullptr : m_document->findPart(comp->linkToPartId);
        if (nullptr != part && dust3d::PartTarget::CutFace == part->target)
            return;

        QString label = comp->name.trimmed();
        if (label.isEmpty() && nullptr != part)
            label = part->name.trimmed();
        if (label.isEmpty())
            label = (nullptr != part) ? tr("Part") : tr("Group");

        QStringList tags;
        if (dust3d::CombineMode::Inversion == comp->combineMode)
            tags << "[-]";
        else if (dust3d::CombineMode::Uncombined == comp->combineMode)
            tags << "[U]";
        if (nullptr != part) {
            if (part->xMirrored)
                tags << "[M]";
            if (part->disabled)
                tags << "[Off]";
        }
        if (!tags.isEmpty())
            label += "  " + tags.join(" ");

        QTreeWidgetItem* item = new QTreeWidgetItem;
        item->setText(0, label);
        item->setData(0, Qt::UserRole, QString::fromStdString(compId.toString()));
        if (!comp->previewPixmap.isNull())
            item->setIcon(0, QIcon(comp->previewPixmap));
        else if (nullptr == part)
            item->setIcon(0, Theme::awesome()->icon(fa::folder));

        if (nullptr != parentItem)
            parentItem->addChild(item);
        else
            m_outlinerTreeWidget->addTopLevelItem(item);

        if (nullptr != part) {
            dust3d::Uuid partId = part->id;
            QPushButton* eyeBtn = new QPushButton(Theme::awesome()->icon(part->visible ? fa::eye : fa::eyeslash), "");
            eyeBtn->setFlat(true);
            eyeBtn->setFixedSize(22, 20);
            eyeBtn->setFocusPolicy(Qt::NoFocus);
            eyeBtn->setToolTip(part->visible ? tr("Hide Part") : tr("Show Part"));
            connect(eyeBtn, &QPushButton::clicked, this, [this, partId]() {
                const Document::Part* p = m_document->findPart(partId);
                if (nullptr == p)
                    return;
                m_document->setPartVisibleState(partId, !p->visible);
                m_document->saveSnapshot();
            });
            m_outlinerTreeWidget->setItemWidget(item, 1, eyeBtn);

            QPushButton* lockBtn = new QPushButton(Theme::awesome()->icon(part->locked ? fa::lock : fa::unlock), "");
            lockBtn->setFlat(true);
            lockBtn->setFixedSize(22, 20);
            lockBtn->setFocusPolicy(Qt::NoFocus);
            lockBtn->setToolTip(part->locked ? tr("Unlock Part") : tr("Lock Part"));
            connect(lockBtn, &QPushButton::clicked, this, [this, partId]() {
                const Document::Part* p = m_document->findPart(partId);
                if (nullptr == p)
                    return;
                m_document->setPartLockState(partId, !p->locked);
                m_document->saveSnapshot();
            });
            m_outlinerTreeWidget->setItemWidget(item, 2, lockBtn);
        }

        if (prevSelected.count(compId) > 0)
            item->setSelected(true);
        if (comp->expanded)
            item->setExpanded(true);

        for (const auto& childId : comp->childrenIds)
            addNode(childId, item);
    };

    for (const auto& childId : m_document->rootComponent.childrenIds)
        addNode(childId, nullptr);

    m_isRebuildingOutliner = false;
}

void PartManageWidget::showSelectedComponentProperties()
{
    auto componentIds = currentSelectedComponentIds();
    if (componentIds.empty())
        return;

    auto* propertyWidget = new ComponentPropertyWidget(m_document, componentIds);

    m_contextMenu.reset(new QMenu(this->parentWidget()));
    QWidgetAction* widgetAction = new QWidgetAction(m_contextMenu.get());
    widgetAction->setDefaultWidget(propertyWidget);
    m_contextMenu->addAction(widgetAction);

    auto x = mapToGlobal(QPoint(0, 0)).x();
    if (x <= 0)
        x = QCursor::pos().x();
    m_contextMenu->popup(QPoint(
        x - propertyWidget->width(),
        QCursor::pos().y()));
}

void PartManageWidget::showComponentPropertyForParts(std::set<dust3d::Uuid> partIds)
{
    std::vector<dust3d::Uuid> componentIds;
    for (const auto& partId : partIds) {
        const auto* part = m_document->findPart(partId);
        if (nullptr == part)
            continue;
        componentIds.push_back(part->componentId);
    }
    if (componentIds.empty())
        return;

    auto* propertyWidget = new ComponentPropertyWidget(m_document, componentIds);

    m_contextMenu.reset(new QMenu(this->parentWidget()));
    QWidgetAction* widgetAction = new QWidgetAction(m_contextMenu.get());
    widgetAction->setDefaultWidget(propertyWidget);
    m_contextMenu->addAction(widgetAction);

    m_contextMenu->popup(QCursor::pos());
}

void PartManageWidget::selectComponentByPartId(const dust3d::Uuid& partId)
{
    const auto& part = m_document->findPart(partId);
    if (nullptr == part)
        return;
    auto componentId = part->componentId;
    if (m_outlinerMode && m_outlinerTreeWidget) {
        QTreeWidgetItemIterator it(m_outlinerTreeWidget);
        while (*it) {
            dust3d::Uuid itemId((*it)->data(0, Qt::UserRole).toString().toUtf8().constData());
            if (itemId == componentId) {
                m_outlinerTreeWidget->clearSelection();
                (*it)->setSelected(true);
                m_outlinerTreeWidget->scrollToItem(*it);
                return;
            }
            ++it;
        }
    }
    QModelIndex index = m_componentPreviewGridWidget->componentListModel()->componentIdToIndex(componentId);
    if (index.isValid()) {
        m_componentPreviewGridWidget->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect);
        m_componentPreviewGridWidget->scrollTo(index);
        return;
    }
    const auto& component = m_document->findComponent(componentId);
    if (nullptr == component)
        return;
    m_componentPreviewGridWidget->componentListModel()->setListingComponentId(component->parentId);
    index = m_componentPreviewGridWidget->componentListModel()->componentIdToIndex(componentId);
    if (index.isValid()) {
        m_componentPreviewGridWidget->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect);
        m_componentPreviewGridWidget->scrollTo(index);
        return;
    }
    dust3dDebug << "Unable to select component:" << componentId.toString();
}

void PartManageWidget::updateLevelUpButton()
{
    if (m_outlinerMode) {
        m_levelUpButton->setEnabled(false);
        return;
    }
    const auto& parent = m_document->findComponentParent(m_componentPreviewGridWidget->componentListModel()->listingComponentId());
    m_levelUpButton->setEnabled(nullptr != parent);
}

void PartManageWidget::updateToolButtons()
{
    auto selectedComponents = currentSelectedComponents();
    bool enableHideButton = false;
    bool enableSelectButton = false;
    bool enableShowButton = false;
    bool enableLockButton = false;
    bool enableUnlockButton = false;
    bool enableUnlinkButton = false;
    bool enableLinkButton = false;
    bool enablePropertyButton = false;
    for (const auto& component : selectedComponents) {
        enablePropertyButton = true;
        enableSelectButton = true;
        if (component->linkToPartId.isNull()) {
            continue;
        }
        const auto& part = m_document->findPart(component->linkToPartId);
        if (part->visible) {
            enableHideButton = true;
        } else {
            enableShowButton = true;
        }
        if (part->locked) {
            enableUnlockButton = true;
        } else {
            enableLockButton = true;
        }
        if (part->disabled) {
            enableLinkButton = true;
        } else {
            enableUnlinkButton = true;
        }
    }
    m_selectButton->setEnabled(enableSelectButton);
    m_hideButton->setEnabled(enableHideButton);
    m_showButton->setEnabled(enableShowButton);
    m_lockButton->setEnabled(enableLockButton);
    m_unlockButton->setEnabled(enableUnlockButton);
    m_unlinkButton->setEnabled(enableUnlinkButton);
    m_linkButton->setEnabled(enableLinkButton);
    m_propertyButton->setEnabled(enablePropertyButton);
}

bool PartManageWidget::hasSelectedGroupedComponent()
{
    auto selectedComponents = currentSelectedComponents();
    for (auto& component : selectedComponents) {
        if (!component->childrenIds.empty())
            return true;
    }
    return false;
}

void PartManageWidget::showContextMenu(const QPoint& pos)
{
    auto selectedComponentIds = currentSelectedComponentIds();
    if (selectedComponentIds.empty())
        return;

    m_contextMenu.reset(new QMenu(this));

    QAction* makeGroupAction = new QAction(tr("Make group"), m_contextMenu.get());
    makeGroupAction->setIcon(Theme::awesome()->icon(fa::folder));
    connect(makeGroupAction, &QAction::triggered, this, [=]() {
        emit this->groupComponents(selectedComponentIds);
        emit this->groupOperationAdded();
    });
    m_contextMenu->addAction(makeGroupAction);

    QAction* ungroupAction = new QAction(tr("Ungroup"), m_contextMenu.get());
    if (hasSelectedGroupedComponent()) {
        connect(ungroupAction, &QAction::triggered, this, [=]() {
            for (const auto& it : selectedComponentIds)
                emit this->ungroupComponent(it);
            emit this->groupOperationAdded();
        });
        m_contextMenu->addAction(ungroupAction);
    }

    QAction* moveToTopAction = new QAction(tr("Begin"), m_contextMenu.get());
    QAction* moveUpAction = new QAction(tr("Previous"), m_contextMenu.get());
    QAction* moveDownAction = new QAction(tr("Next"), m_contextMenu.get());
    QAction* moveToBottomAction = new QAction(tr("End"), m_contextMenu.get());
    if (1 == selectedComponentIds.size()) {
        QMenu* moveToMenu = m_contextMenu->addMenu(tr("Move To"));

        moveToTopAction->setIcon(Theme::awesome()->icon(fa::angledoubleup));
        connect(moveToTopAction, &QAction::triggered, [=]() {
            for (const auto& it : selectedComponentIds)
                emit moveComponentToTop(it);
            emit groupOperationAdded();
        });
        moveToMenu->addAction(moveToTopAction);

        moveUpAction->setIcon(Theme::awesome()->icon(fa::angleup));
        connect(moveUpAction, &QAction::triggered, [=]() {
            for (const auto& it : selectedComponentIds)
                emit moveComponentUp(it);
            emit groupOperationAdded();
        });
        moveToMenu->addAction(moveUpAction);

        moveDownAction->setIcon(Theme::awesome()->icon(fa::angledown));
        connect(moveDownAction, &QAction::triggered, [=]() {
            for (const auto& it : selectedComponentIds)
                emit moveComponentDown(it);
            emit groupOperationAdded();
        });
        moveToMenu->addAction(moveDownAction);

        moveToBottomAction->setIcon(Theme::awesome()->icon(fa::angledoubledown));
        connect(moveToBottomAction, &QAction::triggered, [=]() {
            for (const auto& it : selectedComponentIds)
                emit moveComponentToBottom(it);
            emit groupOperationAdded();
        });
        moveToMenu->addAction(moveToBottomAction);

        moveToMenu->addSeparator();
    }

    auto selectedPartIds = currentSelectedPartIds();
    if (!selectedPartIds.empty()) {
        QMenu* partRoleMenu = m_contextMenu->addMenu(tr("Part Role"));
        struct RoleEntry {
            QString label;
            dust3d::PartTarget target;
        };
        RoleEntry roles[] = {
            { tr("Model"), dust3d::PartTarget::Model },
            { tr("Cut Face"), dust3d::PartTarget::CutFace },
            { tr("Stitching Line"), dust3d::PartTarget::StitchingLine },
            { tr("Stitching Loop"), dust3d::PartTarget::StitchingLoop },
            { tr("Imported Model"), dust3d::PartTarget::ImportedModel },
            { tr("Paint"), dust3d::PartTarget::Paint },
            { tr("Hair"), dust3d::PartTarget::Hair },
        };
        for (const auto& role : roles) {
            QAction* action = new QAction(role.label, partRoleMenu);
            bool allMatch = true;
            for (const auto& it : selectedPartIds) {
                const Document::Part* part = m_document->findPart(it);
                if (part->target != role.target) {
                    allMatch = false;
                    break;
                }
            }
            action->setCheckable(true);
            action->setChecked(allMatch);
            dust3d::PartTarget target = role.target;
            connect(action, &QAction::triggered, this, [=]() {
                for (const auto& it : selectedPartIds)
                    emit this->setPartTarget(it, target);
                if (selectedPartIds.size() > 1
                    && (target == dust3d::PartTarget::StitchingLine || target == dust3d::PartTarget::StitchingLoop)) {
                    std::vector<dust3d::Uuid> componentIds;
                    for (const auto& partId : selectedPartIds) {
                        const Document::Part* part = m_document->findPart(partId);
                        if (part && !part->componentId.isNull())
                            componentIds.push_back(part->componentId);
                    }
                    if (componentIds.size() > 1) {
                        const auto* first = m_document->findComponent(componentIds.front());
                        bool alreadyGrouped = first && !first->parentId.isNull();
                        if (alreadyGrouped) {
                            auto groupId = first->parentId;
                            const auto* group = m_document->findComponent(groupId);
                            if (group && !group->linkToPartId.isNull())
                                alreadyGrouped = false;
                            else {
                                for (size_t i = 1; i < componentIds.size(); ++i) {
                                    const auto* c = m_document->findComponent(componentIds[i]);
                                    if (!c || c->parentId != groupId) {
                                        alreadyGrouped = false;
                                        break;
                                    }
                                }
                            }
                        }
                        if (alreadyGrouped) {
                            m_componentPreviewGridWidget->componentListModel()->setListingComponentId(first->parentId);
                        } else {
                            emit this->groupComponents(componentIds);
                            const auto* child = m_document->findComponent(componentIds.front());
                            if (child && !child->parentId.isNull())
                                m_componentPreviewGridWidget->componentListModel()->setListingComponentId(child->parentId);
                        }
                    }
                }
                emit this->groupOperationAdded();
            });
            partRoleMenu->addAction(action);
        }
    }

    QAction* deleteAction = new QAction(tr("Delete"), m_contextMenu.get());
    deleteAction->setIcon(Theme::awesome()->icon(fa::remove));
    connect(deleteAction, &QAction::triggered, this, [=]() {
        for (const auto& componentId : selectedComponentIds)
            emit this->removeComponent(componentId);
        emit this->groupOperationAdded();
    });
    m_contextMenu->addAction(deleteAction);

    m_contextMenu->popup(mapToGlobal(pos));
}
