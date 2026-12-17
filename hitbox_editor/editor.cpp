#include "editor.h"

#include <algorithm>
#include <QDebug>
#include <QCloseEvent>
#include <QFileDialog>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QIcon>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QMenuBar>
#include <QActionGroup>
#include <QIntValidator>
#include <QPushButton>
#include <QStatusBar>
#include <QGraphicsPixmapItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QWidget>

static const int kMaxCustomGrid = 4;   // remembered typed sizes per axis
static const int kMaxRecent = 16;      // remembered recent JSON documents

// Grid sizes must be positive multiples of 8 - the minor grid and hitbox snap are both 8px.
// Ties round up; anything under 8 (including a blank field) becomes 8.
static int roundGrid(int v) { return qMax(8, (v + 4) / 8 * 8); }

// Drops anything unusable from a remembered list (legacy settings, hand-edited files).
static QStringList validSizes(const QStringList &in)
{
    QStringList out;
    for (const QString &v : in)
        if (v.toInt() > 0 && v.toInt() % 8 == 0 && !out.contains(v)) out << v;
    while (out.size() > kMaxCustomGrid) out.removeLast();
    return out;
}

// Reusable x/y/w/h dialog: coords >= 0 and multiples of 8, w/h > 0. false = cancelled/invalid.
static bool askRect(QWidget *parent, QRect &rect)
{
    for (;;) {
        QDialog dlg(parent);
        dlg.setWindowTitle("Resize");
        QLineEdit *xEdit = new QLineEdit(QString::number(rect.x()));
        QLineEdit *yEdit = new QLineEdit(QString::number(rect.y()));
        QLineEdit *wEdit = new QLineEdit(QString::number(rect.width()));
        QLineEdit *hEdit = new QLineEdit(QString::number(rect.height()));
        for (QLineEdit *e : {xEdit, yEdit, wEdit, hEdit})
            e->setValidator(new QIntValidator(0, 1000000, &dlg));
        QFormLayout *form = new QFormLayout;
        form->addRow("X:", xEdit);
        form->addRow("Y:", yEdit);
        form->addRow("Width:", wEdit);
        form->addRow("Height:", hEdit);
        QVBoxLayout *v = new QVBoxLayout(&dlg);
        v->addLayout(form);
        QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        v->addWidget(bb);
        QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

        if (dlg.exec() != QDialog::Accepted) return false;

        const QRect r(xEdit->text().toInt(), yEdit->text().toInt(),
                      wEdit->text().toInt(), hEdit->text().toInt());
        if (r.x() % 8 || r.y() % 8 || r.width() % 8 || r.height() % 8 || r.width() <= 0 || r.height() <= 0) {
            QMessageBox::warning(parent, "Invalid Size",
                "Coordinates must be multiples of 8 (>= 0).\nWidth and height must be positive multiples of 8.");
            continue;   // let the user fix the fields
        }
        rect = r;
        return true;
    }
}

static QColor bgColorNamed(const QString &name)
{
    if (name == "White") return QColor(255, 255, 255);
    if (name == "Light Gray") return QColor(200, 200, 200);
    if (name == "Dark Cyan") return QColor(0, 139, 139);
    return QColor(40, 40, 40);   // Dark Gray, and fallback
}

