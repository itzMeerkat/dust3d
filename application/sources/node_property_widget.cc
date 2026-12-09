#include "node_property_widget.h"
#include "cut_face_preview.h"
#include "document.h"
#include "float_number_widget.h"
#include "theme.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

NodePropertyWidget::NodePropertyWidget(Document* document,
    const std::vector<dust3d::Uuid>& nodeIds,
    QWidget* parent)
    : QWidget(parent)
    , m_document(document)
    , m_nodeIds(nodeIds)
{
    float initialRadius = 0.05f;
    float initialX = 0.0f;
    float initialY = 0.0f;
    float initialZ = 0.0f;
    float initialCutRotation = 0.0f;
    float initialDeformWidth = 1.0f;
    float initialDeformThickness = 1.0f;
    bool initialHasCutFaceSettings = false;
    dust3d::CutFace initialCutFace = dust3d::CutFace::Quad;
    dust3d::Uuid initialCutFaceLinkedId;
    for (const auto& nodeId : m_nodeIds) {
        const Document::Node* node = m_document ? m_document->findNode(nodeId) : nullptr;
        if (nullptr != node) {
            initialRadius = node->radius;
            initialX = node->getX();
            initialY = node->getY();
            initialZ = node->getZ();
            initialCutRotation = node->cutRotation;
            initialDeformWidth = node->deformWidth;
            initialDeformThickness = node->deformThickness;
            initialHasCutFaceSettings = node->hasCutFaceSettings;
            initialCutFace = node->cutFace;
            initialCutFaceLinkedId = node->cutFaceLinkedId;
            break;
        }
    }

    QGroupBox* transformGroupBox = new QGroupBox(tr("Transform"));
    QVBoxLayout* transformLayout = new QVBoxLayout;

    m_radiusSpinBox = new QDoubleSpinBox;
    m_radiusSpinBox->setRange(0.001, 1.0);
    m_radiusSpinBox->setDecimals(3);
    m_radiusSpinBox->setSingleStep(0.005);
    m_radiusSpinBox->setValue(initialRadius);

    connect(m_radiusSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (nullptr == m_document)
            return;
        m_document->batchChangeBegin();
        for (const auto& nodeId : m_nodeIds)
            m_document->setNodeRadius(nodeId, static_cast<float>(value));
        m_document->batchChangeEnd();
        m_document->saveSnapshot();
    });

    QHBoxLayout* radiusRow = new QHBoxLayout;
    radiusRow->addWidget(new QLabel(tr("Radius")));
    radiusRow->addWidget(m_radiusSpinBox, 1);
    transformLayout->addLayout(radiusRow);

    if (m_nodeIds.size() == 1) {
        auto createCoordSpin = [](float value) {
            QDoubleSpinBox* spin = new QDoubleSpinBox;
            spin->setRange(-2.0, 4.0);
            spin->setDecimals(3);
            spin->setSingleStep(0.005);
            spin->setValue(value);
            return spin;
        };
        m_xSpinBox = createCoordSpin(initialX);
        m_ySpinBox = createCoordSpin(initialY);
        m_zSpinBox = createCoordSpin(initialZ);

        auto applyOrigin = [this]() {
            if (nullptr == m_document || m_nodeIds.empty() || !m_xSpinBox || !m_ySpinBox || !m_zSpinBox)
                return;
            m_document->setNodeOrigin(m_nodeIds.front(),
                static_cast<float>(m_xSpinBox->value()),
                static_cast<float>(m_ySpinBox->value()),
                static_cast<float>(m_zSpinBox->value()));
            m_document->saveSnapshot();
        };
        connect(m_xSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [applyOrigin](double) { applyOrigin(); });
        connect(m_ySpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [applyOrigin](double) { applyOrigin(); });
        connect(m_zSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [applyOrigin](double) { applyOrigin(); });

        QGridLayout* xyzGrid = new QGridLayout;
        xyzGrid->setContentsMargins(0, 0, 0, 0);
        xyzGrid->setSpacing(4);
        xyzGrid->addWidget(new QLabel("X"), 0, 0);
        xyzGrid->addWidget(m_xSpinBox, 0, 1);
        xyzGrid->addWidget(new QLabel("Y"), 1, 0);
        xyzGrid->addWidget(m_ySpinBox, 1, 1);
        xyzGrid->addWidget(new QLabel("Z"), 2, 0);
        xyzGrid->addWidget(m_zSpinBox, 2, 1);
        xyzGrid->setColumnStretch(1, 1);
        transformLayout->addLayout(xyzGrid);
    }

    transformGroupBox->setLayout(transformLayout);

    QComboBox* cutFaceComboBox = new QComboBox;
    m_cutFaceComboBox = cutFaceComboBox;
    cutFaceComboBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    cutFaceComboBox->setMinimumContentsLength(6);
    cutFaceComboBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    cutFaceComboBox->setIconSize(QSize(24, 24));
    cutFaceComboBox->addItem(tr("Inherit Part"), QString());
    int initialComboIndex = 0;

    for (int i = 0; i < (int)dust3d::CutFace::Count; ++i) {
        dust3d::CutFace cutFace = static_cast<dust3d::CutFace>(i);
        if (dust3d::CutFace::UserDefined == cutFace)
            continue;
        QString data = QString("preset:%1").arg(i);
        QIcon icon;
        if (const QImage* img = cutFacePreviewImage(cutFace))
            icon = QIcon(QPixmap::fromImage(*img));
        cutFaceComboBox->addItem(icon, QString::fromStdString(dust3d::CutFaceToString(cutFace)), data);
        if (initialHasCutFaceSettings && initialCutFace == cutFace)
            initialComboIndex = cutFaceComboBox->count() - 1;
    }

    if (nullptr != m_document) {
        int customIndex = 1;
        for (const auto& partIt : m_document->partMap) {
            const Document::Part& part = partIt.second;
            if (dust3d::PartTarget::CutFace != part.target)
                continue;
            const Document::Component* comp = m_document->findComponent(part.componentId);
            QString displayName;
            if (nullptr != comp && !comp->name.trimmed().isEmpty())
                displayName = comp->name;
            else if (!part.name.trimmed().isEmpty())
                displayName = part.name;
            else
                displayName = tr("Cut Face %1").arg(customIndex);
            ++customIndex;

            QIcon icon;
            if (nullptr != comp && !comp->previewPixmap.isNull())
                icon = QIcon(comp->previewPixmap);
            QString data = QString("custom:%1").arg(QString::fromStdString(part.id.toString()));
            cutFaceComboBox->addItem(icon, displayName, data);
            if (initialHasCutFaceSettings
                && dust3d::CutFace::UserDefined == initialCutFace
                && initialCutFaceLinkedId == part.id) {
                initialComboIndex = cutFaceComboBox->count() - 1;
            }
        }
    }

    {
        QSignalBlocker comboBlocker(cutFaceComboBox);
        cutFaceComboBox->setCurrentIndex(initialComboIndex);
    }

    connect(cutFaceComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, cutFaceComboBox](int index) {
        if (nullptr == m_document || index < 0)
            return;
        QString data = cutFaceComboBox->itemData(index).toString();
        m_document->batchChangeBegin();
        if (data.isEmpty()) {
            for (const auto& nodeId : m_nodeIds)
                m_document->clearNodeCutFaceSettings(nodeId);
        } else if (data.startsWith("preset:")) {
            bool ok = false;
            int cutFaceValue = data.mid(7).toInt(&ok);
            if (ok && cutFaceValue >= 0 && cutFaceValue < (int)dust3d::CutFace::Count) {
                dust3d::CutFace cutFace = static_cast<dust3d::CutFace>(cutFaceValue);
                for (const auto& nodeId : m_nodeIds)
                    m_document->setNodeCutFace(nodeId, cutFace);
            }
        } else if (data.startsWith("custom:")) {
            dust3d::Uuid linkedId(data.mid(7).toUtf8().constData());
            if (!linkedId.isNull()) {
                for (const auto& nodeId : m_nodeIds)
                    m_document->setNodeCutFaceLinkedId(nodeId, linkedId);
            }
        }
        m_document->batchChangeEnd();
        m_document->saveSnapshot();
    });

    QVBoxLayout* cutFaceLayout = new QVBoxLayout;
    cutFaceLayout->addWidget(cutFaceComboBox);

    QGroupBox* cutFaceGroupBox = new QGroupBox(tr("Cut Face"));
    cutFaceGroupBox->setLayout(cutFaceLayout);

    QSlider* rotationSlider = new QSlider(Qt::Horizontal);
    m_rotationSlider = rotationSlider;
    rotationSlider->setRange(-180, 180);
    rotationSlider->setMinimumWidth(70);
    rotationSlider->setValue(qRound(initialCutRotation * 180.0f));

    QDoubleSpinBox* rotationSpinBox = new QDoubleSpinBox;
    m_rotationSpinBox = rotationSpinBox;
    rotationSpinBox->setRange(-180.0, 180.0);
    rotationSpinBox->setDecimals(1);
    rotationSpinBox->setSingleStep(5.0);
    rotationSpinBox->setSuffix(tr("°"));
    rotationSpinBox->setValue(initialCutRotation * 180.0);

    QPushButton* rotationEraser = new QPushButton(Theme::awesome()->icon(fa::eraser), "");
    Theme::initIconButton(rotationEraser);
    rotationEraser->setToolTip(tr("Reset rotation to 0°"));

    QPushButton* rotationMinus90Button = new QPushButton(Theme::awesome()->icon(fa::rotateleft), "");
    Theme::initIconButton(rotationMinus90Button);
    rotationMinus90Button->setToolTip(tr("Set rotation to -90°"));

    QPushButton* rotationPlus90Button = new QPushButton(Theme::awesome()->icon(fa::rotateright), "");
    Theme::initIconButton(rotationPlus90Button);
    rotationPlus90Button->setToolTip(tr("Set rotation to +90°"));

    auto applyCutRotationDegrees = [this, rotationSlider, rotationSpinBox](double degrees) {
        degrees = std::clamp(degrees, -180.0, 180.0);
        {
            QSignalBlocker sliderBlocker(rotationSlider);
            rotationSlider->setValue(qRound(degrees));
        }
        {
            QSignalBlocker spinBlocker(rotationSpinBox);
            rotationSpinBox->setValue(degrees);
        }
        if (nullptr == m_document)
            return;
        float normalizedRotation = static_cast<float>(degrees / 180.0);
        m_document->batchChangeBegin();
        for (const auto& nodeId : m_nodeIds)
            m_document->setNodeCutRotation(nodeId, normalizedRotation);
        m_document->batchChangeEnd();
        m_document->saveSnapshot();
    };

    connect(rotationSlider, &QSlider::valueChanged, this, [applyCutRotationDegrees](int value) {
        applyCutRotationDegrees(static_cast<double>(value));
    });
    connect(rotationSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [applyCutRotationDegrees](double value) {
        applyCutRotationDegrees(value);
    });
    connect(rotationEraser, &QPushButton::clicked, this, [applyCutRotationDegrees]() {
        applyCutRotationDegrees(0.0);
    });
    connect(rotationMinus90Button, &QPushButton::clicked, this, [applyCutRotationDegrees]() {
        applyCutRotationDegrees(-90.0);
    });
    connect(rotationPlus90Button, &QPushButton::clicked, this, [applyCutRotationDegrees]() {
        applyCutRotationDegrees(90.0);
    });

    QHBoxLayout* rotationSliderRow = new QHBoxLayout;
    rotationSliderRow->addWidget(rotationEraser);
    rotationSliderRow->addWidget(rotationSlider, 1);

    QHBoxLayout* rotationSpinRow = new QHBoxLayout;
    rotationSpinRow->addWidget(rotationSpinBox, 1);
    rotationSpinRow->addWidget(rotationMinus90Button);
    rotationSpinRow->addWidget(rotationPlus90Button);

    QVBoxLayout* rotationLayout = new QVBoxLayout;
    rotationLayout->addLayout(rotationSliderRow);
    rotationLayout->addLayout(rotationSpinRow);

    QGroupBox* cutRotationGroupBox = new QGroupBox(tr("Cut Face Rotation"));
    cutRotationGroupBox->setLayout(rotationLayout);

    FloatNumberWidget* widthWidget = new FloatNumberWidget;
    m_widthWidget = widthWidget;
    widthWidget->setItemName(tr("Width"));
    widthWidget->setRange(0, 2);
    widthWidget->setValue(initialDeformWidth);

    FloatNumberWidget* thicknessWidget = new FloatNumberWidget;
    m_thicknessWidget = thicknessWidget;
    thicknessWidget->setItemName(tr("Thickness"));
    thicknessWidget->setRange(0, 2);
    thicknessWidget->setValue(initialDeformThickness);

    QPushButton* widthEraser = new QPushButton(Theme::awesome()->icon(fa::eraser), "");
    Theme::initIconButton(widthEraser);
    widthEraser->setToolTip(tr("Reset width to 1.00"));

    QPushButton* thicknessEraser = new QPushButton(Theme::awesome()->icon(fa::eraser), "");
    Theme::initIconButton(thicknessEraser);
    thicknessEraser->setToolTip(tr("Reset thickness to 1.00"));

    connect(widthWidget, &FloatNumberWidget::valueChanged, this, [this](float value) {
        if (nullptr == m_document)
            return;
        m_document->batchChangeBegin();
        for (const auto& nodeId : m_nodeIds)
            m_document->setNodeDeformWidth(nodeId, value);
        m_document->batchChangeEnd();
        m_document->saveSnapshot();
    });
    connect(thicknessWidget, &FloatNumberWidget::valueChanged, this, [this](float value) {
        if (nullptr == m_document)
            return;
        m_document->batchChangeBegin();
        for (const auto& nodeId : m_nodeIds)
            m_document->setNodeDeformThickness(nodeId, value);
        m_document->batchChangeEnd();
        m_document->saveSnapshot();
    });
    connect(widthEraser, &QPushButton::clicked, this, [widthWidget]() {
        widthWidget->setValue(1.0f);
    });
    connect(thicknessEraser, &QPushButton::clicked, this, [thicknessWidget]() {
        thicknessWidget->setValue(1.0f);
    });

    QHBoxLayout* widthLayout = new QHBoxLayout;
    widthLayout->addWidget(widthEraser);
    widthLayout->addWidget(widthWidget, 1);

    QHBoxLayout* thicknessLayout = new QHBoxLayout;
    thicknessLayout->addWidget(thicknessEraser);
    thicknessLayout->addWidget(thicknessWidget, 1);

    QVBoxLayout* deformLayout = new QVBoxLayout;
    deformLayout->addLayout(thicknessLayout);
    deformLayout->addLayout(widthLayout);

    QGroupBox* deformGroupBox = new QGroupBox(tr("Deform"));
    deformGroupBox->setLayout(deformLayout);

    QVBoxLayout* mainLayout = new QVBoxLayout;
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->addWidget(transformGroupBox);
    mainLayout->addWidget(cutFaceGroupBox);
    mainLayout->addWidget(cutRotationGroupBox);
    mainLayout->addWidget(deformGroupBox);

    setLayout(mainLayout);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

    if (nullptr != m_document) {
        connect(m_document, &Document::nodeRadiusChanged, this, [this](dust3d::Uuid) { syncFromDocument(); });
        connect(m_document, &Document::nodeOriginChanged, this, [this](dust3d::Uuid) { syncFromDocument(); });
        connect(m_document, &Document::nodeCutRotationChanged, this, [this](dust3d::Uuid) { syncFromDocument(); });
        connect(m_document, &Document::nodeCutFaceChanged, this, [this](dust3d::Uuid) { syncFromDocument(); });
        connect(m_document, &Document::nodeDeformWidthChanged, this, [this](dust3d::Uuid) { syncFromDocument(); });
        connect(m_document, &Document::nodeDeformThicknessChanged, this, [this](dust3d::Uuid) { syncFromDocument(); });
    }
}

