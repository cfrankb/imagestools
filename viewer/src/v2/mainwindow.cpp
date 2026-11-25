#include "mainwindow.h"
#include <QFileDialog>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QDir>
#include <QMessageBox>
#include <QApplication>
#include <QKeyEvent>
#include <QComboBox>
#include <QToolBar>
#include <QStatusBar>


static const QStringList IMAGE_EXTS = {"png", "jpg", "jpeg", "bmp", "gif", "webp", "zip", "svg", "7z", "rar"};

static qint64 zipEntrySize(ArchWrap *zip, const QString &entry)
{
    for (const ImgInfo &e : zip->listImageEntries())
        if (e.filename == entry)
            return e.fileSize;
    return -1;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    resize(1000, 700);

    auto central = new QWidget(this);
    m_layout = new QHBoxLayout(central);

    QSplitter *splitter = new QSplitter(central);
    m_listWidget = new QListWidget(splitter);
    m_listWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listWidget->setMinimumWidth(250);

    m_rightStack = new QStackedWidget(splitter);
    m_imageViewer = new ImageViewer;
    m_thumbGrid = new ThumbnailView;//  new ThumbnailGrid;
    m_rightStack->addWidget(m_imageViewer); // index 0
    m_rightStack->addWidget(m_thumbGrid);   // index 1

    splitter->addWidget(m_listWidget);
    splitter->addWidget(m_rightStack);
    splitter->setStretchFactor(1, 1);

    m_layout->addWidget(splitter);
    setCentralWidget(central);

    // actions
    QAction *actOpenFolder = new QAction("Open Folder", this);
    QAction *actOpenZip = new QAction("Open ZIP", this);
    m_actBack = new QAction("← Back", this);
    m_actBack->setEnabled(false);
    menuBar()->addAction(actOpenFolder);
    menuBar()->addAction(actOpenZip);
    menuBar()->addAction(m_actBack);

    connect(actOpenFolder, &QAction::triggered, this, &MainWindow::openFolder);
    connect(actOpenZip, &QAction::triggered, this, &MainWindow::openZip);
    connect(m_actBack, &QAction::triggered, this, &MainWindow::goBack);
    connect(m_listWidget, &QListWidget::itemActivated, this, &MainWindow::onListItemActivated);
    connect(m_listWidget, &QListWidget::itemClicked, this, [this](QListWidgetItem *item){
        // single click on a folder should not navigate; wait for activation
        if (item && item->data(Qt::UserRole + 1).toBool())
            return;
        onListItemActivated(item);
    });
 //   connect(m_listWidget, &QListWidget::currentRowChanged, this, &MainWindow::onImageSelected);

    // Inside MainWindow constructor:
    QToolBar *toolbar = addToolBar("View");
    QComboBox *bgCombo = new QComboBox(this);
    bgCombo->addItems({ "White", "Dark Gray", "Dark Cyan", "Light Gray", "Black" });
    toolbar->addWidget(bgCombo);

    // Connect selection to slot
    connect(bgCombo, &QComboBox::currentTextChanged, this, [this](const QString &colorName) {
        qDebug("color: %s", colorName.toStdString().c_str());
        QColor color;
        if (colorName == "White") color = Qt::white;
        else if (colorName == "Dark Gray") color = Qt::darkGray;
        else if (colorName == "Dark Cyan") color = Qt::darkCyan;
        else if (colorName == "Light Gray") color = Qt::lightGray;
        else if (colorName == "Black") color = Qt::black;
        else color = Qt::white;
        m_thumbGrid->setBackgroundColor(color);
        m_imageViewer->setBackgroundColor(color);
    });

    m_thumbGrid->setBackgroundColor(Qt::white);
    m_imageViewer->setBackgroundColor(Qt::white);
    m_zipHandler = new ArchWrap(this);


    // ✅ Create or use existing status bar
    m_statusBar = new QStatusBar(this);
    setStatusBar(m_statusBar);
    m_statusBar->showMessage("Ready");

    // Example: show current mode
    connect(m_listWidget, &QListWidget::currentTextChanged, this, [this](const QString &name){
        m_statusBar->showMessage(QString("Selected: %1").arg(name));
    });

    m_progressBar = new QProgressBar;
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    statusBar()->addPermanentWidget(m_progressBar);
    //ArchiveExtractor *extractor = new ArchiveExtractor(this);
    connect(m_zipHandler, &ArchWrap::progressChanged, m_progressBar, &QProgressBar::setValue);
    connect(m_zipHandler, &ArchWrap::finished, [this](){
        m_progressBar->setValue(100);
    });


    connect(m_imageViewer, &ImageViewer::requestSaveOriginal, this, [this](const QString &entryName, bool fromZip) {
        if (!m_zipHandler) return;

        qDebug("entryName: %s", entryName.toStdString().c_str());
        QImage fullImg;
        if (fromZip) {
            fullImg = m_zipHandler->loadImage(entryName);
        } else  {
            fullImg = QImage(entryName);
        }

        if (fullImg.isNull()) {
            QMessageBox::warning(this, "Save Image", "Failed to load original image from ZIP.");
            return;
        }

        QString defaultName = QFileInfo(entryName).fileName();
        QString fullPath = QDir(m_saveFolder).filePath(defaultName);
        QString filePath = QFileDialog::getSaveFileName(this, "Save Original Image As", fullPath, "PNG Images (*.png)");
        if (filePath.isEmpty()) return;
        m_saveFolder = QFileInfo(filePath).absolutePath();

        if (!fullImg.save(filePath, "PNG")) {
            QMessageBox::warning(this, "Save Image", "Failed to save PNG file.");
        }
    });

    auto scene = m_thumbGrid->scene();
    scene->setSceneRect(scene->sceneRect());  // ensure size
    scene->installEventFilter(this);
}