Editor::Editor(QWidget *p):QMainWindow(p){
    lastOpenedFolder = QSettings().value("lastFolder", QDir::homePath()).toString();

    // drop remembered files that no longer exist
    recentFiles = QSettings().value("recentFiles").toStringList();
    recentFiles.erase(std::remove_if(recentFiles.begin(), recentFiles.end(),
        [](const QString &p){ return !QFile::exists(p); }), recentFiles.end());

    scene=new GridScene(this);
    view=new QGraphicsView(scene,this);
    view->setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    view->setDragMode(QGraphicsView::RubberBandDrag);
    view->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);

    QWidget *central=new QWidget;
    QVBoxLayout *layout=new QVBoxLayout(central);
    QHBoxLayout *tools=new QHBoxLayout;

    QPushButton *zoomInBtn=new QPushButton("Zoom +");
    QPushButton *zoomOutBtn=new QPushButton("Zoom -");
    QLabel *typeLbl=new QLabel("Type:");
    typeCombo=new QComboBox;
    for (int t = MainBox; t <= AnchorBox; ++t) {
        QPixmap swatch(16, 16);
        swatch.fill(typeColor((HitboxType)t));
        typeCombo->addItem(QIcon(swatch), typeName((HitboxType)t));
    }

    tools->addWidget(zoomInBtn); tools->addWidget(zoomOutBtn);
    tools->addSpacing(20);
    tools->addWidget(typeLbl); tools->addWidget(typeCombo);
    tools->addStretch();

    // File menu (replaces the old Open/Save/Load/Import buttons)
    QMenu *fileMenu = menuBar()->addMenu("File");
    fileMenu->menuAction()->setStatusTip("File operations");
    fileMenu->addAction("Open Image", QKeySequence::Open, this, &Editor::onOpen)
        ->setStatusTip("Open an image and load its hitbox JSON");
    fileMenu->addAction("Load", this, &Editor::onLoad)
        ->setStatusTip("Load hitboxes from a JSON file");
    fileMenu->addAction("Save", QKeySequence::Save, this, &Editor::onSave)
        ->setStatusTip("Save hitboxes to a JSON file");
    fileMenu->addAction("Change Image", this, &Editor::onImport)
        ->setStatusTip("Copy hitboxes from another image's JSON into the current image");
    recentMenu = fileMenu->addMenu("Recent Files");
    recentMenu->menuAction()->setStatusTip("Recently opened hitbox JSON files");
    rebuildRecentMenu();
    fileMenu->addSeparator();
    fileMenu->addAction("Exit", QKeySequence::Quit, this, [this]{ close(); })
        ->setStatusTip("Close the editor (asks to save unsaved changes)");

    hbList=new QListWidget;
    hbList->setMinimumHeight(100);
    hbList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(hbList, &QWidget::customContextMenuRequested, this, &Editor::onListContextMenu);
    connect(hbList,&QListWidget::currentRowChanged,this,&Editor::onHitboxSelected);
    QPushButton *deleteAllBtn = new QPushButton("Delete All");
    connect(deleteAllBtn, &QPushButton::clicked, this, [this]{
        if (hitboxes.isEmpty()) return;
        pushUndoState();
        for (auto *it : scene->items())
            if (auto hb = dynamic_cast<HitboxItem*>(it)) { scene->removeItem(it); delete hb; }
        hitboxes.clear();
        updateHitboxList();
        pushRedoClear();
    });

    QWidget *hbPane = new QWidget;
    QVBoxLayout *hbPaneLayout = new QVBoxLayout(hbPane);
    hbPaneLayout->setContentsMargins(0, 0, 0, 0);
    hbPaneLayout->addWidget(hbList);
    hbPaneLayout->addWidget(deleteAllBtn);
    QDockWidget *hitDock = new QDockWidget("Hitbox List", this);
    hitDock->setWidget(hbPane);
    addDockWidget(Qt::BottomDockWidgetArea, hitDock);

    refList = new QListWidget;
    refList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(refList, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos){
        QListWidgetItem *row = refList->itemAt(pos);
        if (!row) return;
        const int i = refList->row(row);
        if (i >= 0 && i < refBoxes.size())
            showRefBoxMenu(i, refList->viewport()->mapToGlobal(pos));
    });
    QDockWidget *refDock = new QDockWidget("References", this);
    refDock->setWidget(refList);
    // both docks along the bottom, side by side
    addDockWidget(Qt::BottomDockWidgetArea, hitDock);
    splitDockWidget(hitDock, refDock, Qt::Horizontal);

    layout->addLayout(tools);
    layout->addWidget(view,1);

    setCentralWidget(central);

    status=new QStatusBar(this);
    setStatusBar(status);
    status->showMessage("Ready");

    connect(zoomInBtn,&QPushButton::clicked,this,[this]{view->scale(1.25,1.25); updateStatus();});
    connect(zoomOutBtn,&QPushButton::clicked,this,[this]{view->scale(0.8,0.8); updateStatus();});

    view->viewport()->installEventFilter(this);
    view->setFocusPolicy(Qt::StrongFocus);

    view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(view, &QWidget::customContextMenuRequested,
            this, &Editor::onSceneContextMenu);

    // show/hide hitbox list dock; toolbar checkbox and dock stay in sync
    QCheckBox *showListCheck = new QCheckBox("Show Hitbox List");
    showListCheck->setChecked(true); // visible by default
    tools->addWidget(showListCheck);
    connect(showListCheck, &QCheckBox::toggled, hitDock, &QDockWidget::setVisible);
    connect(hitDock, &QDockWidget::visibilityChanged, showListCheck, &QCheckBox::setChecked);


    // Major grid size selector: presets from the list, or type any size (e.g. 104 x 96).
    // The last 4 custom sizes per axis are kept in the dropdown for reuse.
    customGridW = validSizes(QSettings().value("customGridW").toStringList());
    customGridH = validSizes(QSettings().value("customGridH").toStringList());

    gridSizeComboH = new QComboBox();
    gridSizeComboH->addItems(customGridW + sizes);
    gridSizeComboH->setCurrentText("64");
    gridSizeComboH->setEditable(true);
    gridSizeComboH->setInsertPolicy(QComboBox::NoInsert);
    gridSizeComboH->setValidator(new QIntValidator(1, 4096, gridSizeComboH));
    tools->addWidget(new QLabel("Grid:"));
    tools->addWidget(gridSizeComboH);

    gridSizeComboV = new QComboBox();
    gridSizeComboV->addItems(customGridH + sizes);
    gridSizeComboV->setCurrentText("64");
    gridSizeComboV->setEditable(true);
    gridSizeComboV->setInsertPolicy(QComboBox::NoInsert);
    gridSizeComboV->setValidator(new QIntValidator(1, 4096, gridSizeComboV));
    tools->addWidget(gridSizeComboV);


    // Background color selector
    QComboBox *bgColorCombo = new QComboBox();
    for (const QString &name : {QString("White"), QString("Dark Gray"), QString("Light Gray"), QString("Dark Cyan")}) {
        QPixmap swatch(16, 16);
        swatch.fill(bgColorNamed(name));
        bgColorCombo->addItem(QIcon(swatch), name);
    }
    tools->addWidget(new QLabel("Background:"));
    tools->addWidget(bgColorCombo);

    connect(gridSizeComboH, &QComboBox::currentTextChanged, this, &Editor::applyGridSize);
    connect(gridSizeComboV, &QComboBox::currentTextChanged, this, &Editor::applyGridSize);
    // Only commit a typed size when editing ends, so half-typed "1"/"10" are neither applied nor remembered.
    connect(gridSizeComboH->lineEdit(), &QLineEdit::editingFinished, this, &Editor::commitGridSizes);
    connect(gridSizeComboV->lineEdit(), &QLineEdit::editingFinished, this, &Editor::commitGridSizes);


    connect(bgColorCombo, &QComboBox::currentTextChanged, this, [this](const QString &text) {
        if (!scene) return;
        scene->setBackgroundColor(bgColorNamed(text));
    });

    // View menu
    QMenu *viewMenu = menuBar()->addMenu("View");
    viewMenu->menuAction()->setStatusTip("View options");
    viewMenu->addAction("Zoom +", QKeySequence::ZoomIn, this, [this]{ view->scale(1.25,1.25); updateStatus(); })
        ->setStatusTip("Zoom in");
    viewMenu->addAction("Zoom -", QKeySequence::ZoomOut, this, [this]{ view->scale(0.8,0.8); updateStatus(); })
        ->setStatusTip("Zoom out");
    viewMenu->addAction("Fit to View", [this]{
        if (currentPixmapItem) { view->fitInView(currentPixmapItem, Qt::KeepAspectRatio); updateStatus(); }
    })->setStatusTip("Fit the image to the view");

    QMenu *bgMenu = viewMenu->addMenu("Background Color");
    bgMenu->menuAction()->setStatusTip("Canvas background color");
    QActionGroup *bgGroup = new QActionGroup(this);
    for (const QString &name : {QString("White"), QString("Dark Gray"), QString("Light Gray"), QString("Dark Cyan")}) {
        QPixmap swatch(16, 16);
        swatch.fill(bgColorNamed(name));
        QAction *a = bgMenu->addAction(QIcon(swatch), name);
        a->setCheckable(true);
        a->setStatusTip("Set canvas background to " + name);
        bgGroup->addAction(a);
        connect(a, &QAction::triggered, this, [bgColorCombo, name]{ bgColorCombo->setCurrentText(name); });
    }
    // keep combo and menu checks in sync, both directions
    connect(bgColorCombo, &QComboBox::currentTextChanged, this, [bgGroup](const QString &text){
        for (QAction *a : bgGroup->actions()) a->setChecked(a->text() == text);
    });
    for (QAction *a : bgGroup->actions()) a->setChecked(a->text() == bgColorCombo->currentText());

    showHitboxesAct = viewMenu->addAction("Show Hitboxes");
    showHitboxesAct->setCheckable(true);
    showHitboxesAct->setStatusTip("Show or hide hitbox rectangles");
    showHitboxesAct->setChecked(true);
    connect(showHitboxesAct, &QAction::toggled, this, [this](bool on){
        for (auto *it : scene->items()) if (dynamic_cast<HitboxItem*>(it)) it->setVisible(on);
    });
    QAction *showRefsAct = viewMenu->addAction("Show References");
    showRefsAct->setCheckable(true);
    showRefsAct->setStatusTip("Show or hide reference boxes");
    showRefsAct->setChecked(true);
    connect(showRefsAct, &QAction::toggled, scene, &GridScene::setShowRefBoxes);

    viewMenu->addSeparator();
    QAction *hitToggle = hitDock->toggleViewAction();
    hitToggle->setStatusTip("Show or hide the hitbox list");
    viewMenu->addAction(hitToggle);
    QAction *refToggle = refDock->toggleViewAction();
    refToggle->setStatusTip("Show or hide the references list");
    viewMenu->addAction(refToggle);

    // Help menu
    QMenu *helpMenu = menuBar()->addMenu("Help");
    helpMenu->menuAction()->setStatusTip("Help");
    helpMenu->addAction("About", [this]{
        QMessageBox::about(this, "About Qt Hitbox Editor",
            "<b>Qt Hitbox Editor</b><br><br>"
            "Open a sprite sheet and define custom hitboxes per frame.<br>"
            "Hitboxes snap to an 8px grid; the frame size is configurable "
            "per axis and saved with the data.");
    })->setStatusTip("About this application");
    helpMenu->addAction("About Qt", [this]{ QMessageBox::aboutQt(this); })
        ->setStatusTip("About Qt");
}

