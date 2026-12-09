#include "cut_face_manage_widget.h"
#include "component_property_widget.h"
#include "document.h"
#include "theme.h"
#include <QHBoxLayout>
#include <QInputDialog>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QWidgetAction>

CutFaceManageWidget::CutFaceManageWidget(Document* document, QWidget* parent)
    : QWidget(parent)
    , m_document(document)
{
    QHBoxLayout* toolsLayout = new QHBoxLayout;
    toolsLayout->setSpacing(4);
    toolsLayout->setContentsMargins(4, 2, 4, 2);

    auto createButton = [](const QIcon& icon, const QString& tooltip) {
        QPushButton* button = new QPushButton(icon, "");
        Theme::initIconButton(button);
        button->setToolTip(tooltip);
        return button;
    };

    m_newButton = createButton(Theme::awesome()->icon(fa::plus), tr("Create blank Cut Face"));
    m_presetButton = createButton(Theme::awesome()->icon(fa::objectgroup), tr("Create Cut Face from Preset Shape"));
    m_propertyButton = createButton(Theme::awesome()->icon(fa::sliders), tr("Configure Cut Face properties"));
    m_deleteButton = createButton(Theme::awesome()->icon(fa::trash), tr("Delete selected Cut Face"));

    toolsLayout->addWidget(m_newButton);
    toolsLayout->addWidget(m_presetButton);
    toolsLayout->addStretch();
    toolsLayout->addWidget(m_propertyButton);
    toolsLayout->addWidget(m_deleteButton);

    QWidget* toolsWidget = new QWidget;
    toolsWidget->setObjectName("cutFaceTools");
    toolsWidget->setStyleSheet("QWidget#cutFaceTools {background: qlineargradient( x1:0 y1:0, x2:1 y2:0, stop:0 transparent, stop:0.5 " + Theme::black.name() + ", stop:1 transparent);}");
    toolsWidget->setLayout(toolsLayout);

    m_listWidget = new QListWidget;
    m_listWidget->setIconSize(QSize(48, 48));
    m_listWidget->setSpacing(2);
    m_listWidget->setSelectionMode(QAbstractItemView::SingleSelection);

    connect(m_newButton, &QPushButton::clicked, this, [this]() {
        if (nullptr == m_document)
            return;
        m_document->createNewCutFacePart();
        m_document->setEditMode(Document::EditMode::Add);
    });

    connect(m_presetButton, &QPushButton::clicked, this, [this]() {
        if (nullptr == m_document)
            return;
        QMenu menu(this);
        struct PresetItem {
            QString label;
            int sides;
        };
        const PresetItem presets[] = {
            { tr("Triangle (3 pts)"), 3 },
            { tr("Quad (4 pts)"), 4 },
            { tr("Hexagon (6 pts)"), 6 },
            { tr("Octagon (8 pts)"), 8 },
        };
        for (const auto& preset : presets) {
            QAction* act = menu.addAction(preset.label);
            connect(act, &QAction::triggered, this, [this, preset]() {
                m_document->createNewCutFacePartFromPreset(QString(), preset.sides);
                m_document->setEditMode(Document::EditMode::Select);
            });
        }
        menu.exec(QCursor::pos());
    });

    connect(m_propertyButton, &QPushButton::clicked, this, [this]() {
        dust3d::Uuid componentId = selectedComponentId();
        if (componentId.isNull() || nullptr == m_document)
            return;
        std::vector<dust3d::Uuid> componentIds = { componentId };
        auto* propertyWidget = new ComponentPropertyWidget(m_document, componentIds);
        m_propertyMenu.reset(new QMenu(this->parentWidget()));
        QWidgetAction* widgetAction = new QWidgetAction(m_propertyMenu.get());
        widgetAction->setDefaultWidget(propertyWidget);
        m_propertyMenu->addAction(widgetAction);

        int x = mapToGlobal(QPoint(0, 0)).x();
        if (x <= 0)
            x = QCursor::pos().x();
        m_propertyMenu->popup(QPoint(x - propertyWidget->width(), QCursor::pos().y()));
    });

    connect(m_deleteButton, &QPushButton::clicked, this, [this]() {
        dust3d::Uuid componentId = selectedComponentId();
        if (componentId.isNull() || nullptr == m_document)
            return;
        m_document->removeComponent(componentId);
        m_document->saveSnapshot();
    });

    connect(m_listWidget, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* current, QListWidgetItem*) {
        if (m_isReloading || nullptr == m_document)
            return;
        if (nullptr == current) {
            updateToolButtons();
            return;
        }
        dust3d::Uuid partId(current->data(Qt::UserRole).toString().toUtf8().constData());
        m_document->setCutFaceEditMode(true, partId);
        updateToolButtons();
    });

    connect(m_listWidget, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (m_isReloading || nullptr == m_document || nullptr == item)
            return;
        dust3d::Uuid partId(item->data(Qt::UserRole).toString().toUtf8().constData());
        m_document->setCutFaceEditMode(true, partId);
        updateToolButtons();
    });

    connect(m_listWidget, &QListWidget::itemDoubleClicked, this, &CutFaceManageWidget::renameItem);

    connect(m_document, &Document::partAdded, this, &CutFaceManageWidget::reloadList);
    connect(m_document, &Document::partRemoved, this, &CutFaceManageWidget::reloadList);
    connect(m_document, &Document::partTargetChanged, this, &CutFaceManageWidget::reloadList);
    connect(m_document, &Document::partXmirrorStateChanged, this, &CutFaceManageWidget::reloadList);
    connect(m_document, &Document::componentNameChanged, this, &CutFaceManageWidget::reloadList);
    connect(m_document, &Document::componentPreviewPixmapChanged, this, &CutFaceManageWidget::reloadList);
    connect(m_document, &Document::cutFaceEditModeChanged, this, &CutFaceManageWidget::reloadList);
    connect(m_document, &Document::cleanup, this, &CutFaceManageWidget::reloadList);

    QVBoxLayout* mainLayout = new QVBoxLayout;
    mainLayout->addWidget(toolsWidget);
    mainLayout->addWidget(m_listWidget);
    setLayout(mainLayout);

    reloadList();
}