void MainWindow::connectItem(ThumbItem *item)
{
    if (!item) return;
    connect(item, &ThumbItem::saveRequested, this, [this](const QString &entryName) {
        if (!m_zipHandler) return;

        QImage fullImg = m_zipHandler->loadImage(entryName);
        if (fullImg.isNull()) {
          QMessageBox::warning(this, "Save Image", "Failed to load original image from ZIP.");
          return;
        }

        QString defaultName = QFileInfo(entryName).fileName();
        QString fullPath = QDir(m_saveFolder).filePath(defaultName);
        QString filePath = QFileDialog::getSaveFileName(this, "Save Original Image As", fullPath, "PNG Images (*.png)");
        if (filePath.isEmpty()) return;

        if (!fullImg.save(filePath, "PNG")) {
          QMessageBox::warning(this, "Save Image", "Failed to save PNG file.");
        }
    });

    connect(item, &ThumbItem::clicked, this, &MainWindow::showImageFromZip);
}

MainWindow::~MainWindow()
{
    clearState();
    delete m_zipHandler;
}

void MainWindow::clearState()
{
    m_zipHandler->clear();
    m_currentFolder.clear();
    m_currentZip.clear();
    m_history.clear();
    m_actBack->setEnabled(false);
    m_listWidget->clear();
    m_thumbGrid->clear();
    m_imageViewer->clear();
}