void Editor::resizeEvent(QResizeEvent *e) {
    QMainWindow::resizeEvent(e);
    if(currentPixmapItem) view->fitInView(currentPixmapItem,Qt::KeepAspectRatio);
}

bool Editor::eventFilter(QObject *obj,QEvent *ev) {
    if(obj==view->viewport()){
        if(!currentPixmapItem) return false;
        switch(ev->type()){
        case QEvent::MouseButtonPress:{
            clearSelection();

            QMouseEvent *me=static_cast<QMouseEvent*>(ev);
            if(me->button()==Qt::LeftButton){
                startPos=view->mapToScene(me->pos());
                QRectF r(startPos,startPos);
                HitboxType t=(HitboxType)typeCombo->currentIndex();
                creatingRect=new HitboxItem(r,t); creatingRect->setVisible(showHitboxesAct->isChecked()); scene->addItem(creatingRect); creatingRect->setSelected(true);
                return true;
            }
            break;
        }
        case QEvent::MouseMove:{
            QMouseEvent *me=static_cast<QMouseEvent*>(ev);
            QRectF r(startPos,view->mapToScene(me->pos()));
            currPos = view->mapToScene(me->pos()).toPoint();
            if(creatingRect){
                creatingRect->setRect(r.normalized()); return true;
            }

            updateStatus();
            break;
        }
        case QEvent::Wheel:{
            if (creatingRect) break;
            QWheelEvent *we=static_cast<QWheelEvent*>(ev);
            qreal s=view->transform().m11();
            if ((we->angleDelta().y() > 0 && s > 20) || (we->angleDelta().y() < 0 && s < 0.1)) break;
            view->scale(we->angleDelta().y() > 0 ? 1.25 : 0.8,
                        we->angleDelta().y() > 0 ? 1.25 : 0.8);
            updateStatus();
            return true;
        }
        case QEvent::MouseButtonRelease:{
            if(creatingRect){
                pushUndoState();
                HitboxDef def;
                def.rect=creatingRect->rect().toRect();
                def.type=creatingRect->boxType;
                QRect snapRect = snapToGrid(def.rect);
                if (snapRect != def.rect) {
                    creatingRect->setRect(snapRect.toRectF());
                    def.rect = snapRect;
                }
                if (def.rect.width() && def.rect.height()) {
                    // don't add empty hitbox
                    hitboxes.append(def);
                    updateHitboxList();
                    pushRedoClear();
                    // select last item in list
                    hbList->setCurrentRow(hbList->count() - 1);
                } else {
                    // Remove from scene
                    scene->removeItem(creatingRect);

                    // Delete the object
                    delete creatingRect;
                }
                creatingRect=nullptr;
                return true;
            }
            break;
        }
        default: break;
        }
    }
    return QMainWindow::eventFilter(obj,ev);
}

