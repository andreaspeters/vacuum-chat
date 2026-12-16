#include "matriximagedisplay.h"

#include <cstdio>

namespace
{
bool check(bool condition, const char *description)
{
	if (!condition)
		std::fprintf(stderr, "FAIL: %s\n", description);
	return condition;
}
}

int main()
{
	bool passed = true;
	passed &= check(MatrixImageDisplay::sizeForDisplay(QSize(1600, 900), 1000) == QSize(300, 169),
		"large images use a fixed 300 px width and preserve their aspect ratio");
	passed &= check(MatrixImageDisplay::sizeForDisplay(QSize(400, 200), 80) == QSize(300, 150),
		"image width remains 300 px even in a narrow viewport");
	passed &= check(MatrixImageDisplay::sizeForDisplay(QSize(80, 40), 1000) == QSize(300, 150),
		"small images are enlarged to 300 px while preserving their aspect ratio");
	passed &= check(MatrixImageDisplay::sizeForDisplay(QSize(), 800).isEmpty(),
		"invalid source dimensions produce no display size");
	passed &= check(MatrixImageDisplay::sizeForViewer(QSize(1600, 900), QSize(480, 300)) == QSize(480, 270),
		"viewer scales images to fit its viewport without distorting their aspect ratio");
	passed &= check(MatrixImageDisplay::sizeForViewer(QSize(1600, 900), QSize()).isEmpty(),
		"viewer returns no size for an empty viewport");
	passed &= check(MatrixImageDisplay::sizeForViewerFitHeight(QSize(1600, 900), 300) == QSize(533, 300),
		"the viewer fits the image height to the viewport and scales width to preserve aspect ratio");
	passed &= check(MatrixImageDisplay::sizeForViewerFitHeight(QSize(1600, 900), 0).isEmpty(),
		"fit-to-height returns no size for a zero-height viewport");

	const QSize halfWindow = MatrixImageDisplay::initialViewerSize(QSize(1200, 800));
	passed &= check(halfWindow == QSize(600, 400),
		"the viewer opens at half the size of the chat window");
	const QSize oddWindow = MatrixImageDisplay::initialViewerSize(QSize(1201, 801));
	passed &= check(oddWindow == QSize(600, 400),
		"odd chat window dimensions are halved with integer rounding");
	passed &= check(!MatrixImageDisplay::initialViewerSize(QSize()).isEmpty(),
		"an invalid chat window size still yields a usable viewer size");
	passed &= check(MatrixImageDisplay::initialViewerSize(QSize(1, 1)) == QSize(1, 1),
		"very small chat windows still produce a positive viewer size");

	passed &= check(MatrixImageDisplay::clampZoom(1.0) == 1.0,
		"a neutral zoom factor is left unchanged");
	passed &= check(MatrixImageDisplay::clampZoom(100.0) == 10.0 &&
		MatrixImageDisplay::clampZoom(0.0001) == 0.1,
		"zoom factors are clamped to a safe range");
	passed &= check(MatrixImageDisplay::zoomedSize(QSize(300, 169), 1.0) == QSize(300, 169),
		"zooming by one keeps the original size");
	passed &= check(MatrixImageDisplay::zoomedSize(QSize(300, 169), 2.0) == QSize(600, 338),
		"zooming in enlarges the image while preserving its aspect ratio");
	passed &= check(MatrixImageDisplay::zoomedSize(QSize(), 2.0).isEmpty(),
		"zooming an empty size stays empty");

	const QUrl imageLink = MatrixImageDisplay::viewerUrl(QStringLiteral("!room:example.org"),
		QStringLiteral("$event:example.org"));
	const QUrlQuery imageLinkQuery(imageLink);
	passed &= check(imageLink.scheme() == QStringLiteral("vacuum-media") &&
		imageLink.host() == QStringLiteral("open") &&
		imageLinkQuery.queryItemValue(QStringLiteral("room")) == QStringLiteral("!room:example.org") &&
		imageLinkQuery.queryItemValue(QStringLiteral("event")) == QStringLiteral("$event:example.org"),
		"image preview open actions use the shared media scheme without exposing remote URLs");
	const QString mxcUrl = QStringLiteral("mxc://media.example.org/an-image");
	const QUrl loadLink = MatrixImageDisplay::mediaLoadUrl(QStringLiteral("!room:example.org"),
		QStringLiteral("$event:example.org"), mxcUrl, QStringLiteral("m.image"),
		QStringLiteral("image & one.png"), true);
	const QUrlQuery loadLinkQuery(loadLink);
	passed &= check(loadLink.scheme() == QStringLiteral("vacuum-media") &&
		loadLink.host() == QStringLiteral("load") &&
		loadLinkQuery.queryItemValue(QStringLiteral("room")) == QStringLiteral("!room:example.org") &&
		loadLinkQuery.queryItemValue(QStringLiteral("event")) == QStringLiteral("$event:example.org") &&
		loadLinkQuery.queryItemValue(QStringLiteral("url")) == mxcUrl &&
		loadLinkQuery.queryItemValue(QStringLiteral("msgtype")) == QStringLiteral("m.image") &&
		loadLinkQuery.queryItemValue(QStringLiteral("body")) == QStringLiteral("image & one.png") &&
		loadLinkQuery.queryItemValue(QStringLiteral("historical")) == QStringLiteral("true"),
		"image media-load links carry encoded room, event, MXC URL, type, body and history state");
	const QUrl encryptedLoadLink = MatrixImageDisplay::mediaLoadUrl(QStringLiteral("!room:example.org"),
		QStringLiteral("$encrypted-event:example.org"), QString(), QStringLiteral("m.image"),
		QStringLiteral("secret.png"), true);
	const QString waitingForImageHtml = MatrixImageDisplay::loadLinkHtml(encryptedLoadLink,
		QStringLiteral("Load image"));
	passed &= check(waitingForImageHtml.contains(QStringLiteral("Load image")) &&
		waitingForImageHtml.contains(QStringLiteral("vacuum-media://load?")) &&
		!waitingForImageHtml.contains(QStringLiteral("<img")),
		"the actionable Load image fallback remains visible while local decoding is pending");
	const QString previewHtml = MatrixImageDisplay::previewHtml(imageLink,
		QUrl(QStringLiteral("vacuum-local-image:/resource-id")), QStringLiteral("image<&.png"), QSize(1600, 900));
	passed &= check(previewHtml.contains(QStringLiteral("href=\"vacuum-media://open?")) &&
		previewHtml.contains(QStringLiteral("src=\"vacuum-local-image:/resource-id\"")) &&
		previewHtml.contains(QStringLiteral("alt=\"image&lt;&amp;.png\"")) &&
		previewHtml.contains(QStringLiteral("width=\"300\" height=\"169\"")),
		"image preview HTML uses the safe click URI, escaped alt text and 50%-larger dimensions");
	return passed ? 0 : 1;
}