void MainWindow::openFolder()
{
    QString dir = QFileDialog::getExistingDirectory(this, "Open Folder", m_currentFolder,
                                                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (dir.isEmpty())
        return;
    clearState();
    m_history.clear();
    m_actBack->setEnabled(false);
    m_currentFolder = dir;
    listFilesFromFolder(dir);
    m_rightStack->setCurrentWidget(m_imageViewer);

    m_mode = Mode::FolderMode;
}

void MainWindow::goBack()
{
    if (m_history.isEmpty())
        return;
    m_currentFolder = m_history.takeLast();
    m_actBack->setEnabled(!m_history.isEmpty());
    m_listWidget->clear();
    listFilesFromFolder(m_currentFolder);
}

void MainWindow::openZip()
{
    QString zip = QFileDialog::getOpenFileName(this, "Open ZIP File", m_currentFolder, "Zip files (*.zip)");
    if (zip.isEmpty())
        return;
    qDebug("zip: %s", zip.toStdString().c_str());
    clearState();
    m_currentZip = zip;
    QFileInfo fi(zip);
    m_currentFolder = fi.dir().path();
    listFilesFromZip(zip);
    // Show thumbnails by default when a ZIP is opened.
    m_rightStack->setCurrentWidget(m_thumbGrid);

    m_mode = Mode::ZipMode;
}

void MainWindow::listFilesFromFolder(const QString &folderPath)
{
    QList<QListWidgetItem*> list;

    QDir d(folderPath);

    // ".." entry to go to the parent folder
    QDir up = d;
    if (up.cdUp() && up.absolutePath() != d.absolutePath())
    {
        QListWidgetItem *it = new QListWidgetItem("../");
        it->setData(Qt::UserRole, up.absolutePath());
        it->setData(Qt::UserRole + 1, true); // folder flag
        m_listWidget->addItem(it);
    }

    // subfolders first — double-click to enter
    QFileInfoList dirs = d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : dirs)
    {
        QListWidgetItem *it = new QListWidgetItem(fi.fileName() + "/");
        it->setData(Qt::UserRole, fi.absoluteFilePath());
        it->setData(Qt::UserRole + 1, true); // folder flag
        m_listWidget->addItem(it);
    }

    QFileInfoList entries = d.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : entries)
    {
        QString ext = fi.suffix().toLower();
        if (IMAGE_EXTS.contains(ext))
        {
            QListWidgetItem *it = new QListWidgetItem(fi.fileName());
            it->setData(Qt::UserRole, fi.absoluteFilePath());
    //        m_listWidget->addItem(it);
            list.append(it);
        }
    }

    std::sort(list.begin(), list.end(), [](const QListWidgetItem *a, const QListWidgetItem *b) {
        return  a->text().toLower() < b->text().toLower();   // case-insensitive compare
    });

    for (const auto it : list)
        m_listWidget->addItem(it);

}

/// when you open a zipfile (in zipfile mode)
void MainWindow::listFilesFromZip(const QString &zipPath)
{

    QList<QListWidgetItem*> list;

    m_listWidget->setEnabled(false);
    m_layout->setEnabled(false);

    if (!m_zipHandler->openZip(zipPath, m_progressBar, -1)) {
        qDebug("cannot open zip: %s", zipPath.toStdString().c_str());
        return;
    }

    const QList<ImgInfo> &images = m_zipHandler->listImageEntries();
    for (const ImgInfo &entry : images)
    {
        QListWidgetItem *it = new QListWidgetItem(entry.filename);
        it->setData(Qt::UserRole, entry.filename); // store entry name
       // m_listWidget->addItem(it);
    }

    std::sort(list.begin(), list.end(), [](const QListWidgetItem *a, const QListWidgetItem *b) {
        return  a->text().toLower() < b->text().toLower();   // case-insensitive compare
    });

    for (const auto it : list)
        m_listWidget->addItem(it);


    // populate thumbnail grid
    m_thumbGrid->clear();
    for (const ImgInfo &entry : images)
    {
        QImage img = m_zipHandler->loadImage(entry.filename);
        if (!img.isNull())
        {                        
           auto thumb = m_thumbGrid->addThumbnail(entry.filename, QPixmap::fromImage(img), entry.fileSize, false);
            connectItem(thumb);
        }
    }

    m_thumbGrid->repositionItems();

    m_listWidget->setEnabled(true);
    m_layout->setEnabled(true);
}

