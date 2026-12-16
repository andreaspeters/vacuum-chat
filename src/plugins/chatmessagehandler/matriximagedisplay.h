#ifndef MATRIXIMAGEDISPLAY_H
#define MATRIXIMAGEDISPLAY_H

#include <interfaces/matriximagedisplaymetrics.h>

#include <QSize>
#include <QUrl>
#include <QUrlQuery>
#include <QtGlobal>

namespace MatrixImageDisplay
{
inline QSize sizeForDisplay(const QSize &sourceSize, int availableWidth)
{
	Q_UNUSED(availableWidth);
	if (sourceSize.width() <= 0 || sourceSize.height() <= 0)
		return QSize();

	constexpr int displayWidth = MATRIX_IMAGE_DISPLAY_WIDTH;
	const int displayHeight = qMax(1, qRound(
		qreal(sourceSize.height()) * displayWidth / sourceSize.width()));
	return QSize(displayWidth, displayHeight);
}

inline QSize sizeForViewer(const QSize &sourceSize, const QSize &availableSize)
{
	if (sourceSize.width() <= 0 || sourceSize.height() <= 0 ||
		availableSize.width() <= 0 || availableSize.height() <= 0)
		return QSize();
	return sourceSize.scaled(availableSize, Qt::KeepAspectRatio);
}

inline QSize sizeForViewerFitHeight(const QSize &sourceSize, int availableHeight)
{
	if (sourceSize.width() <= 0 || sourceSize.height() <= 0 || availableHeight <= 0)
		return QSize();
	return QSize(qMax(1, qRound(qreal(sourceSize.width()) * availableHeight /
		sourceSize.height())), availableHeight);
}

inline QSize initialViewerSize(const QSize &chatWindowSize)
{
	if (chatWindowSize.width() <= 0 || chatWindowSize.height() <= 0)
		return QSize(320, 240);
	return QSize(qMax(1, chatWindowSize.width() / 2),
		qMax(1, chatWindowSize.height() / 2));
}

inline qreal clampZoom(qreal zoom)
{
	return qBound<qreal>(0.1, zoom, 10.0);
}

inline QSize zoomedSize(const QSize &baseSize, qreal zoom)
{
	if (baseSize.width() <= 0 || baseSize.height() <= 0)
		return QSize();
	return QSize(qMax(1, qRound(baseSize.width() * zoom)),
		qMax(1, qRound(baseSize.height() * zoom)));
}

inline QUrl viewerUrl(const QString &conversationId, const QString &messageId)
{
	QUrl url;
	url.setScheme(QStringLiteral("vacuum-media"));
	url.setHost(QStringLiteral("open"));
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("room"), conversationId);
	query.addQueryItem(QStringLiteral("event"), messageId);
	url.setQuery(query);
	return url;
}

inline QUrl mediaLoadUrl(const QString &conversationId, const QString &messageId,
	const QString &mediaUrl, const QString &messageType, const QString &body, bool historical)
{
	QUrl url;
	url.setScheme(QStringLiteral("vacuum-media"));
	url.setHost(QStringLiteral("load"));
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("room"), conversationId);
	query.addQueryItem(QStringLiteral("event"), messageId);
	query.addQueryItem(QStringLiteral("url"), mediaUrl);
	query.addQueryItem(QStringLiteral("msgtype"), messageType);
	query.addQueryItem(QStringLiteral("body"), body);
	query.addQueryItem(QStringLiteral("historical"), historical
		? QStringLiteral("true") : QStringLiteral("false"));
	url.setQuery(query);
	return url;
}

inline QString loadLinkHtml(const QUrl &loadUrl, const QString &label)
{
	if (loadUrl.isEmpty())
		return QString();
	return QStringLiteral("<a href=\"%1\">%2</a>")
		.arg(loadUrl.toString(QUrl::FullyEncoded).toHtmlEscaped(), label.toHtmlEscaped());
}

inline QString previewHtml(const QUrl &openUrl, const QUrl &resourceUrl,
	const QString &altText, const QSize &sourceSize)
{
	const QSize displaySize = sizeForDisplay(sourceSize, 0);
	if (displaySize.isEmpty())
		return QString();
	return QStringLiteral("<div><a href=\"") + openUrl.toString(QUrl::FullyEncoded).toHtmlEscaped() +
		QStringLiteral("\"><img src=\"") + resourceUrl.toString(QUrl::FullyEncoded).toHtmlEscaped() +
		QStringLiteral("\" alt=\"") + altText.toHtmlEscaped() +
		QStringLiteral("\" width=\"") + QString::number(displaySize.width()) +
		QStringLiteral("\" height=\"") + QString::number(displaySize.height()) +
		QStringLiteral("\" /></a></div>");
}
}

#endif // MATRIXIMAGEDISPLAY_H
