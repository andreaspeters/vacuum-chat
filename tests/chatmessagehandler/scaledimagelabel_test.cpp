#include "scaledimagelabel.h"

#include <QApplication>
#include <QImage>
#include <QPixmap>
#include <QPointF>
#include <QWheelEvent>

#include <cstdio>

namespace
{
bool check(bool condition, const char *description)
{
	if (!condition)
		std::fprintf(stderr, "FAIL: %s\n", description);
	return condition;
}

void wheel(ScaledImageLabel &label, int deltaY)
{
	const QPointF pos(10, 10);
	QWheelEvent event(pos, pos, QPoint(), QPoint(0, deltaY),
		Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false,
		Qt::MouseEventNotSynthesized, QPointingDevice::primaryPointingDevice());
	QApplication::sendEvent(&label, &event);
}
}

int main(int argc, char *argv[])
{
	QApplication app(argc, argv);
	bool passed = true;

	QImage source(1600, 900, QImage::Format_ARGB32);
	source.fill(Qt::white);

	ScaledImageLabel label;
	label.setSourceImage(source);
	label.setViewportSize(QSize(400, 300));
	const QSize baseSize = MatrixImageDisplay::sizeForViewerFitHeight(source.size(), 300);
	const int fittedWidth = label.pixmap().width();
	passed &= check(!label.pixmap().isNull() && label.pixmap().size() == baseSize,
		"the viewer label initially shows the image at the full viewport height");
	passed &= check(fittedWidth > 400,
		"fitting the image height lets a wide image extend past the viewport width");

	wheel(label, 120);
	passed &= check(label.zoom() > 1.0 && label.pixmap().width() > fittedWidth,
		"scrolling the wheel up zooms into the image");
	passed &= check(label.width() > 400,
		"the zoomed label grows past the viewport so a scroll area can pan");

	wheel(label, -120);
	passed &= check(label.zoom() > 0.99 && label.zoom() < 1.01,
		"scrolling the wheel down again restores the original zoom");

	for (int i = 0; i < 100; ++i)
		wheel(label, 120);
	passed &= check(label.zoom() == 10.0 &&
		label.pixmap().width() == MatrixImageDisplay::zoomedSize(baseSize, 10.0).width(),
		"repeated zoom-in is clamped to the maximum factor");

	for (int i = 0; i < 200; ++i)
		wheel(label, -120);
	passed &= check(label.zoom() == 0.1 &&
		label.pixmap().width() == MatrixImageDisplay::zoomedSize(baseSize, 0.1).width(),
		"repeated zoom-out is clamped to the minimum factor");

	label.setSourceImage(source);
	passed &= check(label.zoom() == 1.0 && label.pixmap().size() == baseSize,
		"loading a new image resets the zoom and refits it to the stored viewport");

	ScaledImageLabel lateLayoutLabel;
	lateLayoutLabel.setSourceImage(source);
	lateLayoutLabel.setViewportSize(QSize(120, 40));
	lateLayoutLabel.setViewportSize(QSize(400, 300));
	passed &= check(lateLayoutLabel.pixmap().size() == baseSize,
		"the label refits to the final viewer height after an early pre-layout size");

	return passed ? 0 : 1;
}