void MainWindow::onListItemActivated(QListWidgetItem *item)
{
    if (!item)
        return;
    if (!m_currentZip.isEmpty() && m_zipHandler)
    {
        QString entry = item->data(Qt::UserRole).toString();
        QImage img = m_zipHandler->loadImage(entry);
        if (!img.isNull())
        {
            m_imageViewer->setImage(img, entry, true, zipEntrySize(m_zipHandler, entry));
            m_rightStack->setCurrentWidget(m_imageViewer);
        }
        else
        {
            QMessageBox::warning(this, "Image load failed", "Could not load image from ZIP: " + entry);
        }
    }
    else if (!m_currentFolder.isEmpty())
    {
        QStringList ARCH_EXT = {"zip", "7z", "rar"};
        QString path = item->data(Qt::UserRole).toString();

        if (item->data(Qt::UserRole + 1).toBool())
        {
            // entering a subfolder
            m_history.append(m_currentFolder);
            m_actBack->setEnabled(true);
            m_currentFolder = path;
            m_listWidget->clear();
            listFilesFromFolder(path);
            return;
        }

        // add grid logic here
        QFileInfo fi(path);
        if (ARCH_EXT.contains(fi.suffix().toLower())) {
            previewZip(path);
            return;
        }

        QImage img(path);
        if (!img.isNull())
        {
            m_imageViewer->setImage(img, path, false, fi.size());
            m_rightStack->setCurrentWidget(m_imageViewer);
        }
        else
        {
            QMessageBox::warning(this, "Image load failed", "Could not load image: " + path);
        }
    }
}

/// show zip content in preview pane (on the right)
/// when you select a zip file in the list on the left
void MainWindow::previewZip(const QString &zipPath)
{
    m_statusBar->showMessage("caching files");
    if (!m_zipHandler->openZip(zipPath, m_progressBar, 500)) {
        qDebug("cannot open zip: %s", zipPath.toStdString().c_str());
        return;
    }

    const QList<ImgInfo> &images = m_zipHandler->listImageEntries();

    // populate thumbnail grid
    m_statusBar->showMessage("populate thumbnail grid");
    m_thumbGrid->clear();
    size_t i = 0;

    m_listWidget->setEnabled(false);
    m_layout->setEnabled(false);

    for (const ImgInfo &entry : images)
    {
        size_t progress = 100 * i / images.size();
        m_progressBar->setValue(progress);

        QImage img = m_zipHandler->loadImage(entry.filename);
        if (!img.isNull())
        {
            auto thumb = m_thumbGrid->addThumbnail(entry.filename, QPixmap::fromImage(img), entry.fileSize, false);
            connectItem(thumb);
        }
        ++i;
    }

    m_thumbGrid->repositionItems();

    m_layout->setEnabled(true);
    m_listWidget->setEnabled(true);

    m_statusBar->showMessage("");
    m_progressBar->setValue(100);

    // Show thumbnails by default when a ZIP is opened.
    m_rightStack->setCurrentWidget(m_thumbGrid);
}


void MainWindow::showImageFromZip(const QString &entryName)
{
    if (!m_zipHandler)
        return;
    QImage img = m_zipHandler->loadImage(entryName);
    if (!img.isNull())
    {
        m_imageViewer->setImage(img, entryName, true, zipEntrySize(m_zipHandler, entryName));
        m_rightStack->setCurrentWidget(m_imageViewer);
        // select corresponding item in list if present
        for (int i = 0; i < m_listWidget->count(); ++i)
        {
            QListWidgetItem *it = m_listWidget->item(i);
            if (it->data(Qt::UserRole).toString() == entryName)
            {
                m_listWidget->setCurrentItem(it);
                break;
            }
        }
    }
    else
    {
        QMessageBox::warning(this, "Image load failed", "Could not load image from ZIP: " + entryName);
    }
}

void MainWindow::onImageSelected(int row)
{
    if (row < 0) return;
    //m_listWidget->setCurrentRow(row);
    QListWidgetItem* item = m_listWidget->currentItem();
    onListItemActivated(item);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Right:
        QApplication::sendEvent(m_listWidget, event);
        return;
    default:
        QMainWindow::keyPressEvent(event);
    }
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    auto scene = m_thumbGrid->scene();
    if (obj == scene  && event->type() == QEvent::GraphicsSceneContextMenu) {

        auto *ctx = static_cast<QGraphicsSceneContextMenuEvent *>(event);

        // Check if item was clicked
        QGraphicsItem *item = scene->itemAt(ctx->scenePos(), QTransform());
        if (item && item->isUnderMouse()) {
            // let item handle it
            return false;
        }

        // Empty area -> show view background menu
        QMenu menu;
        menu.addAction("Refresh");
        menu.addAction("Change background…");
        menu.exec(ctx->screenPos());

        return true; // consumed
    }

    return QObject::eventFilter(obj, event);
}

