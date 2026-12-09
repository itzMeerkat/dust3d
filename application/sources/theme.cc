#include "theme.h"
#include <QApplication>
#include <QFont>
#include <QFontMetrics>
#include <QPalette>
#include <QStyleFactory>

QColor Theme::white = Qt::white; //QColor(0xf7, 0xd9, 0xc8);
QColor Theme::red = QColor(0xfc, 0x66, 0x21);
QColor Theme::green = QColor(0xaa, 0xeb, 0xc4);
QColor Theme::blue = QColor(0x0d, 0xa9, 0xf1);
QColor Theme::black = QColor(25, 25, 25);
QColor Theme::gray = QColor(0x32, 0x32, 0x32);
QColor Theme::darkBackground = QColor(0x25, 0x25, 0x25);
QColor Theme::altDarkBackground = QColor(53, 53, 53);
QColor Theme::separator = QColor(0x4a, 0x4a, 0x4a);
QColor Theme::link = QColor(42, 130, 218);
QColor Theme::disabledIcon = QColor(0xcc, 0xcc, 0xcc);
QColor Theme::buttonDimmed = QColor(0x52, 0x52, 0x52);
QColor Theme::buttonDisabled = QColor(42, 42, 42);
QColor Theme::midGray = QColor(128, 128, 128);
float Theme::normalAlpha = 96.0 / 255;
float Theme::checkedAlpha = 1.0;
float Theme::edgeAlpha = 1.0;
float Theme::fillAlpha = 50.0 / 255;
int Theme::toolIconFontSize = 0;
int Theme::toolIconSize = 0;
int Theme::miniIconFontSize = 0;
int Theme::miniIconSize = 0;
int Theme::partPreviewImageSize = 0;
int Theme::sidebarPreferredWidth = 0;
int Theme::previewIconBorderSize = 0;
int Theme::previewIconMargin = 0;
int Theme::previewIconBorderRadius = 0;

void Theme::initialize()
{
    QApplication::setStyle(QStyleFactory::create("Fusion"));

    QPalette darkPalette;
    darkPalette.setColor(QPalette::Window, Theme::darkBackground);
    darkPalette.setColor(QPalette::WindowText, Theme::white);
    darkPalette.setColor(QPalette::Base, Theme::black);
    darkPalette.setColor(QPalette::AlternateBase, Theme::altDarkBackground);
    darkPalette.setColor(QPalette::Text, Theme::white);
    darkPalette.setColor(QPalette::Disabled, QPalette::Text, QColor(0x78, 0x78, 0x78));
    darkPalette.setColor(QPalette::Button, Theme::altDarkBackground);
    darkPalette.setColor(QPalette::ButtonText, Theme::white);
    darkPalette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x78, 0x78, 0x78));
    darkPalette.setColor(QPalette::BrightText, Theme::red);
    darkPalette.setColor(QPalette::Link, Theme::link);
    darkPalette.setColor(QPalette::Highlight, Theme::red);
    darkPalette.setColor(QPalette::HighlightedText, Theme::darkBackground);
    QApplication::setPalette(darkPalette);

    QFont font;
    font.setWeight(QFont::Normal);
    font.setBold(false);
#if defined(Q_OS_ANDROID)
    font.setPointSize(11);
#else
    font.setPointSize(10);
#endif
    QApplication::setFont(font);

    QFontMetrics fontMetrics(QApplication::font());
    Theme::toolIconFontSize = fontMetrics.height();
#if defined(Q_OS_ANDROID)
    Theme::toolIconSize = std::max(44, (int)(Theme::toolIconFontSize * 2.1));
    Theme::miniIconFontSize = (int)(Theme::toolIconFontSize * 0.85);
    Theme::miniIconSize = std::max(36, (int)(Theme::miniIconFontSize * 1.9));
#else
    Theme::toolIconSize = std::max(36, (int)(Theme::toolIconFontSize * 2.1));
    Theme::miniIconFontSize = (int)(Theme::toolIconFontSize * 0.85);
    Theme::miniIconSize = std::max(28, (int)(Theme::miniIconFontSize * 1.9));
