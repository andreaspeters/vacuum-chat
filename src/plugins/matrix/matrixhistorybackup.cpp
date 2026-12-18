#include "matrixhistorybackup.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

namespace
{
QJsonObject eventToJson(const MatrixTextEvent &event)
{
    QJsonObject object;
    object.insert(QStringLiteral("event_id"), event.eventId);
    object.insert(QStringLiteral("room_id"), event.roomId);
    object.insert(QStringLiteral("user_id"), event.userId);
    object.insert(QStringLiteral("content"), event.content);
    object.insert(QStringLiteral("timestamp"), event.timestamp);
    object.insert(QStringLiteral("event_type"), event.eventType);
    object.insert(QStringLiteral("message_type"), event.messageType);
    object.insert(QStringLiteral("attachments"), QJsonArray::fromStringList(event.attachments));
    object.insert(QStringLiteral("metadata"), QJsonObject::fromVariantMap(event.metadata));
    return object;
}

bool eventFromJson(const QJsonObject &object, const QString &roomId, MatrixTextEvent &event)
{
    event.eventId = object.value(QStringLiteral("event_id")).toString();
    event.roomId = object.value(QStringLiteral("room_id")).toString();
    if (event.eventId.isEmpty() || event.roomId != roomId)
        return false;

    event.userId = object.value(QStringLiteral("user_id")).toString();
    event.content = object.value(QStringLiteral("content")).toString();
    event.timestamp = object.value(QStringLiteral("timestamp")).toString();
    event.eventType = object.value(QStringLiteral("event_type")).toString();
    event.messageType = object.value(QStringLiteral("message_type")).toString();
    for (const QJsonValue &value : object.value(QStringLiteral("attachments")).toArray())
        if (value.isString())
            event.attachments.append(value.toString());
    event.metadata = object.value(QStringLiteral("metadata")).toObject().toVariantMap();
    return true;
}

bool chronologicalLess(const MatrixTextEvent &left, const MatrixTextEvent &right)
{
    bool leftOk = false;
    bool rightOk = false;
    const qint64 leftTimestamp = left.timestamp.toLongLong(&leftOk);
    const qint64 rightTimestamp = right.timestamp.toLongLong(&rightOk);
    if (leftOk != rightOk)
        return leftOk;
    if (leftOk && leftTimestamp != rightTimestamp)
        return leftTimestamp < rightTimestamp;
    return left.eventId < right.eventId;
}

QList<MatrixTextEvent> uniqueSortedEvents(const QString &roomId,
    const QList<MatrixTextEvent> &events)
{
    QList<MatrixTextEvent> sorted;
    QSet<QString> seenEventIds;
    sorted.reserve(events.size());
    for (const MatrixTextEvent &event : events) {
        if (event.roomId != roomId || event.eventId.isEmpty() || seenEventIds.contains(event.eventId))
            continue;
        seenEventIds.insert(event.eventId);
        sorted.append(event);
    }
    std::stable_sort(sorted.begin(), sorted.end(), chronologicalLess);
    return sorted;
}

bool writeSnapshot(const QString &path, const QString &roomId,
    const QList<MatrixTextEvent> &events)
{
    QJsonArray jsonEvents;
    for (const MatrixTextEvent &event : events)
        jsonEvents.append(eventToJson(event));

    QJsonObject root;
    root.insert(QStringLiteral("format_version"), 1);
    root.insert(QStringLiteral("room_id"), roomId);
    root.insert(QStringLiteral("events"), jsonEvents);

    const QFileInfo fileInfo(path);
    QDir directory = fileInfo.dir();
    if (!directory.mkpath(QStringLiteral(".")) ||
        !QFile::setPermissions(directory.absolutePath(),
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return false;

    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (file.write(json) != json.size() ||
        !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        !file.commit()) {
        file.cancelWriting();
        return false;
    }
    return QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

QByteArray eventJournalLine(const MatrixTextEvent &event)
{
    return QJsonDocument(eventToJson(event)).toJson(QJsonDocument::Compact) + '\n';
}

bool writeJournalHeader(QFile &file, const QString &roomId)
{
    QJsonObject header;
    header.insert(QStringLiteral("format_version"), 2);
    header.insert(QStringLiteral("room_id"), roomId);
    header.insert(QStringLiteral("format"), QStringLiteral("append-jsonl"));
    const QByteArray line = QJsonDocument(header).toJson(QJsonDocument::Compact) + '\n';
    return file.write(line) == line.size();
}

bool loadHistoryFilesUnlocked(const QString &snapshotPath, const QString &journalPath,
    const QString &backupJournalPath, const QString &roomId,
    QList<MatrixTextEvent> &history)
{
    history.clear();
    struct BackupSource
    {
        QString path;
        QDateTime modified;
        bool snapshot;
    };
    QList<BackupSource> sources;
    // Insertion order breaks mtime ties: prefer the live journal over an
    // equally new snapshot, and the snapshot over an equally new .old journal.
    const auto addSource = [&sources](const QString &path, bool snapshot) {
        const QFileInfo info(path);
        if (info.exists())
            sources.append({path, info.lastModified(), snapshot});
    };
    addSource(journalPath, false);
    addSource(snapshotPath, true);
    addSource(backupJournalPath, false);
    std::stable_sort(sources.begin(), sources.end(),
        [](const BackupSource &left, const BackupSource &right) {
            return left.modified > right.modified;
        });

    for (const BackupSource &source : sources) {
        QList<MatrixTextEvent> parsed;
        QSet<QString> seenEventIds;

        if (source.snapshot) {
            QFile file(source.path);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
            if (!document.isObject())
                continue;
            const QJsonObject root = document.object();
            if (root.value(QStringLiteral("format_version")).toInt() != 1 ||
                root.value(QStringLiteral("room_id")).toString() != roomId ||
                !root.value(QStringLiteral("events")).isArray())
                continue;
            for (const QJsonValue &value : root.value(QStringLiteral("events")).toArray()) {
                if (!value.isObject())
                    continue;
                MatrixTextEvent event;
                if (eventFromJson(value.toObject(), roomId, event) && !seenEventIds.contains(event.eventId)) {
                    seenEventIds.insert(event.eventId);
                    parsed.append(event);
                }
            }
        } else {
            QFile file(source.path);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            bool headerRead = false;
            while (!file.atEnd()) {
                const QByteArray line = file.readLine().trimmed();
                if (line.isEmpty())
                    continue;
                QJsonParseError parseError;
                const QJsonDocument record = QJsonDocument::fromJson(line, &parseError);
                if (parseError.error != QJsonParseError::NoError || !record.isObject()) {
                    // A torn line (e.g. after a crash) must not make the
                    // complete room history unreadable.
                    continue;
                }
                const QJsonObject object = record.object();
                if (!headerRead) {
                    if (object.value(QStringLiteral("format_version")).toInt() != 2 ||
                        object.value(QStringLiteral("room_id")).toString() != roomId ||
                        object.value(QStringLiteral("format")).toString() != QStringLiteral("append-jsonl"))
                        break;
                    headerRead = true;
                    continue;
                }
                MatrixTextEvent event;
                if (eventFromJson(object, roomId, event) && !seenEventIds.contains(event.eventId)) {
                    seenEventIds.insert(event.eventId);
                    parsed.append(event);
                }
            }
            if (!headerRead)
                continue;
        }
        std::stable_sort(parsed.begin(), parsed.end(), chronologicalLess);
        history = std::move(parsed);
        return true;
    }
    return false;
}
}

MatrixHistoryBackup::MatrixHistoryBackup(const QString &profileDirectory,
    const QString &normalizedServerUrl, const QString &userId)
    : FProfileDirectory(profileDirectory), FNormalizedServerUrl(normalizedServerUrl), FUserId(userId)
{
}

bool MatrixHistoryBackup::saveMessageHistory(const QString &roomId,
    const QList<MatrixTextEvent> &history) const
{
    if (FProfileDirectory.isEmpty() || FNormalizedServerUrl.isEmpty() ||
        FUserId.isEmpty() || roomId.isEmpty() || history.isEmpty())
        return false;

    const QString snapshotPath = backupFilePath(roomId);
    const QString journalPath = snapshotPath + QStringLiteral(".jsonl");
    const QString journalBackupPath = journalPath + QStringLiteral(".old");
    const QString lockDirectory = QDir(FProfileDirectory).filePath(
        QStringLiteral("matrix-history-backup-locks"));
    if (!QDir().mkpath(lockDirectory) ||
        !QFile::setPermissions(lockDirectory,
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return false;
    const QString journalKey = QString::fromLatin1(QCryptographicHash::hash(
        journalPath.toUtf8(), QCryptographicHash::Sha256).toHex());
    QLockFile lock(QDir(lockDirectory).filePath(journalKey + QStringLiteral(".lock")));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(5000))
        return false;

    QList<MatrixTextEvent> combined = history;
    QList<MatrixTextEvent> existing;
    if (!loadHistoryFilesUnlocked(snapshotPath, journalPath, journalBackupPath,
            roomId, existing) &&
        (QFileInfo::exists(snapshotPath) || QFileInfo::exists(journalPath) ||
         QFileInfo::exists(journalBackupPath)))
        return false;
    combined.append(existing);
    const QList<MatrixTextEvent> sorted = uniqueSortedEvents(roomId, combined);
    if (!writeSnapshot(snapshotPath, roomId, sorted))
        return false;
    if (QFileInfo::exists(journalBackupPath) && !QFile::remove(journalBackupPath))
        return false;
    if (QFileInfo::exists(journalPath) &&
        !QFile::rename(journalPath, journalBackupPath))
        return false;
    return true;
}

bool MatrixHistoryBackup::appendMessageHistory(const QString &roomId,
    const QList<MatrixTextEvent> &events) const
{
    if (FProfileDirectory.isEmpty() || FNormalizedServerUrl.isEmpty() ||
        FUserId.isEmpty() || roomId.isEmpty() || events.isEmpty())
        return false;

    const QString snapshotPath = backupFilePath(roomId);
    const QString journalPath = snapshotPath + QStringLiteral(".jsonl");
    const QString journalKey = QString::fromLatin1(QCryptographicHash::hash(
        journalPath.toUtf8(), QCryptographicHash::Sha256).toHex());
    const QString lockDirectory = QDir(FProfileDirectory).filePath(
        QStringLiteral("matrix-history-backup-locks"));
    if (!QDir().mkpath(lockDirectory) ||
        !QFile::setPermissions(lockDirectory,
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return false;
    const QString lockPath = QDir(lockDirectory).filePath(journalKey + QStringLiteral(".lock"));
    QLockFile lock(lockPath);
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(5000))
        return false;

    const bool journalExists = QFileInfo::exists(journalPath);
    if (journalExists) {
        QFile journal(journalPath);
        if (!journal.open(QIODevice::ReadWrite | QIODevice::Append))
            return false;
        if (journal.size() > 0) {
            journal.seek(journal.size() - 1);
            if (journal.read(1) != QByteArrayLiteral("\n")) {
                journal.seek(journal.size());
                if (journal.write("\n", 1) != 1)
                    return false;
            }
        }
        for (const MatrixTextEvent &event : events) {
            if (event.roomId != roomId || event.eventId.isEmpty())
                continue;
            const QByteArray line = eventJournalLine(event);
            if (journal.write(line) != line.size())
                return false;
        }
        return journal.flush();
    }

    QList<MatrixTextEvent> legacyEvents;
    if (QFileInfo::exists(snapshotPath) &&
        !loadHistoryFilesUnlocked(snapshotPath, journalPath,
            journalPath + QStringLiteral(".old"), roomId, legacyEvents))
        return false;
    const QFileInfo directoryInfo(journalPath);
    if (!directoryInfo.dir().mkpath(QStringLiteral(".")) ||
        !QFile::setPermissions(directoryInfo.dir().absolutePath(),
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return false;
    QFile journal(journalPath);
    if (!journal.open(QIODevice::WriteOnly | QIODevice::Append) ||
        !writeJournalHeader(journal, roomId))
        return false;
    for (const MatrixTextEvent &event : legacyEvents) {
        const QByteArray line = eventJournalLine(event);
        if (journal.write(line) != line.size())
            return false;
    }
    for (const MatrixTextEvent &event : events) {
        if (event.roomId != roomId || event.eventId.isEmpty())
            continue;
        const QByteArray line = eventJournalLine(event);
        if (journal.write(line) != line.size())
            return false;
    }
    if (!journal.flush() ||
        !QFile::setPermissions(journalPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        return false;
    if (!legacyEvents.isEmpty() && !QFile::remove(snapshotPath))
        return false;
    return true;
}

bool MatrixHistoryBackup::loadMessageHistory(const QString &roomId,
    QList<MatrixTextEvent> &history) const
{
    history.clear();
    if (FProfileDirectory.isEmpty() || FNormalizedServerUrl.isEmpty() ||
        FUserId.isEmpty() || roomId.isEmpty())
        return false;

    const QString snapshotPath = backupFilePath(roomId);
    const QString journalPath = snapshotPath + QStringLiteral(".jsonl");
    const QString backupJournalPath = journalPath + QStringLiteral(".old");
    const QString journalKey = QString::fromLatin1(QCryptographicHash::hash(
        journalPath.toUtf8(), QCryptographicHash::Sha256).toHex());
    const QString lockDirectory = QDir(FProfileDirectory).filePath(
        QStringLiteral("matrix-history-backup-locks"));
    if (!QDir().mkpath(lockDirectory))
        return false;
    QLockFile lock(QDir(lockDirectory).filePath(journalKey + QStringLiteral(".lock")));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(5000))
        return false;

    return loadHistoryFilesUnlocked(snapshotPath, journalPath, backupJournalPath,
        roomId, history);
}

QString MatrixHistoryBackup::backupFilePath(const QString &roomId) const
{
    if (FProfileDirectory.isEmpty() || FNormalizedServerUrl.isEmpty() || FUserId.isEmpty() || roomId.isEmpty())
        return QString();
    const QString directory = QDir(FProfileDirectory).filePath(
        QStringLiteral("matrix-history-backup/%1/%2")
            .arg(hashString(FNormalizedServerUrl), hashString(FUserId)));
    return QDir(directory).filePath(hashString(roomId) + QStringLiteral(".json"));
}

QString MatrixHistoryBackup::hashString(const QString &value) const
{
    return QString::fromLatin1(QCryptographicHash::hash(value.toUtf8(),
        QCryptographicHash::Sha256).toHex());
}

QString MatrixHistoryBackup::dayMarkerPath(const QString &roomId, const QString &dayKey) const
{
    const QString snapshotPath = backupFilePath(roomId);
    if (snapshotPath.isEmpty() || dayKey.isEmpty())
        return QString();
    return QDir(snapshotPath + QStringLiteral(".done"))
        .filePath(hashString(dayKey) + QStringLiteral(".marker"));
}

bool MatrixHistoryBackup::isDayBackedUp(const QString &roomId, const QString &dayKey) const
{
    const QString markerPath = dayMarkerPath(roomId, dayKey);
    return !markerPath.isEmpty() && QFileInfo::exists(markerPath);
}

bool MatrixHistoryBackup::markDayBackedUp(const QString &roomId, const QString &dayKey) const
{
    const QString markerPath = dayMarkerPath(roomId, dayKey);
    if (markerPath.isEmpty())
        return false;
    const QFileInfo fileInfo(markerPath);
    if (!fileInfo.dir().mkpath(QStringLiteral(".")))
        return false;
    QSaveFile file(markerPath);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.commit();
}
