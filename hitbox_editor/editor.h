#ifndef EDITOR_H
#define EDITOR_H

#include "hitbox.h"

#include <QMainWindow>
#include <QPixmap>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <stack>

class QGraphicsView;
class QGraphicsPixmapItem;
class QComboBox;
class QListWidget;
class QAction;
class QMenu;
class QStatusBar;

class Editor : public QMainWindow {
    Q_OBJECT
public:
    Editor(QWidget *p=nullptr);

protected:
    void resizeEvent(QResizeEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *obj,QEvent *ev) override;
    void keyPressEvent(QKeyEvent *e) override;

private slots:
    void onOpen();
    void onSave();
    void onLoad();
    void onImport();
    void onHitboxSelected(int r);

private:
    void reloadData(QJsonObject& root, QString &jsonPath);
    void rememberFolder(const QString &dir);
    void loadJson(QString path);            // open+load a hitbox doc (Load menu + Recent Files); by value: reloadData wants QString&
    void rememberFile(const QString &path); // prepend to recent list, persist, rebuild menu
    void rebuildRecentMenu();
    void applyGridSize();
    void commitGridSizes();
    void commitGridSize(QComboBox *box, QStringList &list, const QString &key);
    void rememberGridSize(QComboBox *box, QStringList &list, const QString &key);
    void checkGridFits();
    QRect snapToGrid(const QRect &rect);
    void updateStatus();
    void updateTitle();
    void rebuildSceneHitboxes();
    HitboxItem* selectedHitboxItem();
    void clearSelection();
    void updateHitboxList();
    void updateRefList();
    void updateHitboxesFromScene();
    void deleteSelectedHitbox();
    void onSceneContextMenu(const QPoint &pos);
    void onListContextMenu(const QPoint &pos);
    void selectListItemForSceneItem(HitboxItem *hb);
    void promoteToReferenceBox(HitboxItem *hb);
    void showRefBoxMenu(int idx, const QPoint &globalPos);   // shared by scene + reference list
    bool askRefBox(RefBox &rb);   // name+color dialog; false = cancelled
    bool confirmDiscard();        // false = user aborts to keep editing

    struct State { QList<HitboxDef> hitboxes; };
    std::stack<State> undoStack, redoStack;

    void pushUndoState();
    void pushRedoClear();
    void undo();
    void redo();
    void reloadScene();

    QGraphicsView *view;
    GridScene *scene;
    QGraphicsPixmapItem *currentPixmapItem=nullptr;
    QPixmap currentPixmap;
    QList<HitboxDef> hitboxes;
    HitboxItem *creatingRect=nullptr;
    QPointF startPos;
    QComboBox *typeCombo;
    QListWidget *hbList;
    QListWidget *refList;
    QAction *showHitboxesAct=nullptr;
    QStatusBar *status;
    QPoint currPos;
    QString imagePath;
    QString lastOpenedFolder;
    QStringList recentFiles;   // JSON documents, most recent first, max kMaxRecent
    QMenu *recentMenu = nullptr;
    QComboBox *gridSizeComboH;
    QComboBox *gridSizeComboV;
    QStringList customGridW;
    QStringList customGridH;
    QList<RefBox> refBoxes;   // ponytail: not undoable, unlike hitboxes
    bool dirty = false;
    void setDirty(bool d){ dirty = d; updateTitle(); }
};

#endif // EDITOR_H
