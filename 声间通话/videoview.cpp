#include "videoview.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <QPainter>
#include <memory>

VideoView::VideoView(QWidget *parent) : QWidget(parent) { setMinimumSize(160, 108); }

void VideoView::setFrames(QImage main, QImage inset, QString placeholder) {
    if (main.cacheKey() == main_.cacheKey() && inset.cacheKey() == inset_.cacheKey() &&
        placeholder == placeholder_) return;
    main_ = std::move(main);
    inset_ = std::move(inset);
    placeholder_ = std::move(placeholder);
    update();
}

namespace {
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
Surface surface(const QImage &image) {
    return Surface(SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uchar *>(image.constBits()), image.width(),
                   image.height(), 32, image.bytesPerLine(), SDL_PIXELFORMAT_ARGB8888), SDL_FreeSurface);
}
void blit(SDL_Surface *dest, const QImage &image, QRect bounds) {
    if (image.isNull()) return;
    const QSize size = image.size().scaled(bounds.size(), Qt::KeepAspectRatio);
    SDL_Rect rect{bounds.x() + (bounds.width()-size.width())/2, bounds.y() + (bounds.height()-size.height())/2,
                  size.width(), size.height()};
    auto src = surface(image);
    if (src) SDL_BlitScaled(src.get(), nullptr, dest, &rect);
}
}

void VideoView::paintEvent(QPaintEvent *) {
    QImage canvas(size(), QImage::Format_RGB32);
    canvas.fill(QColor("#142b37"));
    auto dest = surface(canvas);
    QRect thumb;
    if (dest) {
        blit(dest.get(), main_, rect());
        if (!inset_.isNull()) {
            QSize s = inset_.size().scaled(width()/3, height()/3, Qt::KeepAspectRatio);
            thumb = QRect(width()-s.width()-8, height()-s.height()-8, s.width(), s.height());
            blit(dest.get(), inset_, thumb);
        }
    }
    QPainter painter(this);
    painter.drawImage(0, 0, canvas);
    painter.setPen(QColor("#d7ebe6"));
    if (main_.isNull()) painter.drawText(rect().adjusted(6, 0, -6, 0), Qt::AlignCenter, placeholder_);
    if (!thumb.isEmpty()) {
        painter.drawRect(thumb.adjusted(-1,-1,0,0));
        const QRect tag(thumb.left(), thumb.top(), 36, 21);
        painter.fillRect(tag, QColor(17, 42, 48, 205));
        painter.setPen(Qt::white);
        painter.drawText(tag, Qt::AlignCenter, "自己");
    }
}
