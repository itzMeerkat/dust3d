#ifndef DUST3D_APPLICATION_NODE_PROPERTY_WIDGET_H_
#define DUST3D_APPLICATION_NODE_PROPERTY_WIDGET_H_

#include <QWidget>
#include <dust3d/base/uuid.h>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QSlider;
class Document;
class FloatNumberWidget;

class NodePropertyWidget : public QWidget {
    Q_OBJECT
public:
    NodePropertyWidget(Document* document,
        const std::vector<dust3d::Uuid>& nodeIds,
        QWidget* parent = nullptr);

public slots:
    void syncFromDocument();

private:
    Document* m_document = nullptr;
    std::vector<dust3d::Uuid> m_nodeIds;
    QDoubleSpinBox* m_radiusSpinBox = nullptr;
    QDoubleSpinBox* m_xSpinBox = nullptr;
    QDoubleSpinBox* m_ySpinBox = nullptr;
    QDoubleSpinBox* m_zSpinBox = nullptr;
    QComboBox* m_cutFaceComboBox = nullptr;
    QSlider* m_rotationSlider = nullptr;
    QDoubleSpinBox* m_rotationSpinBox = nullptr;
    FloatNumberWidget* m_widthWidget = nullptr;
    FloatNumberWidget* m_thicknessWidget = nullptr;
};

#endif