void Editor::keyPressEvent(QKeyEvent *e) {
    if(e->key()==Qt::Key_Delete){ deleteSelectedHitbox(); return; }
    if(e->matches(QKeySequence::Undo)){ undo(); return; }
    if(e->matches(QKeySequence::Redo)){ redo(); return; }
    if(auto hb=selectedHitboxItem()){
        QPointF move(0,0);
        if(e->key()==Qt::Key_Left) move.setX(-GRID);
        if(e->key()==Qt::Key_Right) move.setX(GRID);
        if(e->key()==Qt::Key_Up) move.setY(-GRID);
        if(e->key()==Qt::Key_Down) move.setY(GRID);
        if(move!=QPointF(0,0)){
            pushUndoState();
            hb->moveBy(move.x(),move.y());
            pushRedoClear();
            updateHitboxesFromScene();
            updateHitboxList();
        }
    }
}

void Editor::closeEvent(QCloseEvent *e){
    // single choke point: menu Exit, window X and quit-on-last-window all land here
    if (confirmDiscard()) e->accept(); else e->ignore();
}

bool Editor::confirmDiscard()
{
    if (!dirty) return true;
    const auto ret = QMessageBox::warning(this, "Unsaved Changes",
        "There are unsaved changes. What do you want to do?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (ret == QMessageBox::Cancel) return false;
    if (ret == QMessageBox::Save) {
        onSave();
        return !dirty;   // cancelled the file dialog -> stay put
    }
    return true;
}

void Editor::updateTitle(){
    const QString name = imagePath.isEmpty()
        ? QString("Qt Hitbox Editor")
        : QFileInfo(imagePath).fileName() + " - Qt Hitbox Editor";
    setWindowTitle(dirty ? "*" + name : name);
}

void Editor::onOpen(){
    if (!confirmDiscard()) return;
    QString filePath=QFileDialog::getOpenFileName(this,"Open Image", lastOpenedFolder,"Images (*.png *.jpg *.bmp)");
    if(filePath.isEmpty())return;
    scene->clear(); hitboxes.clear(); currentPixmapItem=nullptr;
    refBoxes.clear(); scene->setReferenceBoxes(refBoxes); updateRefList();
    currentPixmap=QPixmap(filePath);
    if(currentPixmap.isNull())return;
    imagePath = filePath;
    currentPixmapItem=scene->addPixmap(currentPixmap);
    view->fitInView(currentPixmapItem,Qt::KeepAspectRatio);
    updateHitboxList();
    pushUndoState();
    pushRedoClear();
    updateTitle();
    rememberFolder(QFileInfo(imagePath).dir().path());

    QFileInfo info(filePath);
    QString jsonPath = info.path() + "/" + info.completeBaseName() + ".json";
    QFile file(jsonPath);

    if (file.exists()) {
        if (file.open(QIODevice::ReadOnly)) {
            QByteArray data = file.readAll();
            file.close();

            QJsonDocument doc = QJsonDocument::fromJson(data);
            if (doc.isObject()) {
                QJsonObject root = doc.object();
                reloadData(root, jsonPath);
                rememberFile(jsonPath);
            }
        } else {
            QMessageBox::warning(this, "Warning", "Cannot open " + jsonPath + " for reading.");
        }
    }
    checkGridFits();   // no sibling json: the grid is still whatever it was before
    setDirty(false);     // the loaded image+json is the new clean baseline
}

void Editor::onSave(){
    QString jsonPath = "hitboxes.json";
    if (!imagePath.isEmpty()) {
        QFileInfo info(imagePath);
        jsonPath = info.path() + "/" + info.baseName() + ".json";
    }

    QString f=QFileDialog::getSaveFileName(this,"Save",jsonPath,"JSON (*.json)");
    if(f.isEmpty())return;
    if (!f.endsWith(".json"))
        f += ".json";
    QJsonArray arr;
    for(const HitboxDef &hb:hitboxes){
        QJsonObject o; o["x"]=hb.rect.x(); o["y"]=hb.rect.y(); o["w"]=hb.rect.width(); o["h"]=hb.rect.height(); o["type"]=(int)hb.type; arr.append(o);
    }
    QJsonObject root{{"imagePath",imagePath},{"hitboxes",arr}};
    QJsonArray refs;
    for (const RefBox &rb : refBoxes) {
        QJsonObject o;
        o["x"]=rb.rect.x(); o["y"]=rb.rect.y(); o["w"]=rb.rect.width(); o["h"]=rb.rect.height();
        o["color"]=rb.color.name(QColor::HexArgb); o["name"]=rb.name;
        refs.append(o);
    }
    root["referenceBoxes"] = refs;
    commitGridSizes();   // guarantees both sizes below are positive multiples of 8
    int frameWidth = gridSizeComboH->currentText().toInt();
    int frameHeight = gridSizeComboV->currentText().toInt();
    checkGridFits();
    root["frame"] = QJsonObject{
        {"width", frameWidth},
        {"height", frameHeight },
        {"cols", currentPixmap.width() / frameWidth}
    };

    QFile file(f);
    if(file.open(QIODevice::WriteOnly)){
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        setDirty(false);
    }
    rememberFolder(QFileInfo(f).dir().path());
}

void Editor::onLoad(){
    if (!confirmDiscard()) return;
    QString f=QFileDialog::getOpenFileName(this,"Load", lastOpenedFolder,"JSON (*.json)");
    if(f.isEmpty())
        return;
    loadJson(f);
}

// Single entry point for opening a hitbox document (Load menu + Recent Files).
void Editor::loadJson(QString path)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return;
    QJsonDocument doc=QJsonDocument::fromJson(file.readAll());
    QJsonObject root=doc.object();
    QString imgPath=root["imagePath"].toString();
    QPixmap pix(imgPath);
    if (pix.isNull()) {   // stale/foreign path in the JSON: ask for the real file
        QDir dir = imgPath.isEmpty() ? QDir(lastOpenedFolder) : QFileInfo(imgPath).absoluteDir();
        QString picked = QFileDialog::getOpenFileName(this,
            "Find image for " + QFileInfo(path).fileName(),
            dir.exists() ? dir.path() : lastOpenedFolder,
            "Images (*.png *.jpg *.bmp)");
        if (picked.isEmpty()) return;                 // cancelled: keep the current image
        pix = QPixmap(picked);
        if (pix.isNull()) { QMessageBox::warning(this, "Load Failed", "Cannot load image:\n" + picked); return; }
        imgPath = picked;
    }
    currentPixmap = pix;
    imagePath = imgPath;
    updateTitle();
    scene->clear();
    hitboxes.clear();
    currentPixmapItem=scene->addPixmap(currentPixmap);

    reloadData(root, path);

    view->fitInView(currentPixmapItem,Qt::KeepAspectRatio);
    pushUndoState();
    pushRedoClear();
    setDirty(false);   // freshly loaded data matches its file
    rememberFolder(QFileInfo(path).dir().path());
    rememberFile(path);
}

