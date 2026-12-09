#ifndef DUST3D_APPLICATION_NODE_PROPERTY_WIDGET_H_
#define DUST3D_APPLICATION_NODE_PROPERTY_WIDGET_H_

#include <QWidget>
#include <dust3d/base/uuid.h>
#include <vector>

class Document;

class NodePropertyWidget : public QWidget {
    Q_OBJECT
public:
    NodePropertyWidget(Document* document,
        const std::vector<dust3d::Uuid>& nodeIds,
        QWidget* parent = nullptr);

private:
    Document* m_document = nullptr;
    std::vector<dust3d::Uuid> m_nodeIds;
};

#endif
