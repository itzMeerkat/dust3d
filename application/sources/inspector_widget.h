#ifndef DUST3D_APPLICATION_INSPECTOR_WIDGET_H_
#define DUST3D_APPLICATION_INSPECTOR_WIDGET_H_

#include <QWidget>
#include <dust3d/base/uuid.h>
#include <vector>

class Document;
class QScrollArea;
class QVBoxLayout;

class InspectorWidget : public QWidget {
    Q_OBJECT
public:
    explicit InspectorWidget(Document* document, QWidget* parent = nullptr);

public slots:
    void setSelectedNodes(const std::vector<dust3d::Uuid>& nodeIds);
    void setSelectedComponents(const std::vector<dust3d::Uuid>& componentIds);
    void refresh();

private:
    void clearContentLayout();
    void applyNonFocusableChildren(QWidget* root);

    Document* m_document = nullptr;
    QScrollArea* m_scrollArea = nullptr;
    QWidget* m_contentContainer = nullptr;
    QVBoxLayout* m_contentLayout = nullptr;
    std::vector<dust3d::Uuid> m_selectedNodeIds;
    std::vector<dust3d::Uuid> m_selectedComponentIds;
};

#endif