void Editor::onImport()
{
    if (!currentPixmapItem || currentPixmapItem->pixmap().isNull()) {
        QMessageBox::warning(this, "No Image", "You must load an image before importing hitboxes.");
        return;
    }

    QString importImagePath = QFileDialog::getOpenFileName(
        this,
        "Select Image to Import Hitboxes From",
        lastOpenedFolder,
        "Images (*.png *.jpg *.bmp)"
        );

    if (importImagePath.isEmpty())
        return;

    rememberFolder(QFileInfo(importImagePath).dir().path());
    QFileInfo info(importImagePath);
    QString jsonPath = info.path() + "/" + info.completeBaseName() + ".json";

    QFile file(jsonPath);
    if (!file.exists()) {
        QMessageBox::warning(this, "Import Error", "No hitbox JSON found for:\n" + jsonPath);
        return;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Import Error", "Cannot open " + jsonPath);
        return;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        QMessageBox::warning(this, "Import Error", "Invalid JSON format in:\n" + jsonPath);
        return;
    }

    QJsonObject root = doc.object();
    if (!root.contains("hitboxes") || !root["hitboxes"].isArray()) {
        QMessageBox::warning(this, "Import Error", "JSON file has no hitbox data.");
        return;
    }

    hitboxes.clear();
    scene->clear();
    currentPixmapItem=scene->addPixmap(currentPixmap);
    view->fitInView(currentPixmapItem,Qt::KeepAspectRatio);

    reloadData(root, jsonPath);
    pushUndoState();
    pushRedoClear();
    statusBar()->showMessage("Imported hitboxes from " + info.fileName(), 3000);
}

void Editor::onHitboxSelected(int r){
    QList<QGraphicsItem*> all=scene->items();
    for(auto *it:all){
        if(auto hb=dynamic_cast<HitboxItem*>(it))
            hb->setSelected(false);
    }
    if(r>=0 && r<hitboxes.size()){
        HitboxDef &hb=hitboxes[r];
        for(auto *it:all){
            if(auto hbi=dynamic_cast<HitboxItem*>(it)){
                if(hbi->rect().toRect()==hb.rect){
                   hbi->setSelected(true); view->centerOn(hbi); break;
                }
            }
        }
    }
    updateStatus();
}

void Editor::applyGridSize()
{
    if (!scene) return;
    scene->setMajorGrid(gridSizeComboH->currentText().toInt(), gridSizeComboV->currentText().toInt());
    checkGridFits();
}

void Editor::commitGridSizes()
{
    commitGridSize(gridSizeComboH, customGridW, "customGridW");
    commitGridSize(gridSizeComboV, customGridH, "customGridH");
    applyGridSize();
}

void Editor::commitGridSize(QComboBox *box, QStringList &list, const QString &key)
{
    const int raw = box->currentText().toInt();
    const int v = roundGrid(raw);
    if (v != raw) {
        box->setCurrentText(QString::number(v));   // fires currentTextChanged -> applyGridSize
        status->showMessage(QString("Grid %1 is not a positive multiple of 8 - using %2").arg(raw).arg(v), 5000);
    }
    rememberGridSize(box, list, key);
}

