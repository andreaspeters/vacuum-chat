#ifndef SCALEDIMAGELABEL_H
#define SCALEDIMAGELABEL_H

#include "matriximagedisplay.h"

#include <QLabel>
#include <QImage>
#include <QPixmap>
#include <QSize>
#include <QWheelEvent>
#include <QtGlobal>

// Displays an image fitted to a viewport. Mouse-wheel input changes the zoom
// factor; the widget grows past the viewport so a surrounding QScrollArea can
// pan around the zoomed image.
class ScaledImageLabel final : public QLabel
{
public:
	explicit ScaledImageLabel(QWidget *parent = nullptr) : QLabel(parent)
	{
		setAlignment(Qt::AlignCenter);
		setMinimumSize(1, 1);
	}

	void setSourceImage(const QImage &image)
	{
		FSourceImage = image;
		FZoom = 1.0;
		FBaseSize = (FViewportSize.width() > 0 && FViewportSize.height() > 0)
			? MatrixImageDisplay::sizeForViewerFitHeight(image.size(), FViewportSize.height())
			: QSize();
		updatePixmap();
	}

	// The caller passes the stable viewer size (not the scroll-area viewport,
	// whose height changes when scrollbars appear). Recompute on every change:
	// during construction the first reported size can be a tiny pre-layout one.
	void setViewportSize(const QSize &size)
	{
		if (FViewportSize == size || size.width() <= 0 || size.height() <= 0)
			return;
		FViewportSize = size;
		if (!FSourceImage.isNull())
			FBaseSize = MatrixImageDisplay::sizeForViewerFitHeight(FSourceImage.size(), size.height());
		updatePixmap();
	}

	qreal zoom() const { return FZoom; }

protected:
	void wheelEvent(QWheelEvent *event) override
	{
		const int delta = event->angleDelta().y();
		if (delta == 0) {
			QLabel::wheelEvent(event);
			return;
		}
		const qreal step = delta > 0 ? 1.15 : 1.0 / 1.15;
		FZoom = MatrixImageDisplay::clampZoom(FZoom * step);
		updatePixmap();
		event->accept();
	}

private:
	void updatePixmap()
	{
		if (FSourceImage.isNull())
			return;
		QSize base = FBaseSize;
		if (base.isEmpty())
			base = FSourceImage.size();
		const QSize target = MatrixImageDisplay::zoomedSize(base, FZoom);
		if (target.isEmpty())
			return;
		setPixmap(QPixmap::fromImage(FSourceImage.scaled(target,
			Qt::KeepAspectRatio, Qt::SmoothTransformation)));
		resize(target);
	}

	QImage FSourceImage;
	QSize FViewportSize;
	QSize FBaseSize;
	qreal FZoom = 1.0;
};

#endif // SCALEDIMAGELABEL_H
