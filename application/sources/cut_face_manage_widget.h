#ifndef DUST3D_APPLICATION_CUT_FACE_MANAGE_WIDGET_H_
#define DUST3D_APPLICATION_CUT_FACE_MANAGE_WIDGET_H_

#include <QMenu>
#include <QWidget>
#include <dust3d/base/uuid.h>
#include <memory>

class Document;
class QListWidget;
class QListWidgetItem;
class QPushButton;

class CutFaceManageWidget : public QWidget {
    Q_OBJECT
public:
    explicit CutFaceManageWidget(Document* document, QWidget* parent = nullptr);
    dust3d::Uuid firstCutFacePartId() const;

public slots:
    void reloadList();

private:
    dust3d::Uuid selectedPartId() const;
    dust3d::Uuid selectedComponentId() const;
    void updateToolButtons();
    void renameItem(QListWidgetItem* item);

    Document* m_document = nullptr;
    QPushButton* m_newButton = nullptr;
    QPushButton* m_presetButton = nullptr;
    QPushButton* m_propertyButton = nullptr;
    QPushButton* m_deleteButton = nullptr;
    QListWidget* m_listWidget = nullptr;
    std::unique_ptr<QMenu> m_propertyMenu;
    bool m_isReloading = false;
};

#endif