// Keeps the last kMaxCustomGrid typed sizes per axis, most recent first, in the dropdown and QSettings.
void Editor::rememberGridSize(QComboBox *box, QStringList &list, const QString &key)
{
    const QString value = box->currentText();
    if (value.isEmpty() || value.toInt() % 8) return;   // only valid sizes are remembered
    if (sizes.contains(value) || list.contains(value)) return;
    list.prepend(value);
    while (list.size() > kMaxCustomGrid) list.removeLast();
    QSettings().setValue(key, list);
    box->blockSignals(true);
    box->clear();
    box->addItems(list + sizes);
    box->setCurrentText(value);
    box->blockSignals(false);
}

void Editor::checkGridFits()
{
    const int w = gridSizeComboH->currentText().toInt();
    const int h = gridSizeComboV->currentText().toInt();
    if (currentPixmap.isNull() || w <= 0 || h <= 0) return;
    if (currentPixmap.width() % w || currentPixmap.height() % h)
        status->showMessage(QString("Warning: image %1x%2 is not divisible by grid %3x%4 - frame columns will be wrong")
            .arg(currentPixmap.width()).arg(currentPixmap.height()).arg(w).arg(h));
}

void Editor::rememberFolder(const QString &dir)
{
    lastOpenedFolder = dir;
    QSettings().setValue("lastFolder", dir);
}

// Keeps the last kMaxRecent opened JSON documents, most recent first, in QSettings.
void Editor::rememberFile(const QString &path)
{
    recentFiles.removeAll(path);
    recentFiles.prepend(path);
    while (recentFiles.size() > kMaxRecent) recentFiles.removeLast();
    QSettings().setValue("recentFiles", recentFiles);
    rebuildRecentMenu();
}

void Editor::rebuildRecentMenu()
{
    recentMenu->clear();
    for (const QString &p : recentFiles) {
        QAction *a = recentMenu->addAction(QFileInfo(p).fileName());
        a->setStatusTip(p);   // hovering an entry shows its full path in the status bar
        connect(a, &QAction::triggered, this, [this, p]{
            if (!confirmDiscard()) return;
            loadJson(p);
        });
    }
    recentMenu->setEnabled(!recentFiles.isEmpty());
}

void Editor::reloadData(QJsonObject& root, QString &jsonPath)
{
    if (root.contains("hitboxes") && root["hitboxes"].isArray()) {
        hitboxes.clear();
        QJsonArray arr = root["hitboxes"].toArray();
        for (const QJsonValue &v : arr) {
            QJsonObject o = v.toObject();
            HitboxDef hb;
            hb.rect = QRect(o["x"].toInt(), o["y"].toInt(), o["w"].toInt(), o["h"].toInt());
            hb.type = static_cast<HitboxType>(o["type"].toInt());
            hitboxes.append(hb);
        }
        rebuildSceneHitboxes();
        updateHitboxList();
        statusBar()->showMessage("Loaded hitboxes from " + jsonPath, 3000);
    }
    refBoxes.clear();
    if (root.contains("referenceBoxes") && root["referenceBoxes"].isArray())
        for (const QJsonValue &v : root["referenceBoxes"].toArray()) {
            const QJsonObject o = v.toObject();
            refBoxes.append(RefBox{QRect(o["x"].toInt(), o["y"].toInt(), o["w"].toInt(), o["h"].toInt()),
                                   QColor(o["color"].toString()), o["name"].toString()});
        }
    scene->setReferenceBoxes(refBoxes);
    updateRefList();
    if (root.contains("frame")) {
        const QJsonObject frame = root["frame"].toObject();
        const int w = frame["width"].toInt();
        const int h = frame["height"].toInt();
        if (w > 0 && h > 0) {
            gridSizeComboH->setCurrentText(QString::number(w));
            gridSizeComboV->setCurrentText(QString::number(h));
            commitGridSizes();   // rounds to a multiple of 8, applies the grid, remembers the sizes
        }
    }
    checkGridFits();
}

QRect Editor::snapToGrid(const QRect &rect) {
    QRect tmp(GRID *  (rect.left() / GRID),
              GRID *  (rect.top() / GRID),
              GRID *  (rect.width() / GRID),
              GRID *  (rect.height() / GRID));
    if (rect.left() % GRID >= GRID/2) {
        tmp.setLeft(tmp.left() + GRID);
        tmp.setRight(tmp.right() + GRID);
    }
    if (rect.top() % GRID >= GRID/2) {
        tmp.setTop(tmp.top() +GRID);
        tmp.setBottom(tmp.bottom() +GRID);
    }
    if (rect.width() % GRID >= GRID/2) {
        tmp.setWidth(tmp.width() + GRID);
    }
    if (rect.height() % GRID >= GRID/2) {
        tmp.setHeight(tmp.height() +GRID);
    }
    return tmp;
}

void Editor::updateStatus(){
    qreal scale=view->transform().m11();
    QString msg=QString("Zoom: %1%  ").arg((int)(scale*100));
    if(auto hb=selectedHitboxItem()){
        QRectF r=hb->rect().translated(hb->pos());
        msg+=QString("Selected: (%1,%2,%3,%4) ").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
    }
    msg += QString(" [%1, %2]").arg(currPos.x()).arg(currPos.y());
    status->showMessage(msg);
}