#endif
    Theme::partPreviewImageSize = (Theme::miniIconSize * 2.5);
    Theme::sidebarPreferredWidth = Theme::partPreviewImageSize * 4.0;
    Theme::previewIconBorderSize = std::max(1, Theme::partPreviewImageSize / 20);
    Theme::previewIconMargin = std::max(1, Theme::previewIconBorderSize / 2);
    Theme::previewIconBorderRadius = std::max(4, Theme::partPreviewImageSize / 10);

    int checkboxSize = std::max(18, (int)(Theme::toolIconFontSize * 1.15));
    int checkboxRadius = std::max(4, Theme::toolIconFontSize / 4);

    QString globalStyle = QString(
        "QPushButton { min-height: 26px; padding: 4px 10px; border: 1px solid #484848; border-radius: 5px; background-color: %1; color: #ffffff; }"
        "QPushButton:hover { background-color: #424242; border-color: #5e5e5e; }"
        "QPushButton:pressed { background-color: #2c2c2c; }"
        "QPushButton:disabled { color: #787878; background-color: #2a2a2a; border-color: #353535; }"
        "ToolbarButton { border: none; padding: 0px; min-height: 0px; min-width: 0px; background: transparent; }"
        "QComboBox { qproperty-sizeAdjustPolicy: AdjustToMinimumContentsLengthWithIcon; min-height: 26px; padding: 3px 8px; border: 1px solid #444444; border-radius: 5px; background: %1; }"
        "QComboBox:hover { border-color: #666666; }"
        "QComboBox QAbstractItemView { min-width: 12em; background: #2b2b2b; border: 1px solid #454545; selection-background-color: %5; }"
        "QSpinBox, QDoubleSpinBox, QLineEdit { min-height: 26px; padding: 2px 6px; border: 1px solid #444444; border-radius: 5px; background: #191919; }"
        "QSlider::groove:horizontal { height: 6px; background: #3c3c3c; border-radius: 3px; }"
        "QSlider::handle:horizontal { width: 16px; height: 16px; margin: -5px 0; border-radius: 8px; background: %5; }"
        "QSlider::handle:horizontal:hover { background: #ff8040; }"
        "QCheckBox { spacing: 6px; min-height: 24px; }"
        "QCheckBox::indicator { width: %3px; height: %3px; border: 1px solid %2; border-radius: %4px; background-color: %1; }"
        "QCheckBox::indicator:checked { border: 1px solid %5; background-color: %1; image: url(:/resources/checkmark.svg); }"
        "QProgressBar { max-height: 4px; }"
        "QFrame#separatorLine { background-color: %6; min-height: 1px; max-height: 1px; border: none; }"
        "QDockWidget::title { background: #2d2d2d; padding: 5px 8px; border-bottom: 1px solid #3f3f3f; font-weight: 500; }"
        "QGroupBox { border: 1px solid #3c3c3c; border-radius: 6px; margin-top: 10px; padding: 10px 8px 8px 8px; }"
        "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 8px; padding: 0 4px; color: #cfcfcf; }"
        "QMenu { background-color: #2b2b2b; border: 1px solid #454545; padding: 4px 0; }"
        "QMenu::item { padding: 8px 22px; }"
        "QMenu::item:selected { background-color: #3e3e3e; color: #ffffff; }"
        "QMenu::separator { height: 1px; background: #3e3e3e; margin: 4px 8px; }"
        "QScrollBar:vertical { background: #222222; width: 10px; margin: 0; }"
        "QScrollBar::handle:vertical { background: #555555; min-height: 28px; border-radius: 5px; }"
        "QScrollBar::handle:vertical:hover { background: #777777; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar:horizontal { background: #222222; height: 10px; margin: 0; }"
        "QScrollBar::handle:horizontal { background: #555555; min-width: 28px; border-radius: 5px; }"
        "QScrollBar::handle:horizontal:hover { background: #777777; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }"
        "QSplitter::handle { background: #3a3a3a; width: 5px; height: 5px; }"
        "QSplitter::handle:hover { background: %5; }"
        "QStatusBar { background: #202020; border-top: 1px solid #383838; color: #cccccc; }"
        "QStatusBar::item { border: none; }"
        "QToolButton { border: 1px solid transparent; border-radius: 6px; padding: 6px 10px; min-height: 28px; background: transparent; color: #dddddd; }"
        "QToolButton:hover { background: #3d3d3d; }"
        "QToolButton:checked { background: #3a2b25; border: 1px solid %5; color: #ffffff; }"
        "QTabBar::tab { padding: 8px 6px; min-height: 26px; border: none; background: %1; }"
        "QTabBar::tab:selected { border-bottom: 2px solid %5; background: #2d2d2d; }")
                              .arg(Theme::altDarkBackground.name())
                              .arg(Theme::buttonDimmed.name())
                              .arg(checkboxSize)
                              .arg(checkboxRadius)
                              .arg(Theme::red.name())
                              .arg(Theme::separator.name());
    qApp->setStyleSheet(globalStyle);

    Theme::awesome();
}