dust3d::Uuid CutFaceManageWidget::firstCutFacePartId() const
{
    if (nullptr == m_document)
        return dust3d::Uuid();
    for (const auto& partEntry : m_document->partMap) {
        if (dust3d::PartTarget::CutFace == partEntry.second.target)
            return partEntry.first;
    }
    return dust3d::Uuid();
}

dust3d::Uuid CutFaceManageWidget::selectedPartId() const
{
    if (nullptr == m_listWidget)
        return dust3d::Uuid();
    QListWidgetItem* item = m_listWidget->currentItem();
    if (nullptr == item)
        return dust3d::Uuid();
    return dust3d::Uuid(item->data(Qt::UserRole).toString().toUtf8().constData());
}

dust3d::Uuid CutFaceManageWidget::selectedComponentId() const
{
    if (nullptr == m_listWidget)
        return dust3d::Uuid();
    QListWidgetItem* item = m_listWidget->currentItem();
    if (nullptr == item)
        return dust3d::Uuid();
    return dust3d::Uuid(item->data(Qt::UserRole + 1).toString().toUtf8().constData());
}

void CutFaceManageWidget::reloadList()
{
    if (nullptr == m_document || nullptr == m_listWidget)
        return;

    m_isReloading = true;
    QSignalBlocker listBlocker(m_listWidget);

    dust3d::Uuid activePartId = m_document->editingCutFacePartId();
    if (activePartId.isNull())
        activePartId = selectedPartId();

    m_listWidget->clear();

    QListWidgetItem* itemToSelect = nullptr;
    int fallbackIndex = 1;
    for (const auto& partEntry : m_document->partMap) {
        const Document::Part& part = partEntry.second;
        if (dust3d::PartTarget::CutFace != part.target)
            continue;

        const Document::Component* component = m_document->findComponent(part.componentId);
        QString displayName;
        if (nullptr != component && !component->name.trimmed().isEmpty())
            displayName = component->name;
        else if (!part.name.trimmed().isEmpty())
            displayName = part.name;
        else
            displayName = tr("Cut Face %1").arg(fallbackIndex);
        ++fallbackIndex;

        QStringList tags;
        if (part.xMirrored)
            tags << tr("Mirror X");
        tags << tr("%1 nodes").arg(part.nodeIds.size());
        QString itemText = displayName + "\n" + tags.join("  •  ");

        QListWidgetItem* item = new QListWidgetItem(itemText);
        if (nullptr != component && !component->previewPixmap.isNull())
            item->setIcon(QIcon(component->previewPixmap));
        item->setData(Qt::UserRole, QString::fromStdString(part.id.toString()));
        item->setData(Qt::UserRole + 1, QString::fromStdString(part.componentId.toString()));
        item->setToolTip(tr("Click to edit in 2D Cut Face mode; double-click to rename"));
        m_listWidget->addItem(item);

        if (part.id == activePartId)
            itemToSelect = item;
    }

    if (nullptr != itemToSelect)
        m_listWidget->setCurrentItem(itemToSelect);

    m_isReloading = false;
    updateToolButtons();
}

void CutFaceManageWidget::updateToolButtons()
{
    dust3d::Uuid partId = selectedPartId();
    const Document::Part* part = (nullptr != m_document && !partId.isNull()) ? m_document->findPart(partId) : nullptr;
    bool hasSelection = (nullptr != part);

    m_propertyButton->setEnabled(hasSelection && !selectedComponentId().isNull());
    m_deleteButton->setEnabled(hasSelection && !selectedComponentId().isNull());
}

void CutFaceManageWidget::renameItem(QListWidgetItem* item)
{
    if (nullptr == item || nullptr == m_document)
        return;
    dust3d::Uuid componentId(item->data(Qt::UserRole + 1).toString().toUtf8().constData());
    const Document::Component* component = m_document->findComponent(componentId);
    if (nullptr == component)
        return;
    bool ok = false;
    QString newName = QInputDialog::getText(this, tr("Rename Cut Face"),
        tr("Name:"), QLineEdit::Normal, component->name, &ok);
    if (ok && !newName.trimmed().isEmpty()) {
        m_document->renameComponent(componentId, newName.trimmed());
        m_document->saveSnapshot();
    }
}