void Editor::rebuildSceneHitboxes(){
    if(!currentPixmapItem) return;
    for(const HitboxDef &hb:hitboxes){
        HitboxItem *it=new HitboxItem(hb.rect,hb.type);
        it->setVisible(showHitboxesAct->isChecked());
        scene->addItem(it);
    }
}

HitboxItem* Editor::selectedHitboxItem(){
    for(auto *it:scene->selectedItems()){
        if(auto hb=dynamic_cast<HitboxItem*>(it)) return hb;
    }
    return nullptr;
}

void Editor::clearSelection(){
    for(auto *it:scene->selectedItems()){
        it->setSelected(false);
    }
    hbList->setCurrentRow(-1);
}

void Editor::updateHitboxList(){
    hbList->clear();
    for(const HitboxDef &hb:hitboxes){
        QString s=QString("[%1,%2,%3,%4] - %5").arg(hb.rect.x()).arg(hb.rect.y()).arg(hb.rect.width()).arg(hb.rect.height()).arg(typeName(hb.type));
        QListWidgetItem *it=new QListWidgetItem(s); it->setBackground(typeColor(hb.type).lighter()); hbList->addItem(it);
    }
    updateStatus();
}

void Editor::updateRefList(){
    refList->clear();
    for (const RefBox &rb : refBoxes) {
        QPixmap swatch(16, 16);
        swatch.fill(rb.color);
        refList->addItem(new QListWidgetItem(QIcon(swatch),
            QString("%1 [%2,%3,%4,%5]").arg(rb.name).arg(rb.rect.x()).arg(rb.rect.y())
                                       .arg(rb.rect.width()).arg(rb.rect.height())));
    }
}

void Editor::updateHitboxesFromScene(){
    hitboxes.clear();
    for(auto *it:scene->items()){
        if(auto hb=dynamic_cast<HitboxItem*>(it)){
            HitboxDef d; QRectF r=hb->rect().translated(hb->pos());
            d.rect=r.toRect(); d.type=hb->boxType; hitboxes.append(d);
        }
    }
}

void Editor::deleteSelectedHitbox(){
    if(auto hb=selectedHitboxItem()){
        pushUndoState();
        scene->removeItem(hb);
        delete hb;
        updateHitboxesFromScene();
        updateHitboxList();
        pushRedoClear();
    }
}

void Editor::onSceneContextMenu(const QPoint &pos)
{
    // Map viewport coordinates to scene coordinates
    QPointF scenePos = view->mapToScene(pos);

    // Get the item under cursor (optional: multiple selection)
    QGraphicsItem *item = scene->itemAt(scenePos, view->transform());

    clearSelection();
    if (!item || item == currentPixmapItem) {
        // No hitbox under the cursor: reference boxes aren't scene items,
        // so hit-test by cell-relative position (they repeat in every cell).
        const int cw = scene->majorW(), ch = scene->majorH();
        const int rx = ((static_cast<int>(scenePos.x()) % cw) + cw) % cw;
        const int ry = ((static_cast<int>(scenePos.y()) % ch) + ch) % ch;
        int idx = -1;
        for (int i = refBoxes.size() - 1; i >= 0; --i)   // last drawn = on top
            if (refBoxes[i].rect.contains(rx, ry)) { idx = i; break; }
        if (idx < 0) return;
        showRefBoxMenu(idx, view->viewport()->mapToGlobal(pos));
        return;
    }
    selectListItemForSceneItem(static_cast<HitboxItem*>(item));

    QMenu menu(this);

    QAction *deleteAction = menu.addAction("Delete Hitbox");
    QAction *resizeAction = menu.addAction("Resize");
    QAction *promoteAction = menu.addAction("Promote to Reference Box");
    QMenu *typeMenu = menu.addMenu("Change Type");
    if (auto hb = dynamic_cast<HitboxItem*>(item)) {
        for (int t = MainBox; t <= AnchorBox; ++t) {
            QPixmap swatch(16, 16);
            swatch.fill(typeColor((HitboxType)t));
            QAction *a = typeMenu->addAction(QIcon(swatch), typeName((HitboxType)t));
            a->setEnabled(t != hb->boxType);
            a->setData(t);
        }
        connect(typeMenu, &QMenu::triggered, this, [this, hb](QAction *a) {
            hb->boxType = static_cast<HitboxType>(a->data().toInt());
            hb->updateColor();
            updateHitboxesFromScene();
            updateHitboxList();
        });
    }
    QAction *selected = menu.exec(view->viewport()->mapToGlobal(pos));
    if (!selected) return;

    if (selected == deleteAction && item) {
        scene->removeItem(item);
        delete item;
        updateHitboxesFromScene();
        updateHitboxList();
    } else if (selected == resizeAction) {
        if (auto hb = dynamic_cast<HitboxItem*>(item)) {
            QRect r = hb->rect().translated(hb->pos()).toRect();
            if (askRect(this, r)) {
                pushUndoState();
                hb->setPos(0, 0);
                hb->setRect(r);
                updateHitboxesFromScene();
                updateHitboxList();
                pushRedoClear();
            }
        }
    } else if (selected == promoteAction) {
        if (auto hb = dynamic_cast<HitboxItem*>(item)) promoteToReferenceBox(hb);
    }
}

void Editor::selectListItemForSceneItem(HitboxItem *hb)
{
    if (!hb) return;
    QRect rect = hb->rect().translated(hb->pos()).toRect();
    for (int i = 0; i < hitboxes.size(); ++i) {
        const HitboxDef &def = hitboxes[i];
        if (def.rect == rect && def.type == hb->boxType) {
            hbList->setCurrentRow(i);
            return;
        }
    }
}