QtAwesome* Theme::awesome()
{
    static QtAwesome* s_awesome = nullptr;
    if (nullptr == s_awesome) {
        s_awesome = new QtAwesome();
        s_awesome->initFontAwesome();
        s_awesome->setDefaultOption("color", Theme::white);
        s_awesome->setDefaultOption("color-disabled", Theme::disabledIcon);
        s_awesome->setDefaultOption("color-active", Theme::white);
        s_awesome->setDefaultOption("color-selected", Theme::white);
    }
    return s_awesome;
}

void Theme::initAwesomeButton(QPushButton* button)
{
    button->setFont(Theme::awesome()->font(Theme::toolIconFontSize));
    button->setFixedSize(Theme::toolIconSize, Theme::toolIconSize);
    button->setStyleSheet("QPushButton { padding: 0px; min-height: 0px; min-width: 0px; }");
    button->setFocusPolicy(Qt::NoFocus);
}

void Theme::initAwesomeLabel(QLabel* label)
{
    label->setFont(Theme::awesome()->font(Theme::toolIconFontSize));
    label->setStyleSheet("QLabel {color: " + Theme::white.name() + "}");
}

void Theme::initAwesomeMiniButton(QPushButton* button)
{
    button->setFont(Theme::awesome()->font(Theme::miniIconFontSize));
    button->setFixedSize(Theme::miniIconSize, Theme::miniIconSize);
    button->setFocusPolicy(Qt::NoFocus);
}

void Theme::updateAwesomeMiniButton(QPushButton* button, QChar icon, bool highlighted, bool enabled, bool unnormal)
{
    button->setText(icon);
    QColor color;
    bool needDesaturation = true;

    if (highlighted) {
        if (unnormal) {
            color = Theme::blue;
            needDesaturation = false;
        } else {
            color = Theme::white;
        }
    } else {
        color = Theme::buttonDimmed;
    }

    if (needDesaturation) {
        color = color.toHsv();
        color.setHsv(color.hue(), color.saturation() / 5, color.value() * 2 / 3);
        color = color.toRgb();
    }

    if (!enabled) {
        color = Theme::buttonDisabled;
    }

    button->setStyleSheet("QPushButton {border: none; background: none; padding: 0px; min-height: 0px; color: " + color.name() + ";}");
}

void Theme::initAwesomeToolButtonWithoutFont(QPushButton* button)
{
    button->setFixedSize(Theme::miniIconSize, Theme::miniIconSize);
    button->setStyleSheet("QPushButton { padding: 0px; min-height: 0px; min-width: 0px; }");
    button->setFocusPolicy(Qt::NoFocus);
}

void Theme::initAwesomeToolButton(QPushButton* button)
{
    button->setFont(Theme::awesome()->font(Theme::miniIconFontSize));
    Theme::initAwesomeToolButtonWithoutFont(button);
}

void Theme::initToolButton(QPushButton* button)
{
    QFont font = button->font();
    font.setWeight(QFont::Light);
    font.setBold(false);
    button->setFont(font);
    button->setFixedHeight(Theme::toolIconSize);
    button->setFocusPolicy(Qt::NoFocus);
}

void Theme::initCheckbox(QCheckBox* checkbox)
{
    QPalette palette = checkbox->palette();
#if QT_VERSION < 0x060000
    palette.setColor(QPalette::Background, Theme::white);
#endif
    checkbox->setPalette(palette);
}

void Theme::initIconButton(QPushButton* button)
{
    button->setFixedSize(Theme::toolIconSize, Theme::toolIconSize);
    int iconSide = std::max(16, (int)(Theme::toolIconSize * 0.55));
    button->setIconSize(QSize(iconSide, iconSide));
    button->setStyleSheet("QPushButton { padding: 0px; min-height: 0px; min-width: 0px; }");
}

void Theme::initLineEdit(QLineEdit* edit)
{
    edit->setStyleSheet("QLineEdit { background-color: " + Theme::black.name() + " }");
}
