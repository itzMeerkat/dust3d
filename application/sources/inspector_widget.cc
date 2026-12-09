#include "inspector_widget.h"
#include "component_property_widget.h"
#include "document.h"
#include "node_property_widget.h"
#include "theme.h"
#include <QAbstractSpinBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QScroller>
#include <QTextEdit>
#include <QVBoxLayout>
#include <set>

InspectorWidget::InspectorWidget(Document* document, QWidget* parent)
    : QWidget(parent)
    , m_document(document)
{
    m_contentContainer = new QWidget;
    m_contentLayout = new QVBoxLayout(m_contentContainer);
    m_contentLayout->setContentsMargins(6, 6, 6, 6);
    m_contentLayout->setSpacing(8);

    m_scrollArea = new QScrollArea;
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setWidget(m_contentContainer);
    QScroller::grabGesture(m_scrollArea->viewport(), QScroller::TouchGesture);

    QVBoxLayout* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);
    outerLayout->addWidget(m_scrollArea);

    if (nullptr != m_document) {
        connect(m_document, &Document::cleanup, this, [this]() {
            m_selectedNodeIds.clear();
            m_selectedComponentIds.clear();
            refresh();
        });
        connect(m_document, &Document::nodeRemoved, this, [this](dust3d::Uuid nodeId) {
            auto it = std::find(m_selectedNodeIds.begin(), m_selectedNodeIds.end(), nodeId);
            if (it != m_selectedNodeIds.end()) {
                m_selectedNodeIds.erase(it);
                refresh();
            }
        });
        connect(m_document, &Document::componentRemoved, this, [this](dust3d::Uuid componentId) {
            auto it = std::find(m_selectedComponentIds.begin(), m_selectedComponentIds.end(), componentId);
            if (it != m_selectedComponentIds.end()) {
                m_selectedComponentIds.erase(it);
                refresh();
            }
        });
    }

    refresh();
}

void InspectorWidget::setSelectedNodes(const std::vector<dust3d::Uuid>& nodeIds)
{
    if (m_selectedNodeIds == nodeIds && !nodeIds.empty())
        return;
    m_selectedNodeIds = nodeIds;
    refresh();
}

void InspectorWidget::setSelectedComponents(const std::vector<dust3d::Uuid>& componentIds)
{
    if (m_selectedComponentIds == componentIds && m_selectedNodeIds.empty())
        return;
    m_selectedComponentIds = componentIds;
    if (m_selectedNodeIds.empty())
        refresh();
}

void InspectorWidget::clearContentLayout()
{
    while (QLayoutItem* item = m_contentLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
}

void InspectorWidget::applyNonFocusableChildren(QWidget* root)
{
    if (nullptr == root)
        return;
    for (QWidget* w : root->findChildren<QWidget*>()) {
        if (!qobject_cast<QLineEdit*>(w)
            && !qobject_cast<QTextEdit*>(w)
            && !qobject_cast<QAbstractSpinBox*>(w)) {
            w->setFocusPolicy(Qt::NoFocus);
        }
    }
}

void InspectorWidget::refresh()
{
    clearContentLayout();

    if (nullptr == m_document)
        return;

    // Filter out stale IDs that may no longer exist
    std::vector<dust3d::Uuid> validNodeIds;
    validNodeIds.reserve(m_selectedNodeIds.size());
    std::vector<dust3d::Uuid> nodeComponentIds;
    std::set<dust3d::Uuid> seenComponents;
    for (const auto& nodeId : m_selectedNodeIds) {
        const Document::Node* node = m_document->findNode(nodeId);
        if (nullptr == node)
            continue;
        validNodeIds.push_back(nodeId);
        const Document::Part* part = m_document->findPart(node->partId);
        if (nullptr != part && !part->componentId.isNull() && seenComponents.insert(part->componentId).second)
            nodeComponentIds.push_back(part->componentId);
    }

    if (!validNodeIds.empty()) {
        QLabel* nodeHeader = new QLabel(validNodeIds.size() == 1
                ? tr("Selected Node")
                : tr("Selected Nodes (%1)").arg(validNodeIds.size()));
        nodeHeader->setStyleSheet("QLabel { font-weight: 600; color: #f0f0f0; }");
        m_contentLayout->addWidget(nodeHeader);

        NodePropertyWidget* nodeProp = new NodePropertyWidget(m_document, validNodeIds);
        m_contentLayout->addWidget(nodeProp);

        if (!nodeComponentIds.empty()) {
            QFrame* line = new QFrame;
            line->setObjectName("separatorLine");
            m_contentLayout->addWidget(line);

            QLabel* partHeader = new QLabel(nodeComponentIds.size() == 1
                    ? tr("Parent Part Properties")
                    : tr("Parent Parts (%1)").arg(nodeComponentIds.size()));
            partHeader->setStyleSheet("QLabel { font-weight: 600; color: #f0f0f0; }");
            m_contentLayout->addWidget(partHeader);

            ComponentPropertyWidget* compProp = new ComponentPropertyWidget(m_document, nodeComponentIds);
            m_contentLayout->addWidget(compProp);
        }

        m_contentLayout->addStretch();
        applyNonFocusableChildren(m_contentContainer);
        return;
    }

    std::vector<dust3d::Uuid> validComponentIds;
    validComponentIds.reserve(m_selectedComponentIds.size());
    for (const auto& compId : m_selectedComponentIds) {
        if (nullptr != m_document->findComponent(compId))
            validComponentIds.push_back(compId);
    }

    if (!validComponentIds.empty()) {
        QLabel* partHeader = new QLabel(validComponentIds.size() == 1
                ? tr("Part / Component Properties")
                : tr("Selected Components (%1)").arg(validComponentIds.size()));
        partHeader->setStyleSheet("QLabel { font-weight: 600; color: #f0f0f0; }");
        m_contentLayout->addWidget(partHeader);

        ComponentPropertyWidget* compProp = new ComponentPropertyWidget(m_document, validComponentIds);
        m_contentLayout->addWidget(compProp);
        m_contentLayout->addStretch();
        applyNonFocusableChildren(m_contentContainer);
        return;
    }

    QLabel* emptyHint = new QLabel(tr("Select a node on the canvas or a part in Parts to inspect its properties."));
    emptyHint->setWordWrap(true);
    emptyHint->setAlignment(Qt::AlignCenter);
    emptyHint->setStyleSheet("QLabel { color: #8c8c8c; padding: 18px 8px; }");
    m_contentLayout->addWidget(emptyHint);
    m_contentLayout->addStretch();
    applyNonFocusableChildren(m_contentContainer);
}
