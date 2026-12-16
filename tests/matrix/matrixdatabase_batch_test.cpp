// Regression tests for batched timeline writes: duplicate events must not
// create duplicate materialized rows, and sync_token is written at insert time.
#include "matrixdatabase.h"

#include <QCoreApplication>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <iostream>

namespace
{
int fail(const char *message)
{
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

MatrixTimelineEvent makeEvent(const QString &roomId, const QString &eventId,
    qint64 timestamp, const QString &content)
{
    MatrixTimelineEvent event;
    event.roomId = roomId;
    event.eventId = eventId;
    event.eventType = QStringLiteral("m.room.message");
    event.sender = QStringLiteral("@sender:example.org");
    event.originTs = timestamp;
    event.messageType = QStringLiteral("m.text");
    event.content = content;
    return event;
}

qlonglong scalarQuery(const QString &databasePath, const QString &connectionName,
                      const QString &sql)
{
    QSqlDatabase observer = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
        connectionName);
    observer.setDatabaseName(databasePath);
    if (!observer.open())
        return -1;
    QSqlQuery query(observer);
    const qlonglong result = query.exec(sql) && query.next()
        ? query.value(0).toLongLong() : -1;
    observer.close();
    QSqlDatabase::removeDatabase(connectionName);
    return result;
}
}

// Duplicated event IDs in one sync batch must not duplicate rows, and the
// cursor must still advance.
static int runPersistSyncBatchDuplicateEventsTest()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create temporary sync-batch profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@batch-test:example.org")))
        return fail("could not open temporary sync-batch database");

    const QString roomId = QStringLiteral("!duplicates:example.org");
    const QString dbPath = profile.filePath(QStringLiteral("matrix.db"));
    MatrixTimelineEvent target = makeEvent(roomId, QStringLiteral("$target"),
        1699999999999LL, QStringLiteral("edited message"));
    MatrixTimelineEvent edit = makeEvent(roomId, QStringLiteral("$edit-1"),
        1700000000000LL, QStringLiteral("replacement body"));
    edit.metadata.insert(QStringLiteral("relation_type"), QStringLiteral("m.replace"));
    edit.metadata.insert(QStringLiteral("related_event_id"), target.eventId);
    MatrixTimelineEvent plain = makeEvent(roomId, QStringLiteral("$plain-1"),
        1700000000100LL, QStringLiteral("plain message"));

    QList<MatrixTimelineEvent> batch{target, edit, plain, edit, plain, edit, target};
    if (!database.persistSyncBatch(batch, QStringLiteral("s_batch_2")))
        return fail("persistSyncBatch must accept duplicated event IDs");
    if (database.nextBatch() != QStringLiteral("s_batch_2"))
        return fail("persistSyncBatch must write the sync cursor with duplicates");
    if (scalarQuery(dbPath, QStringLiteral("batch-timeline"),
            QStringLiteral("SELECT COUNT(*) FROM timeline_events WHERE room_id = '%1'")
                .arg(roomId)) != 3)
        return fail("duplicated IDs must not create second timeline rows");
    if (scalarQuery(dbPath, QStringLiteral("batch-messages"),
            QStringLiteral("SELECT COUNT(*) FROM messages WHERE room_id = '%1'")
                .arg(roomId)) != 3)
        return fail("duplicated IDs must not duplicate materialized messages");
    if (scalarQuery(dbPath, QStringLiteral("batch-relations"),
            QStringLiteral("SELECT COUNT(*) FROM timeline_relations")) != 1)
        return fail("duplicated IDs must not duplicate relation rows");
    if (!database.persistSyncBatch(batch, QStringLiteral("s_batch_3")) ||
            database.nextBatch() != QStringLiteral("s_batch_3"))
        return fail("re-persisting a batch must stay idempotent and advance the cursor");

    database.close();
    return 0;
}

