#ifndef IMAGEVIEWER_H
#define IMAGEVIEWER_H

#include <QWidget>
#include <QLabel>
#include <QComboBox>
#include <QScrollArea>
#include <QImage>
#include <QPixmap>

class ImageViewer : public QWidget
{
    Q_OBJECT
public:
    ImageViewer(QWidget *parent = nullptr);
    void setImage(const QImage &img, const QString &path, bool fromZip, qint64 diskSize = -1);
    void clear();
    void setBackgroundColor(const QColor &color);


private:
    void updateLabel();

    bool m_fromZip;
    QString m_path;
    QLabel *m_imageLabel;
    QScrollArea *m_scrollArea;
    QComboBox *m_modeCombo;
    QLabel *m_infoLabel;
    QPixmap m_pixmap;

signals:
    void requestSaveOriginal(const QString &entryName, bool fromZip);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif // IMAGEVIEWER_H
