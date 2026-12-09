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
    float initialCutRotation = 0.0f;
    float initialDeformWidth = 1.0f;
    float initialDeformThickness = 1.0f;
    bool initialHasCutFaceSettings = false;
    dust3d::CutFace initialCutFace = dust3d::CutFace::Quad;
    dust3d::Uuid initialCutFaceLinkedId;
    for (const auto& nodeId : m_nodeIds) {
        const Document::Node* node = m_document ? m_document->findNode(nodeId) : nullptr;
        if (nullptr != node) {
            initialCutRotation = node->cutRotation;
            initialDeformWidth = node->deformWidth;
            initialDeformThickness = node->deformThickness;
            initialHasCutFaceSettings = node->hasCutFaceSettings;
            initialCutFace = node->cutFace;
            initialCutFaceLinkedId = node->cutFaceLinkedId;
            break;
        }
    }

    QComboBox* cutFaceComboBox = new QComboBox;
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
    rotationSlider->setRange(-180, 180);
    rotationSlider->setFixedWidth(Theme::sidebarPreferredWidth * 0.6);
    rotationSlider->setValue(qRound(initialCutRotation * 180.0f));

    QDoubleSpinBox* rotationSpinBox = new QDoubleSpinBox;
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

    QHBoxLayout* rotationLayout = new QHBoxLayout;
    rotationLayout->addWidget(rotationEraser);
    rotationLayout->addWidget(rotationSlider);
    rotationLayout->addWidget(rotationSpinBox);
    rotationLayout->addWidget(rotationMinus90Button);
    rotationLayout->addWidget(rotationPlus90Button);

    QGroupBox* cutRotationGroupBox = new QGroupBox(tr("Cut Face Rotation"));
    cutRotationGroupBox->setLayout(rotationLayout);

    FloatNumberWidget* widthWidget = new FloatNumberWidget;
    widthWidget->setItemName(tr("Width"));
    widthWidget->setRange(0, 2);
    widthWidget->setValue(initialDeformWidth);

    FloatNumberWidget* thicknessWidget = new FloatNumberWidget;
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
    widthLayout->addWidget(widthWidget);

    QHBoxLayout* thicknessLayout = new QHBoxLayout;
    thicknessLayout->addWidget(thicknessEraser);
    thicknessLayout->addWidget(thicknessWidget);

    QVBoxLayout* deformLayout = new QVBoxLayout;
    deformLayout->addLayout(thicknessLayout);
    deformLayout->addLayout(widthLayout);

    QGroupBox* deformGroupBox = new QGroupBox(tr("Deform"));
    deformGroupBox->setLayout(deformLayout);

    QVBoxLayout* mainLayout = new QVBoxLayout;
    mainLayout->addWidget(cutFaceGroupBox);
    mainLayout->addWidget(cutRotationGroupBox);
    mainLayout->addWidget(deformGroupBox);
    mainLayout->setSizeConstraint(QLayout::SetFixedSize);

    setLayout(mainLayout);
    setFixedSize(minimumSizeHint());
}