// appendTimelineEvents must deduplicate without a COUNT pre-query and write
// sync_token at insert time (checked through a second SQLite connection).
static int runAppendTimelineEventsSyncTokenTest()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create temporary append-batch profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@append-test:example.org")))
        return fail("could not open temporary append-batch database");

    const QString roomId = QStringLiteral("!append-duplicates:example.org");
    const QString dbPath = profile.filePath(QStringLiteral("matrix.db"));
    const MatrixTimelineEvent first = makeEvent(roomId, QStringLiteral("$append-1"),
        1700000000500LL, QStringLiteral("first"));
    const MatrixTimelineEvent second = makeEvent(roomId, QStringLiteral("$append-2"),
        1700000000600LL, QStringLiteral("second"));
    const QList<MatrixTimelineEvent> batch{first, first, second, first};
    if (!database.appendTimelineEvents(roomId, batch) ||
            !database.appendTimelineEvents(roomId, batch))
        return fail("appendTimelineEvents must accept duplicated event IDs");
    if (scalarQuery(dbPath, QStringLiteral("append-count"),
            QStringLiteral("SELECT COUNT(*) FROM timeline_events WHERE room_id = '%1'")
                .arg(roomId)) != 2)
        return fail("appendTimelineEvents must store each event ID exactly once");
    if (scalarQuery(dbPath, QStringLiteral("append-token"),
            QStringLiteral("SELECT sync_token FROM timeline_events "
                           "WHERE room_id = '%1' AND event_id = '$append-1'").arg(roomId))
            != 1700000000500LL)
        return fail("sync_token must be written at insert time");
    if (scalarQuery(dbPath, QStringLiteral("append-messages"),
            QStringLiteral("SELECT COUNT(*) FROM messages WHERE room_id = '%1'")
                .arg(roomId)) != 2)
        return fail("duplicated events must not duplicate materialized messages");

    const MatrixHistoryPageResult page = database.loadHistoryPage(roomId, 30);
    if (!page.success || page.events.size() != 2 ||
            page.events.at(0).eventId != first.eventId ||
            page.events.at(1).eventId != second.eventId)
        return fail("appendTimelineEvents must keep chronological deduplicated history");

    database.close();
    return 0;
}

// A profile database created before sync_token existed must be migrated;
// otherwise every new event insert fails until some other code path re-reads
// history (which is why images could show up only after a restart).
static int runLegacyDatabaseMigrationTest()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create temporary legacy profile directory");
    const QString dbPath = profile.filePath(QStringLiteral("matrix.db"));
    {
        QSqlDatabase legacy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
            QStringLiteral("legacy-schema-test"));
        legacy.setDatabaseName(dbPath);
        if (!legacy.open())
            return fail("could not create legacy matrix.db");
        QSqlQuery query(legacy);
        if (!query.exec(QStringLiteral(
                "CREATE TABLE timeline_events ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "room_id TEXT NOT NULL, event_id TEXT NOT NULL,"
                "event_type TEXT, sender TEXT, origin_ts INTEGER NOT NULL,"
                "message_type TEXT, content TEXT, metadata TEXT,"
                "UNIQUE(room_id, event_id))"))) {
            legacy.close();
            QSqlDatabase::removeDatabase(QStringLiteral("legacy-schema-test"));
            return fail("could not seed legacy timeline_events schema");
        }
        legacy.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("legacy-schema-test"));

    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@legacy-test:example.org")))
        return fail("could not open legacy Matrix database");
    MatrixTimelineEvent image = makeEvent(QStringLiteral("!legacy:example.org"),
        QStringLiteral("$legacy-image"), 1700000000000LL, QStringLiteral("old image"));
    image.eventType = QStringLiteral("m.room.message");
    image.messageType = QStringLiteral("m.image");
    image.metadata.insert(QStringLiteral("url"), QStringLiteral("mxc://example.org/abc"));
    if (!database.persistSyncBatch({image}, QStringLiteral("s_legacy")))
        return fail("events must persist in a migrated legacy database");
    if (scalarQuery(dbPath, QStringLiteral("legacy-token-check"),
            QStringLiteral("SELECT sync_token FROM timeline_events WHERE event_id = '$legacy-image'"))
            != 1700000000000LL)
        return fail("legacy database must gain the sync_token column");
    database.close();
    return 0;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (runPersistSyncBatchDuplicateEventsTest() != 0)
        return 1;
    if (runAppendTimelineEventsSyncTokenTest() != 0)
        return 1;
    if (runLegacyDatabaseMigrationTest() != 0)
        return 1;
    std::cout << "Matrix database batch tests passed\n";
    return 0;
}