void NodePropertyWidget::syncFromDocument()
{
    if (nullptr == m_document)
        return;

    const Document::Node* firstNode = nullptr;
    for (const auto& nodeId : m_nodeIds) {
        firstNode = m_document->findNode(nodeId);
        if (nullptr != firstNode)
            break;
    }
    if (nullptr == firstNode)
        return;

    if (m_radiusSpinBox) {
        QSignalBlocker blocker(m_radiusSpinBox);
        m_radiusSpinBox->setValue(firstNode->radius);
    }
    if (m_xSpinBox) {
        QSignalBlocker blocker(m_xSpinBox);
        m_xSpinBox->setValue(firstNode->getX());
    }
    if (m_ySpinBox) {
        QSignalBlocker blocker(m_ySpinBox);
        m_ySpinBox->setValue(firstNode->getY());
    }
    if (m_zSpinBox) {
        QSignalBlocker blocker(m_zSpinBox);
        m_zSpinBox->setValue(firstNode->getZ());
    }
    if (m_rotationSlider) {
        QSignalBlocker blocker(m_rotationSlider);
        m_rotationSlider->setValue(qRound(firstNode->cutRotation * 180.0f));
    }
    if (m_rotationSpinBox) {
        QSignalBlocker blocker(m_rotationSpinBox);
        m_rotationSpinBox->setValue(firstNode->cutRotation * 180.0);
    }
    if (m_widthWidget) {
        QSignalBlocker blocker(m_widthWidget);
        m_widthWidget->setValue(firstNode->deformWidth);
    }
    if (m_thicknessWidget) {
        QSignalBlocker blocker(m_thicknessWidget);
        m_thicknessWidget->setValue(firstNode->deformThickness);
    }
    if (m_cutFaceComboBox) {
        QSignalBlocker blocker(m_cutFaceComboBox);
        QString targetData;
        if (firstNode->hasCutFaceSettings) {
            if (dust3d::CutFace::UserDefined == firstNode->cutFace)
                targetData = QString("custom:%1").arg(QString::fromStdString(firstNode->cutFaceLinkedId.toString()));
            else
                targetData = QString("preset:%1").arg((int)firstNode->cutFace);
        }
        int matchedIndex = m_cutFaceComboBox->findData(targetData);
        if (matchedIndex >= 0)
            m_cutFaceComboBox->setCurrentIndex(matchedIndex);
    }
}