bool Editor::askRefBox(RefBox &rb)
{
    QDialog dlg(this);
    dlg.setWindowTitle("Reference Box");
    QLineEdit *nameEdit = new QLineEdit(rb.name);
    QColor color = rb.color;
    QPushButton *colorBtn = new QPushButton;
    auto paintSwatch = [colorBtn, &color]{
        QPixmap px(48, 16);
        px.fill(color);
        colorBtn->setIcon(QIcon(px));
        colorBtn->setIconSize(px.size());
    };
    paintSwatch();
    connect(colorBtn, &QPushButton::clicked, &dlg, [&]{
        QColor c = QColorDialog::getColor(color, &dlg, "Reference Box Color");
        if (c.isValid()) { color = c; paintSwatch(); }
    });

    QFormLayout *form = new QFormLayout;
    form->addRow("Name:", nameEdit);
    form->addRow("Color:", colorBtn);
    QVBoxLayout *v = new QVBoxLayout(&dlg);
    v->addLayout(form);
    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    v->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    nameEdit->setFocus();
    nameEdit->selectAll();

    if (dlg.exec() != QDialog::Accepted) return false;
    rb.name = nameEdit->text();
    rb.color = color;
    return true;
}

void Editor::promoteToReferenceBox(HitboxItem *hb)
{
    const QRect abs = hb->rect().translated(hb->pos()).toRect();
    const int cw = scene->majorW(), ch = scene->majorH();
    // absolute -> relative to the containing cell's top-left (floor-mod keeps negatives in range)
    QRect rel(((abs.x() % cw) + cw) % cw, ((abs.y() % ch) + ch) % ch, abs.width(), abs.height());

    RefBox rb{rel, QColor(255, 255, 0), "reference"};
    if (!askRefBox(rb)) return;

    pushUndoState();
    scene->removeItem(hb);
    delete hb;
    updateHitboxesFromScene();
    updateHitboxList();
    pushRedoClear();

    refBoxes.append(rb);
    scene->setReferenceBoxes(refBoxes);
    updateRefList();
}

void Editor::onListContextMenu(const QPoint &pos)
{
    QListWidgetItem *row = hbList->itemAt(pos);
    if (!row) return;
    const int r = hbList->row(row);
    if (r < 0 || r >= hitboxes.size()) return;

    QMenu menu(this);
    QAction *deleteAction = menu.addAction("Delete");
    QAction *listResizeAction = menu.addAction("Resize");
    QMenu *typeMenu = menu.addMenu("Change Type");
    for (int t = MainBox; t <= AnchorBox; ++t) {
        QPixmap swatch(16, 16);
        swatch.fill(typeColor((HitboxType)t));
        QAction *a = typeMenu->addAction(QIcon(swatch), typeName((HitboxType)t));
        a->setEnabled(t != hitboxes[r].type);
        a->setData(t);
    }
    connect(typeMenu, &QMenu::triggered, this, [this, r](QAction *a) {
        pushUndoState();
        hitboxes[r].type = static_cast<HitboxType>(a->data().toInt());
        reloadScene();
        pushRedoClear();
    });

    QAction *sel = menu.exec(hbList->viewport()->mapToGlobal(pos));
    if (sel == deleteAction) {
        pushUndoState();
        hitboxes.removeAt(r);
        reloadScene();
        pushRedoClear();
    } else if (sel == listResizeAction) {
        QRect rect = hitboxes[r].rect;
        if (askRect(this, rect)) {
            pushUndoState();
            hitboxes[r].rect = rect;
            reloadScene();
            pushRedoClear();
        }
    }
}

void Editor::showRefBoxMenu(int idx, const QPoint &globalPos)
{
    QMenu menu(this);
    QAction *editRefAction = menu.addAction("Edit Reference Box");
    QAction *resizeRefAction = menu.addAction("Resize");
    QAction *deleteRefAction = menu.addAction("Delete Reference Box");
    QAction *sel = menu.exec(globalPos);
    if (sel == resizeRefAction) {
        QRect r = refBoxes[idx].rect;
        if (askRect(this, r)) {
            refBoxes[idx].rect = r;
            scene->setReferenceBoxes(refBoxes);
            updateRefList();
            setDirty(true);
        }
    } else if (sel == editRefAction) {
        RefBox rb = refBoxes[idx];
        if (askRefBox(rb)) {
            refBoxes[idx] = rb;
            scene->setReferenceBoxes(refBoxes);
            updateRefList();
            setDirty(true);
        }
    } else if (sel == deleteRefAction) {
        refBoxes.removeAt(idx);
        scene->setReferenceBoxes(refBoxes);
        updateRefList();
        setDirty(true);
    }
}

void Editor::pushUndoState(){ State s; s.hitboxes=hitboxes; undoStack.push(s); setDirty(true); }  // choke point: every hitbox add/edit/delete goes through here
void Editor::pushRedoClear(){ while(!redoStack.empty()) redoStack.pop(); }
void Editor::undo(){ if(undoStack.empty())return; redoStack.push({hitboxes}); hitboxes=undoStack.top().hitboxes; undoStack.pop(); reloadScene(); }
void Editor::redo(){ if(redoStack.empty())return; undoStack.push({hitboxes}); hitboxes=redoStack.top().hitboxes; redoStack.pop(); reloadScene(); }

void Editor::reloadScene(){
    setDirty(true);   // only reached via undo/redo, which change the data
    scene->clear();
    if(!currentPixmap.isNull()) currentPixmapItem=scene->addPixmap(currentPixmap);
    rebuildSceneHitboxes();
    updateHitboxList();
}
