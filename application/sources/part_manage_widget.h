#ifndef DUST3D_APPLICATION_PART_MANAGE_WIDGET_H_
#define DUST3D_APPLICATION_PART_MANAGE_WIDGET_H_

#include "document.h"
#include <QMenu>
#include <QWidget>
#include <dust3d/base/part_target.h>
#include <dust3d/base/uuid.h>
#include <memory>
#include <set>

class ComponentPreviewGridWidget;
class ComponentBreadcrumbWidget;
class ComponentPropertyWidget;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

class PartManageWidget : public QWidget {
    Q_OBJECT
signals:
    void unselectAllOnCanvas();
    void selectPartOnCanvas(const dust3d::Uuid& partId);
    void setPartTarget(const dust3d::Uuid& partId, dust3d::PartTarget target);
    void groupComponents(const std::vector<dust3d::Uuid>& componentIds);
    void removeComponent(const dust3d::Uuid& componentId);
    void ungroupComponent(const dust3d::Uuid& componentId);
    void moveComponentUp(const dust3d::Uuid& componentId);
    void moveComponentDown(const dust3d::Uuid& componentId);
    void moveComponentToTop(const dust3d::Uuid& componentId);
    void moveComponentToBottom(const dust3d::Uuid& componentId);
    void groupOperationAdded();
    void componentSelectionChanged(const std::vector<dust3d::Uuid>& componentIds);
public slots:
    void selectComponentByPartId(const dust3d::Uuid& partId);
    void showSelectedComponentProperties();
    void showComponentPropertyForParts(std::set<dust3d::Uuid> partIds);
    void showContextMenu(const QPoint& pos);

public:
    PartManageWidget(Document* document, QWidget* parent = nullptr);

private:
    Document* m_document = nullptr;
    ComponentPreviewGridWidget* m_componentPreviewGridWidget = nullptr;
    ComponentBreadcrumbWidget* m_breadcrumbWidget = nullptr;
    QStackedWidget* m_viewStack = nullptr;
    QTreeWidget* m_outlinerTreeWidget = nullptr;
    QPushButton* m_viewModeButton = nullptr;
    QPushButton* m_levelUpButton = nullptr;
    QPushButton* m_selectButton = nullptr;
    QPushButton* m_lockButton = nullptr;
    QPushButton* m_unlockButton = nullptr;
    QPushButton* m_showButton = nullptr;
    QPushButton* m_hideButton = nullptr;
    QPushButton* m_unlinkButton = nullptr;
    QPushButton* m_linkButton = nullptr;
    QPushButton* m_propertyButton = nullptr;
    bool m_outlinerMode = false;
    bool m_isRebuildingOutliner = false;
    std::unique_ptr<QMenu> m_contextMenu;
    void reloadOutlinerTree();
    void setOutlinerMode(bool enabled);
    std::vector<dust3d::Uuid> currentSelectedComponentIds() const;
    std::vector<dust3d::Uuid> currentSelectedPartIds() const;
    std::vector<const Document::Component*> currentSelectedComponents() const;
    void updateToolButtons();
    void updateLevelUpButton();
    bool hasSelectedGroupedComponent();
};

#endif
