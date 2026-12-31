#pragma once
#include <QImage>
#include <QWidget>

class VideoView final : public QWidget {
public:
    explicit VideoView(QWidget *parent = nullptr);
    void setFrames(QImage main, QImage inset, QString placeholder);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QImage main_, inset_;
    QString placeholder_;
};
