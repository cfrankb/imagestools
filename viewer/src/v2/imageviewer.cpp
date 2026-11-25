#include "imageviewer.h"
#include <QVBoxLayout>
#include <QEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QFileInfo>
#include <QMessageBox>
#include <QFileDialog>

ImageViewer::ImageViewer(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *l = new QVBoxLayout(this);
    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItems({ "Fit", "100%", "25%", "50%", "150%", "200%", "400%", "800%" });
    l->addWidget(m_modeCombo);
    connect(m_modeCombo, &QComboBox::currentTextChanged, this, [this]{ updateLabel(); });

    m_imageLabel = new QLabel;
   // m_imageLabel->setBackgroundRole(QPalette::Base);
    m_imageLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_imageLabel->setScaledContents(true);
    m_imageLabel->installEventFilter(this);
    m_scrollArea = new QScrollArea;
    m_scrollArea->setWidget(m_imageLabel);
    m_scrollArea->setWidgetResizable(false);
    m_scrollArea->setAlignment(Qt::AlignCenter);
    m_scrollArea->viewport()->installEventFilter(this);
    l->addWidget(m_scrollArea);

    m_infoLabel = new QLabel(this);
    m_infoLabel->setMargin(4);
    l->addWidget(m_infoLabel);
    //m_imageLabel->setAttribute(Qt::WA_TranslucentBackground);
    //m_imageLabel->setStyleSheet("background: transparent;");
}

static QString humanSize(qint64 bytes)
{
    if (bytes < 0)      return QString();
    if (bytes < 1024)   return QString("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
}

void ImageViewer::setImage(const QImage &img, const QString &path, bool fromZip, qint64 diskSize)
{
    m_pixmap = QPixmap::fromImage(img);
    m_imageLabel->setPixmap(m_pixmap);
    m_path = path;
    m_fromZip = fromZip;
    m_infoLabel->setText(QString("%1  —  %2 x %3 px  —  %4")
                             .arg(QFileInfo(path).fileName())
                             .arg(img.width()).arg(img.height())
                             .arg(humanSize(diskSize)));
    updateLabel();
}

void ImageViewer::updateLabel()
{
    if (m_pixmap.isNull())
        return;
    const QString mode = m_modeCombo->currentText();
    QSize sz = m_pixmap.size();
    if (mode == "Fit")
        sz = m_scrollArea->viewport()->size();
    else {
        double z = mode.chopped(1).toDouble() / 100.0;
        sz = QSize(qMax(1, int(m_pixmap.width() * z)), qMax(1, int(m_pixmap.height() * z)));
    }
    m_imageLabel->resize(m_pixmap.size().scaled(sz, Qt::KeepAspectRatio));
}

void ImageViewer::clear()
{
    m_pixmap = QPixmap();
    m_imageLabel->clear();
    m_infoLabel->clear();
}

bool ImageViewer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_scrollArea->viewport() && event->type() == QEvent::Resize) {
        updateLabel();
        return false;
    }

    if (!m_imageLabel)
        return QWidget::eventFilter(watched, event);

    QPixmap pix = m_imageLabel->pixmap();
    if (pix.isNull())
        return QWidget::eventFilter(watched, event);

    if (event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
         //   emit thumbnailClicked(entry);
            return true;
        } else if (me->button() == Qt::RightButton) {
            // context menu
            QMenu menu;
            QAction *saveAct = menu.addAction("Save as PNG...");
            QAction *chosen = menu.exec(me->globalPosition().toPoint());
            if (chosen == saveAct)
                emit requestSaveOriginal(m_path, m_fromZip);

            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}


void ImageViewer::setBackgroundColor(const QColor &color)
{
    QPalette pal = this->palette();
    pal.setColor(QPalette::Window, color);
    this->setAutoFillBackground(true);
    this->setPalette(pal);
    this->update();
}

