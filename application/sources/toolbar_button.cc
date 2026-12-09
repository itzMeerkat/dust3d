#include "toolbar_button.h"
#include "theme.h"
#include <QApplication>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <algorithm>

ToolbarButton::ToolbarButton(const QString& filename, QWidget* parent)
    : QPushButton(parent)
{
    int margin = Theme::toolIconSize / 5;
    m_iconSide = std::max(18, Theme::toolIconSize - margin * 2);

    setFixedSize(Theme::toolIconSize, Theme::toolIconSize);
    setIconSize(QSize(m_iconSide, m_iconSide));
    setFocusPolicy(Qt::NoFocus);

    if (!filename.isEmpty())
        setIcon(filename);
}

void ToolbarButton::setIcon(const QString& filename)
{
    if (filename.isEmpty()) {
        QPushButton::setIcon(QIcon());
        return;
    }

    QSvgRenderer renderer(filename);
    if (!renderer.isValid()) {
        QPushButton::setIcon(QIcon(filename));
        return;
    }
    renderer.setAspectRatioMode(Qt::KeepAspectRatio);

    qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    if (dpr < 1.0)
        dpr = 1.0;
    int pixelSide = qRound(m_iconSide * dpr);
    QPixmap pixmap(pixelSide, pixelSide);
    pixmap.fill(Qt::transparent);
    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&painter, QRectF(0, 0, pixelSide, pixelSide));
    }
    pixmap.setDevicePixelRatio(dpr);
    QPushButton::setIcon(QIcon(pixmap));
}
