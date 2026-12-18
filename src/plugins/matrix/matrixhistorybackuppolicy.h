#ifndef MATRIXHISTORYBACKUPPOLICY_H
#define MATRIXHISTORYBACKUPPOLICY_H

#include <QDateTime>
#include <QString>

namespace MatrixHistoryBackupPolicy
{
// Day keys are local-calendar dates so the viewer's day groups match the
// backup markers regardless of the user's timezone.
inline QString dayKey(qint64 originTsMs)
{
    return QDateTime::fromMSecsSinceEpoch(originTsMs)
        .toString(QStringLiteral("yyyy-MM-dd"));
}

inline qint64 startOfTodayMs(qint64 nowMs)
{
    return QDateTime::fromMSecsSinceEpoch(nowMs).date().startOfDay()
        .toMSecsSinceEpoch();
}

inline bool isOlderThanToday(qint64 originTsMs, qint64 nowMs)
{
    return originTsMs < startOfTodayMs(nowMs);
}
}

#endif // MATRIXHISTORYBACKUPPOLICY_H
