#include "skeleton_graphics_node_item.h"
#include "theme.h"
#include <QPainter>
#include <algorithm>
#include <cmath>

SkeletonGraphicsNodeItem::SkeletonGraphicsNodeItem(Document::Profile profile)
    : m_profile(profile)
    , m_hovered(false)
    , m_checked(false)
    , m_markColor(Qt::transparent)
    , m_deactivated(false)
    , m_rotated(false)
{
    setData(0, "node");
    setRadius(32);
}

void SkeletonGraphicsNodeItem::setRotated(bool rotated)
{
    m_rotated = rotated;
}

QColor SkeletonGraphicsNodeItem::baseColor() const
{
    if (m_baseColor.isValid())
        return m_baseColor;
    switch (m_profile) {
    case Document::Profile::Main:
        return m_rotated ? Theme::blue : Theme::red;
    case Document::Profile::Side:
        return Theme::green;
    case Document::Profile::Unknown:
    default:
        return Qt::gray;
    }
}

void SkeletonGraphicsNodeItem::setBaseColor(const QColor& color)
{
    m_baseColor = color;
    updateAppearance();
}

void SkeletonGraphicsNodeItem::updateAppearance()
{
    QColor color = Qt::gray;

    if (!m_deactivated)
        color = baseColor();

    QColor penColor = color;
    penColor.setAlphaF((m_checked || m_hovered) ? Theme::checkedAlpha : Theme::normalAlpha);
    QPen pen(penColor);
    pen.setWidth(0);
    setPen(pen);

    QColor brushColor;
    Qt::BrushStyle style;
    if (m_markColor == Qt::transparent) {
        brushColor = color;
        brushColor.setAlphaF((m_checked || m_hovered) ? Theme::fillAlpha : 0);
        style = Qt::SolidPattern;
    } else {
        brushColor = m_markColor;
        brushColor.setAlphaF((m_checked || m_hovered) ? Theme::fillAlpha * 4 : Theme::fillAlpha * 1.5);
        style = Qt::Dense4Pattern;
    }
    if (m_checked)
        brushColor.setAlphaF(brushColor.alphaF() * 1.2);
    QBrush brush(brushColor);
    brush.setStyle(style);
    setBrush(brush);
}

void SkeletonGraphicsNodeItem::setOrigin(QPointF point)
{
    QPointF moveBy = point - origin();
    QRectF newRect = rect();
    newRect.adjust(moveBy.x(), moveBy.y(), moveBy.x(), moveBy.y());
    setRect(newRect);
    updateAppearance();
}

QPointF SkeletonGraphicsNodeItem::origin()
{
    return QPointF(rect().x() + rect().width() / 2,
        rect().y() + rect().height() / 2);
}

float SkeletonGraphicsNodeItem::radius()
{
    return rect().width() / 2;
}

void SkeletonGraphicsNodeItem::setRadius(float radius)
{
    if (radius < 1)
        radius = 1;
    QPointF oldOrigin = origin();
    setRect(oldOrigin.x() - radius, oldOrigin.y() - radius,
        radius * 2, radius * 2);
    updateAppearance();
}

void SkeletonGraphicsNodeItem::setMarkColor(QColor color)
{
    m_markColor = color;
    updateAppearance();
}

Document::Profile SkeletonGraphicsNodeItem::profile()
{
    return m_profile;
}

dust3d::Uuid SkeletonGraphicsNodeItem::id()
{
    return m_uuid;
}

void SkeletonGraphicsNodeItem::setId(dust3d::Uuid id)
{
    m_uuid = id;
}

void SkeletonGraphicsNodeItem::setHovered(bool hovered)
{
    m_hovered = hovered;
    updateAppearance();
}

void SkeletonGraphicsNodeItem::setChecked(bool checked)
{
    m_checked = checked;
    updateAppearance();
}

void SkeletonGraphicsNodeItem::setDeactivated(bool deactivated)
{
    m_deactivated = deactivated;
    updateAppearance();
}

bool SkeletonGraphicsNodeItem::deactivated()
{
    return m_deactivated;
}

bool SkeletonGraphicsNodeItem::checked()
{
    return m_checked;
}

bool SkeletonGraphicsNodeItem::hovered()
{
    return m_hovered;
}

void SkeletonGraphicsNodeItem::setCutRotation(float rotation)
{
    m_cutRotation = rotation;
    update();
}

QPointF SkeletonGraphicsNodeItem::rotationHandleTip() const
{
    QPointF center(rect().center().x() + pos().x(), rect().center().y() + pos().y());
    double r = rect().width() * 0.5;
    double angle = static_cast<double>(m_cutRotation) * M_PI - M_PI * 0.5;
    return QPointF(center.x() + r * std::cos(angle), center.y() + r * std::sin(angle));
}

void SkeletonGraphicsNodeItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget)
{
    QGraphicsEllipseItem::paint(painter, option, widget);
    if (m_deactivated)
        return;
    if (!m_checked && std::fabs(m_cutRotation) <= 1e-4f)
        return;

    QPointF center = origin();
    double r = static_cast<double>(radius());
    double angle = static_cast<double>(m_cutRotation) * M_PI - M_PI * 0.5;
    QPointF tip(center.x() + r * std::cos(angle), center.y() + r * std::sin(angle));

    QColor handleColor = m_checked ? QColor(255, 212, 82, 245) : QColor(255, 200, 70, 210);
    QPen tickPen(handleColor, m_checked ? 2.0 : 1.5);
    tickPen.setCosmetic(true);
    painter->save();
    painter->setPen(tickPen);
    painter->drawLine(center, tip);
    painter->setBrush(QBrush(handleColor));
    double dotRadius = m_checked ? std::clamp(r * 0.18, 2.5, 4.5) : std::clamp(r * 0.14, 1.5, 3.0);
    painter->drawEllipse(tip, dotRadius, dotRadius);

    if (m_checked && std::fabs(m_cutRotation) > 1e-4f) {
        QString label = QString("%1°").arg(qRound(m_cutRotation * 180.0f));
        QFont f = painter->font();
        f.setPointSize(8);
        f.setBold(true);
        painter->setFont(f);
        QFontMetrics fm(f);
        QRect textRect = fm.boundingRect(label);
        QPointF labelCenter = center + (tip - center) * 1.25;
        if (r < 14.0)
            labelCenter = tip + QPointF(12.0, -8.0);
        QRectF pill(labelCenter.x() - textRect.width() * 0.5 - 4.0,
            labelCenter.y() - textRect.height() * 0.5 - 2.0,
            textRect.width() + 8.0,
            textRect.height() + 4.0);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(24, 24, 24, 205));
        painter->drawRoundedRect(pill, 3.0, 3.0);
        painter->setPen(handleColor);
        painter->drawText(pill, Qt::AlignCenter, label);
    }
    painter->restore();
}