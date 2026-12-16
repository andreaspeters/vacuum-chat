#include "matrixdatabaseworker.h"
#include "matrixhistorybackup.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QVariantMap>

#include <iostream>

int runBatchedDeviceKeysTest(const QStringList &arguments = {});
int runBatchedMegolmPersistenceTest();
int runBatchedMegolmInvalidEntryTest();

namespace
{
int fail(const char *message)
{
    std::cerr << message << '\n';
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

bool hasExpectedRange(const QList<MatrixTimelineEvent> &events, int first, int last)
{
    if (events.size() != last - first + 1)
        return false;
    for (int i = 0; i < events.size(); ++i) {
        if (events.at(i).eventId != QStringLiteral("event-%1").arg(first + i, 3, 10,
                QLatin1Char('0')))
            return false;
    }
    return true;
}

int runAccountRestoreStateTest()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create restore-state temporary profile");
    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@restore:example.org")))
        return fail("could not open restore-state database");

    MatrixRoomSyncMetadata room;
    room.roomId = QStringLiteral("!restore:example.org");
    room.name = QStringLiteral("Restored room");
    room.membership = QStringLiteral("join");
    room.roomType = QStringLiteral("m.space");
    room.roomVersion = QStringLiteral("11");
    if (!database.saveRoomSyncMetadataBatch({room}) ||
        !database.saveRoomTimelineBoundary(room.roomId, QStringLiteral("prev-cursor"), true) ||
        !database.saveRoomMembers(room.roomId, {{QStringLiteral("@member:example.org"),
            QStringLiteral("join"), QStringLiteral("Member"), QStringLiteral("mxc://avatar")},
            {QStringLiteral("@departed-member:example.org"), QStringLiteral("leave"),
            QStringLiteral("Departed"), QString()}}) ||
        !database.saveDirectRooms({room.roomId}) ||
        !database.setNextBatch(QStringLiteral("sync-cursor")) ||
        !database.saveSyncFilter(QStringLiteral("filter-id")))
        return fail("could not seed restore-state database");

    QList<MatrixStoredRoom> rooms;
    QMap<QString, QList<MatrixStoredMember>> members;
    QMap<QString, QString> previousBatches;
    QMap<QString, bool> limited;
    QSet<QString> directRooms;
    QString nextBatch;
    QString syncFilter;
    QStringList timelineRoomIds;
    if (!database.loadAccountRestoreState(rooms, members, previousBatches, limited,
            directRooms, nextBatch, syncFilter, timelineRoomIds))
        return fail("batched account restore read failed");
    if (rooms.size() != 1 || rooms.first().roomId != room.roomId ||
        rooms.first().roomType != room.roomType ||
        members.value(room.roomId).size() != 2 ||
        std::none_of(members.value(room.roomId).cbegin(), members.value(room.roomId).cend(),
            [](const MatrixStoredMember &member) {
                return member.userId == QStringLiteral("@member:example.org") &&
                    member.membership == QStringLiteral("join");
            }) ||
        std::none_of(members.value(room.roomId).cbegin(), members.value(room.roomId).cend(),
            [](const MatrixStoredMember &member) {
                return member.userId == QStringLiteral("@departed-member:example.org") &&
                    member.membership == QStringLiteral("leave");
            }) ||
        previousBatches.value(room.roomId) != QStringLiteral("prev-cursor") ||
        !limited.value(room.roomId) || !directRooms.contains(room.roomId) ||
        nextBatch != QStringLiteral("sync-cursor") || syncFilter != QStringLiteral("filter-id") ||
        !timelineRoomIds.contains(room.roomId))
        return fail("batched restore read lost or altered persisted account state");

    MatrixRoomSyncMetadata departedRoom;
    departedRoom.roomId = QStringLiteral("!departed:example.org");
    departedRoom.membership = QStringLiteral("leave");
    if (!database.saveRoomSyncMetadataBatch({departedRoom}))
        return fail("could not seed departed room restore fixture");
    timelineRoomIds = {QStringLiteral("stale-room")};
    if (!database.loadAccountRestoreState(rooms, members, previousBatches, limited,
            directRooms, nextBatch, syncFilter, timelineRoomIds) ||
        timelineRoomIds.contains(departedRoom.roomId) ||
        timelineRoomIds.contains(QStringLiteral("stale-room")))
        return fail("timeline restore IDs must be refreshed and exclude departed rooms");
    database.close();
    return 0;
}

int runVerificationMacKeyBatchTest()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create verification MAC temporary profile");
    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    const QString userId = QStringLiteral("@verify:example.org");
    const QString deviceId = QStringLiteral("DEVICE");
    if (!database.openForAccount(QStringLiteral("https://example.org"), userId))
        return fail("could not open verification MAC test database");
    const QByteArray deviceJson = QByteArrayLiteral("{\"device_id\":\"DEVICE\",\"keys\":{\"ed25519:DEVICE\":\"ed-key\"}}");
    const QByteArray masterJson = QByteArrayLiteral("{\"keys\":{\"ed25519:master\":\"master-key\"}}");
    const QByteArray selfSigningJson = QByteArrayLiteral("{\"keys\":{\"ed25519:self\":\"self-key\"}}");
    const QByteArray userSigningJson = QByteArrayLiteral("{\"keys\":{\"ed25519:user\":\"user-key\"}}");
    if (!database.saveDeviceKeys(userId, deviceId, deviceJson) ||
        !database.saveCrossSigningKey(userId, QStringLiteral("master"), masterJson) ||
        !database.saveCrossSigningKey(userId, QStringLiteral("self_signing"), selfSigningJson) ||
        !database.saveCrossSigningKey(userId, QStringLiteral("user_signing"), userSigningJson))
        return fail("could not seed verification MAC key records");
    QByteArray loadedDevice;
    QMap<QString, QByteArray> loadedCrossSigning;
    if (!database.loadVerificationMacKeys(userId, deviceId, loadedDevice, loadedCrossSigning) ||
        loadedDevice != deviceJson || loadedCrossSigning.size() != 3 ||
        loadedCrossSigning.value(QStringLiteral("master")) != masterJson ||
        loadedCrossSigning.value(QStringLiteral("self_signing")) != selfSigningJson ||
        loadedCrossSigning.value(QStringLiteral("user_signing")) != userSigningJson)
        return fail("batched verification MAC read must return device and all cached signing keys");
    QByteArray missingDevice;
    QMap<QString, QByteArray> missingDeviceCrossSigning;
    if (!database.loadVerificationMacKeys(userId, QStringLiteral("MISSING"),
            missingDevice, missingDeviceCrossSigning) || !missingDevice.isEmpty() ||
        missingDeviceCrossSigning.size() != 3)
        return fail("batched verification MAC read must still return signing keys without device row");
    database.close();
    return 0;
}

int runDeviceTrustBatchReadTest()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create device-trust batch temporary profile");
    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    const QString localUser = QStringLiteral("@trust-batch:example.org");
    if (!database.openForAccount(QStringLiteral("https://example.org"), localUser) ||
        !database.saveDeviceTrust(localUser, QStringLiteral("VERIFIED"),
            QStringLiteral("ed-verified"), QStringLiteral("verified")) ||
        !database.saveDeviceTrust(QStringLiteral("@other:example.org"), QStringLiteral("VERIFIED"),
            QStringLiteral("ed-other"), QStringLiteral("verified")) ||
        !database.saveDeviceTrust(localUser, QStringLiteral("CHANGED"),
            QStringLiteral("ed-changed"), QStringLiteral("verified")))
        return fail("could not seed device-trust batch records");
    QMap<QString, bool> changed;
    if (!database.saveDeviceKeysBatch(localUser, {
            {QStringLiteral("CHANGED"), QByteArrayLiteral("{\"device_id\":\"CHANGED\",\"keys\":{\"ed25519:CHANGED\":\"ed-replaced\"}}")}}, changed))
        return fail("could not trigger changed-device trust revocation");
    const QList<MatrixVerifiedDeviceTrustRequest> requests{
        {localUser, QStringLiteral("VERIFIED")},
        {localUser, QStringLiteral("UNVERIFIED")},
        {QStringLiteral("@other:example.org"), QStringLiteral("VERIFIED")},
        {localUser, QStringLiteral("CHANGED")}};
    QList<bool> states;
    if (!database.deviceVerificationStates(requests, states))
        return fail("batched trust lookup query must execute successfully");
    if (states != QList<bool>{true, false, true, false}) {
        std::cerr << "device trust batch result count=" << states.size();
        for (bool state : states)
            std::cerr << ' ' << state;
        std::cerr << '\n';
        return fail("batched trust lookup must preserve input order and key-change revocation");
    }
    QList<bool> emptyStates{true};
    if (!database.deviceVerificationStates({}, emptyStates) || !emptyStates.isEmpty())
        return fail("empty device-trust batch must succeed with an empty result");
    QList<MatrixVerifiedDeviceTrustRequest> largeRequests;
    for (int i = 0; i < 501; ++i)
        largeRequests.append({localUser, QStringLiteral("VERIFIED")});
    QList<bool> largeStates;
    if (!database.deviceVerificationStates(largeRequests, largeStates) ||
        largeStates.size() != largeRequests.size() ||
        std::any_of(largeStates.cbegin(), largeStates.cend(), [](bool state) { return !state; }))
        return fail("batched device trust lookup must chunk requests below SQLite bind limits");
    database.close();
    return 0;
}

int runMegolmSessionSaveBatchTest()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create Megolm batch temporary profile");
    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@megolm-batch:example.org")))
        return fail("could not open Megolm batch test database");
    const MatrixInboundMegolmSession first{QStringLiteral("$batch-1"),
        QStringLiteral("!batch:example.org"), QStringLiteral("sender-1"),
        QByteArrayLiteral("pickle-1"), QStringLiteral("claimed-1"), QStringLiteral("[\"sender-1\"]")};
    const MatrixInboundMegolmSession second{QStringLiteral("$batch-2"),
        QStringLiteral("!batch:example.org"), QStringLiteral("sender-2"),
        QByteArrayLiteral("pickle-2"), QStringLiteral("claimed-2"), QStringLiteral("[\"sender-2\"]")};
    if (!database.saveMegolmSessionsBatch({first, second}))
        return fail("batched inbound Megolm sessions must persist");
    for (const MatrixInboundMegolmSession &expected : {first, second}) {
        QString roomId;
        QString senderKey;
        QByteArray pickle;
        QString claimedEd25519;
        QString forwardingChain;
        if (!database.loadMegolmSession(expected.sessionId, roomId, senderKey, pickle,
                &claimedEd25519, &forwardingChain) || roomId != expected.roomId ||
            senderKey != expected.senderKey || pickle != expected.pickle ||
            claimedEd25519 != expected.claimedEd25519 || forwardingChain != expected.forwardingChainJson)
            return fail("batched inbound Megolm session fields must round-trip");
    }
    if (database.saveMegolmSessionsBatch({first, MatrixInboundMegolmSession{}}))
        return fail("invalid batched Megolm session must reject the entire batch");
    QString unchangedRoom;
    QString unchangedSender;
    QByteArray unchangedPickle;
    if (!database.loadMegolmSession(first.sessionId, unchangedRoom, unchangedSender, unchangedPickle) ||
        unchangedPickle != first.pickle)
        return fail("rejected Megolm batch must leave previously stored session intact");
    database.close();
    return 0;
}

}

int runHistoryPaginationTest()
{
	QTemporaryDir databaseProfileDirectory;
    if (!databaseProfileDirectory.isValid())
        return fail("could not create temporary profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(databaseProfileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
                                 QStringLiteral("@test:example.org")))
        return fail("could not open temporary Matrix database");

    const QString roomId = QStringLiteral("!history:example.org");
    QList<MatrixTimelineEvent> events;
    for (int i = 0; i < 65; ++i) {
        // Adjacent events deliberately share timestamps to exercise the event-ID tie-breaker.
        const QString eventId = QStringLiteral("event-%1").arg(i, 3, 10, QLatin1Char('0'));
        events.append(makeEvent(roomId, eventId, 1700000000000LL + i / 2,
            QStringLiteral("message %1").arg(i)));
    }
    const MatrixTimelineEvent existingRoomEvent = makeEvent(QStringLiteral("!empty-sync:example.org"),
        QStringLiteral("event-preserved-empty-sync"), 1700000000100LL,
        QStringLiteral("existing room event"));
    if (!database.appendTimelineEvents(existingRoomEvent.roomId, {existingRoomEvent}))
        return fail("could not seed pre-existing event for empty sync test");
    if (!database.persistSyncBatch({}, QStringLiteral("empty-sync-batch")))
        return fail("empty sync batch must persist cursor without an event handoff");
    const QList<MatrixTimelineEvent> existingRoomsAfterBatches = database.getEvents(existingRoomEvent.roomId);
    if (existingRoomsAfterBatches.size() != 1 ||
        existingRoomsAfterBatches.first().eventId != existingRoomEvent.eventId ||
        database.nextBatch() != QStringLiteral("empty-sync-batch"))
        return fail("empty sync batch must advance cursor and leave event data untouched");
    MatrixRoomSyncMetadata preservedRoom;
    preservedRoom.roomId = roomId;
    preservedRoom.membership = QStringLiteral("join");
    preservedRoom.roomType = QStringLiteral("m.space");
    preservedRoom.roomVersion = QStringLiteral("11");
    if (!database.saveRoomSyncMetadataBatch({preservedRoom}))
        return fail("could not seed room type metadata preservation fixture");
    MatrixRoomSyncMetadata partialRoom;
    partialRoom.roomId = roomId;
    partialRoom.name = QStringLiteral("room with partial sync state");
    partialRoom.membership = QStringLiteral("join");
    if (!database.saveRoomSyncMetadataBatch({partialRoom}))
        return fail("partial room sync metadata update should preserve room type fields");
    const QList<MatrixStoredRoom> storedRooms = database.roomStates();
    const auto preserved = std::find_if(storedRooms.cbegin(), storedRooms.cend(),
        [&roomId](const MatrixStoredRoom &room) { return room.roomId == roomId; });
    if (preserved == storedRooms.cend() || preserved->roomType != QStringLiteral("m.space"))
        return fail("partial room sync metadata update must preserve existing room type");
    MatrixSyncRoomType roomTypeUpdate;
    roomTypeUpdate.roomId = roomId;
    roomTypeUpdate.roomType = QStringLiteral("m.space.updated");
    roomTypeUpdate.roomVersion = QStringLiteral("12");
    MatrixSyncStateBatch roomTypeBatch;
    roomTypeBatch.roomTypes.append(roomTypeUpdate);
    if (!database.saveSyncStateBatch(roomTypeBatch))
        return fail("room type sync-state batch must persist");
    const QList<MatrixStoredRoom> roomTypeUpdatedRooms = database.roomStates();
    const auto roomTypeUpdated = std::find_if(roomTypeUpdatedRooms.cbegin(),
        roomTypeUpdatedRooms.cend(), [&roomId](const MatrixStoredRoom &room) {
            return room.roomId == roomId;
        });
    if (roomTypeUpdated == roomTypeUpdatedRooms.cend() ||
        roomTypeUpdated->roomType != QStringLiteral("m.space.updated") ||
        roomTypeUpdated->name != partialRoom.name ||
        roomTypeUpdated->membership != partialRoom.membership)
        return fail("room type sync-state update must retain the room metadata row");
    if (!database.appendTimelineEvents(roomId, events))
        return fail("could not seed synthetic timeline events");

    QList<MatrixTimelineEvent> updatedEvents;
    for (int index = 0; index < 10; ++index) {
        MatrixTimelineEvent updated = events.at(index);
        updated.content = QStringLiteral("updated %1").arg(index);
        updated.metadata.insert(QStringLiteral("decryption_status"), QStringLiteral("decrypted"));
        updatedEvents.append(updated);
    }
    if (!database.updateTimelineEvents(updatedEvents))
        return fail("could not update a batch of decrypted timeline events");
    const MatrixHistoryPageResult updatedPage = database.loadHistoryPage(roomId, 30,
        events.at(10).originTs, events.at(10).eventId);
    if (!updatedPage.success || updatedPage.events.size() != 10)
        return fail("batched timeline updates must preserve the existing event rows");
    for (int index = 0; index < updatedPage.events.size(); ++index)
        if (updatedPage.events.at(index).content != QStringLiteral("updated %1").arg(index) ||
            updatedPage.events.at(index).metadata.value(QStringLiteral("decryption_status")).toString() !=
                QStringLiteral("decrypted"))
            return fail("batched timeline updates must persist message content and metadata");

    const QString syncRoomId = QStringLiteral("!sync-persist:example.org");
    MatrixTimelineEvent ignoredRedaction = makeEvent(syncRoomId,
        QStringLiteral("event-ignored-redaction"), 1700000000105LL,
        QStringLiteral("this event ID was already stored"));
    if (!database.appendTimelineEvents(syncRoomId, {ignoredRedaction}))
        return fail("could not seed pre-existing sync event for duplicate regression test");
    ignoredRedaction.content = QStringLiteral("replacement payload");
    const MatrixTimelineEvent newSyncEvent = makeEvent(syncRoomId,
        QStringLiteral("event-new-sync"), 1700000000106LL,
        QStringLiteral("new sync event"));
    if (!database.persistSyncBatch({ignoredRedaction, newSyncEvent},
            QStringLiteral("next-sync-batch")))
        return fail("sync persistence must succeed when the batch includes duplicate events");
    const MatrixHistoryPageResult afterSync = database.loadHistoryPage(syncRoomId, 30);
    bool duplicateUnchanged = false;
    bool newEventPersisted = false;
    for (const MatrixTimelineEvent &event : afterSync.events) {
        if (event.eventId == ignoredRedaction.eventId)
            duplicateUnchanged = event.content == QStringLiteral("this event ID was already stored");
        if (event.eventId == newSyncEvent.eventId)
            newEventPersisted = event.content == newSyncEvent.content;
    }
    if (database.nextBatch() != QStringLiteral("next-sync-batch") ||
        !duplicateUnchanged || !newEventPersisted)
        return fail("sync batches must ignore duplicate rows and persist new events with their cursor");

    MatrixMegolmDecryption megolm;
    megolm.sessionId = QStringLiteral("combined-session");
    megolm.eventId = QStringLiteral("$combined-event");
    megolm.roomId = syncRoomId;
    megolm.senderKey = QStringLiteral("combined-sender");
    megolm.pickle = QByteArrayLiteral("combined-pickle");
    QList<MatrixMegolmDecryption> megolmBatch{megolm};
    QList<MatrixTimelineEvent> emptySyncEvents;
    const MatrixSyncStateBatch emptyState;
    if (!database.persistSyncBatch(emptySyncEvents, QStringLiteral("combined-sync-batch"),
            emptyState, {}, megolmBatch))
        return fail("combined sync persistence must atomically save cursor, metadata, and Megolm state");
    if (database.nextBatch() != QStringLiteral("combined-sync-batch"))
        return fail("combined sync persistence must publish the sync cursor");
    QString combinedRoom;
    QString combinedSender;
    QByteArray combinedPickle;
    if (!database.loadMegolmSession(megolm.sessionId, combinedRoom, combinedSender,
            combinedPickle) || combinedRoom != megolm.roomId ||
        combinedSender != megolm.senderKey || combinedPickle != megolm.pickle)
        return fail("combined sync persistence must save its Megolm session state");

    const MatrixSyncStateBatch emptyTransactionState;
    if (!database.beginSyncMetadataBatch() || !database.saveSyncStateBatch(emptyTransactionState) ||
        !database.commitSyncMetadataBatch())
        return fail("an empty sync metadata transaction must remain committable");

    const QByteArray pickleOne = QByteArrayLiteral("test-pickle-one");
    const QByteArray pickleTwo = QByteArrayLiteral("test-pickle-two");
    if (!database.saveMegolmSession(QStringLiteral("session-one"), roomId,
            QStringLiteral("sender-key-one"), pickleOne, QStringLiteral("claimed-one"),
            QStringLiteral("[\"forward-one\"]")) ||
        !database.saveMegolmSession(QStringLiteral("session-two"), roomId,
            QStringLiteral("sender-key-two"), pickleTwo, QStringLiteral("claimed-two"),
            QStringLiteral("[\"forward-two\"]")))
        return fail("could not seed Megolm session batch fixture");
    QMap<QString, QString> sessionRooms;
    QMap<QString, QString> sessionSenderKeys;
    QMap<QString, QByteArray> sessionPickles;
    if (!database.loadMegolmSessions({QStringLiteral("session-one"),
            QStringLiteral("session-two"), QStringLiteral("session-one"),
            QStringLiteral("missing-session")}, sessionRooms, sessionSenderKeys, sessionPickles) ||
        sessionPickles.size() != 2 ||
        sessionPickles.value(QStringLiteral("session-one")) != pickleOne ||
        sessionPickles.value(QStringLiteral("session-two")) != pickleTwo ||
        sessionRooms.value(QStringLiteral("session-one")) != roomId ||
        sessionSenderKeys.value(QStringLiteral("session-two")) != QStringLiteral("sender-key-two"))
        return fail("Megolm session batch load must deduplicate IDs and return stored session contexts");

    const QString senderQueryRoomId = QStringLiteral("!sender-query:example.org");
    MatrixTimelineEvent targetSenderEvent = makeEvent(senderQueryRoomId,
        QStringLiteral("event-target-sender"), 1700000000100LL, QStringLiteral("target sender message"));
    MatrixTimelineEvent otherSenderEvent = makeEvent(senderQueryRoomId, QStringLiteral("event-other"),
        1700000000101LL, QStringLiteral("other sender message"));
    otherSenderEvent.sender = QStringLiteral("@other:example.org");
    if (!database.appendTimelineEvents(senderQueryRoomId, {targetSenderEvent, otherSenderEvent}))
        return fail("could not seed a second sender in a separate query room");
    const QList<MatrixTimelineEvent> senderEvents = database.eventsForSender(
        senderQueryRoomId, QStringLiteral("@sender:example.org"));
    if (senderEvents.size() != 1 || senderEvents.first().eventId != targetSenderEvent.eventId)
        return fail("sender-scoped history query must omit events from other room members");

    const MatrixHistoryPageResult latest = database.loadHistoryPage(roomId, 30);
    if (!latest.success || !latest.hasMore || !hasExpectedRange(latest.events, 35, 64))
        return fail("latest page must contain events 35..64 in chronological order");

    const QList<MatrixTimelineEvent> latestViaGetEvents = database.getEvents(roomId, 30);
    if (!hasExpectedRange(latestViaGetEvents, 35, 64))
        return fail("getEvents must use the bounded latest-history page");

    const MatrixHistoryPageResult oversized = database.loadHistoryPage(roomId, 1000);
    if (!oversized.success || !oversized.hasMore ||
        !hasExpectedRange(oversized.events, 35, 64))
        return fail("oversized request must remain bounded to the newest 30 events");

    const MatrixHistoryPageResult older = database.loadHistoryPage(roomId, 30,
        latest.events.first().originTs, latest.events.first().eventId);
    if (!older.success || !older.hasMore || !hasExpectedRange(older.events, 5, 34))
        return fail("older page must contain events 5..34 without crossing its cursor");

    const MatrixHistoryPageResult oldest = database.loadHistoryPage(roomId, 30,
        older.events.first().originTs, older.events.first().eventId);
    if (!oldest.success || oldest.hasMore || !hasExpectedRange(oldest.events, 0, 4))
        return fail("final page must contain the five oldest events and report exhaustion");

    const MatrixHistoryPageResult empty = database.loadHistoryPage(
        QStringLiteral("!empty:example.org"), 30);
    if (!empty.success || empty.hasMore || !empty.events.isEmpty())
        return fail("empty room must be a successful exhausted page");

    if (database.loadHistoryPage(roomId, 0).success)
        return fail("zero page size must be rejected");
    if (database.loadHistoryPage(roomId, 30, latest.events.first().originTs,
            QString()).success)
        return fail("incomplete keyset cursor must be rejected");

    const QString legacyImageRoomId = QStringLiteral("!legacy-image-cache:example.org");
    MatrixTimelineEvent legacyImage;
    legacyImage.roomId = legacyImageRoomId;
    legacyImage.eventId = QStringLiteral("$cached-image");
    legacyImage.eventType = QStringLiteral("m.room.message");
    legacyImage.sender = QStringLiteral("@sender:example.org");
    legacyImage.originTs = 1700000000100LL;
    legacyImage.messageType = QStringLiteral("m.image");
    legacyImage.content = QStringLiteral("image.png");
    const QString legacyImageUrl = QStringLiteral("mxc://media.example.org/cached-image");
    legacyImage.metadata.insert(QStringLiteral("url"), legacyImageUrl);
    if (!database.appendTimelineEvents(legacyImageRoomId, {legacyImage}))
        return fail("could not seed a legacy cached image without duplicated msgtype metadata");
    const MatrixHistoryPageResult cachedImagePage = database.loadHistoryPage(legacyImageRoomId, 30);
    if (!cachedImagePage.success || cachedImagePage.events.size() != 1 ||
        cachedImagePage.events.first().messageType != QStringLiteral("m.image") ||
        cachedImagePage.events.first().metadata.value(QStringLiteral("msgtype")).toString() !=
            QStringLiteral("m.image") ||
        cachedImagePage.events.first().metadata.value(QStringLiteral("url")).toString() != legacyImageUrl)
        return fail("legacy cached image page must restore both msgtype and media URL");
    const QList<MatrixTimelineEvent> cachedImageEvents = database.getEvents(legacyImageRoomId);
    if (cachedImageEvents.size() != 1 ||
        cachedImageEvents.first().metadata.value(QStringLiteral("msgtype")).toString() !=
            QStringLiteral("m.image") ||
        cachedImageEvents.first().metadata.value(QStringLiteral("url")).toString() != legacyImageUrl)
        return fail("SQLite room-history replay must restore image type and URL before rendering");

    database.close();
    if (database.loadHistoryPage(roomId, 30).success)
        return fail("closed database must report a history-page failure");

    QTemporaryDir workerProfileDirectory;
    if (!workerProfileDirectory.isValid())
        return fail("could not create temporary worker profile directory");
    MatrixDatabaseWorker worker;
    const QString serverUrl = QStringLiteral("https://worker.example.org");
    const QString userId = QStringLiteral("@worker:example.org");
    if (!worker.openForAccount(workerProfileDirectory.path(), serverUrl, userId))
        return fail("worker could not open its temporary Matrix database");
    bool workerSeeded = false;
    worker.execute([&](MatrixDatabase &workerDatabase) {
        workerSeeded = workerDatabase.appendTimelineEvents(roomId, events);
    });
    if (!workerSeeded)
        return fail("could not seed worker database");

    QList<MatrixTimelineEvent> workerInitialHistory;
    int historySignals = 0;
    QObject::connect(&worker, &MatrixDatabaseWorker::historyLoaded,
        [&](const QString &loadedRoomId, const QList<MatrixTimelineEvent> &loadedEvents) {
            if (loadedRoomId == roomId)
                workerInitialHistory = loadedEvents;
            ++historySignals;
        });
    worker.loadHistory(workerProfileDirectory.path(), serverUrl, userId, roomId);
    if (historySignals != 1 || !hasExpectedRange(workerInitialHistory, 35, 64))
        return fail("initial worker history must contain only the newest 30 events");

    MatrixHistoryPageResult workerPage;
    QString workerRoomId;
    int pageSignals = 0;
    QObject::connect(&worker, &MatrixDatabaseWorker::historyPageLoaded,
        [&](const QString &loadedRoomId, const MatrixHistoryPageResult &result) {
            workerRoomId = loadedRoomId;
            workerPage = result;
            ++pageSignals;
        });
    worker.loadHistoryPage(workerProfileDirectory.path(), serverUrl, userId, roomId, 30);
    if (pageSignals != 1 || workerRoomId != roomId || !workerPage.success ||
        !workerPage.hasMore || !hasExpectedRange(workerPage.events, 35, 64))
        return fail("worker must emit the newest 30 events in chronological order");

    worker.loadHistoryPage(workerProfileDirectory.path(), serverUrl, userId, roomId, 30,
        workerPage.events.first().originTs, workerPage.events.first().eventId);
    if (pageSignals != 2 || !workerPage.success || !workerPage.hasMore ||
        !hasExpectedRange(workerPage.events, 5, 34))
        return fail("worker must emit the next older page without crossing its cursor");

    worker.loadHistoryPage(workerProfileDirectory.path(), serverUrl, userId, roomId, 30,
        workerPage.events.first().originTs, workerPage.events.first().eventId);
    if (pageSignals != 3 || !workerPage.success || workerPage.hasMore ||
        !hasExpectedRange(workerPage.events, 0, 4))
        return fail("worker must report exhaustion after the oldest page");

    worker.loadHistoryPage(workerProfileDirectory.path(), serverUrl, userId, roomId, 0);
    if (pageSignals != 4 || workerPage.success)
        return fail("worker must signal an invalid page request as a failure");

    std::cout << "Matrix history pagination tests passed\n";
    return 0;
}

int runHistoryBackfillTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@test:example.org")))
        return fail("could not open temporary Matrix database");

    const QString roomId = QStringLiteral("!history:example.org");
    if (!database.saveRoomTimelineBoundary(roomId, QStringLiteral("cursor-before"), false))
        return fail("could not seed initial server history cursor");

    const MatrixTimelineEvent event = makeEvent(roomId, QStringLiteral("$history-1"),
        1700000000000LL, QStringLiteral("historical message"));
    if (!database.persistHistoryBackfillPage(roomId, {event},
            QStringLiteral("cursor-after"), false))
        return fail("could not atomically persist a backfill event and cursor");

    QString cursor;
    bool limited = true;
    if (!database.loadRoomTimelineBoundary(roomId, cursor, limited) ||
        cursor != QStringLiteral("cursor-after") || limited)
        return fail("persisted backfill cursor was not readable");

    const MatrixHistoryPageResult page = database.loadHistoryPage(roomId, 30);
    if (!page.success || page.events.size() != 1 ||
        page.events.first().eventId != event.eventId ||
        page.events.first().content != event.content)
        return fail("persisted backfill event was not readable from the local history page");

    MatrixTimelineEvent invalid = makeEvent(roomId, QString(),
        1700000001000LL, QStringLiteral("historical message"));
    if (database.persistHistoryBackfillPage(roomId, {invalid},
            QStringLiteral("must-not-advance"), false))
        return fail("invalid backfill event batch was accepted");
    if (!database.loadRoomTimelineBoundary(roomId, cursor, limited) ||
        cursor != QStringLiteral("cursor-after"))
        return fail("failed event persistence advanced the server history cursor");

    if (!database.persistHistoryBackfillPage(roomId, {}, QString(), false))
        return fail("could not persist server history exhaustion");
    if (!database.loadRoomTimelineBoundary(roomId, cursor, limited) || !cursor.isEmpty())
        return fail("server history exhaustion was not persisted as an empty cursor");

    database.close();
    return 0;
}

int runPendingEncryptedEventQueryTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@test:example.org")))
        return fail("could not open temporary Matrix database");

    const QString roomId = QStringLiteral("!encrypted:example.org");
    QList<MatrixTimelineEvent> events;
    for (int i = 0; i < 200; ++i)
        events.append(makeEvent(roomId, QStringLiteral("$plain-%1").arg(i),
            1700000000000LL + i, QStringLiteral("ordinary message")));
    const QStringList sessionIds = {QStringLiteral("target-session"),
        QStringLiteral("other-session"), QStringLiteral("target-session")};
    for (int i = 0; i < sessionIds.size(); ++i) {
        MatrixTimelineEvent encrypted = makeEvent(roomId,
            QStringLiteral("$encrypted-%1").arg(i), 1700000001000LL + i, QString());
        encrypted.eventType = QStringLiteral("m.room.encrypted");
        encrypted.metadata.insert(QStringLiteral("session_id"), sessionIds.at(i));
        encrypted.metadata.insert(QStringLiteral("ciphertext"), QStringLiteral("opaque"));
        events.append(encrypted);
    }
    if (!database.appendTimelineEvents(roomId, events))
        return fail("could not seed encrypted event query fixture");

    const QList<MatrixTimelineEvent> matching =
        database.pendingEncryptedEvents(roomId, QStringLiteral("target-session"));
    if (matching.size() != 2 ||
        matching.at(0).metadata.value(QStringLiteral("session_id")).toString() !=
            QStringLiteral("target-session") ||
        matching.at(1).metadata.value(QStringLiteral("session_id")).toString() !=
            QStringLiteral("target-session"))
        return fail("session retry query must return only matching encrypted events");

    if (database.pendingEncryptedEvents(roomId).size() != 3)
        return fail("room retry query must exclude plain timeline events");

    const QString connectionName = QStringLiteral("pending-event-plan-test");
    QStringList queryPlan;
    {
        QSqlDatabase planDatabase = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
            connectionName);
        planDatabase.setDatabaseName(profileDirectory.filePath(QStringLiteral("matrix.db")));
        if (!planDatabase.open())
            return fail("could not open Matrix database for the pending-event query-plan test");
        {
            QSqlQuery planQuery(planDatabase);
            if (!planQuery.exec(QStringLiteral(
                    "EXPLAIN QUERY PLAN SELECT room_id, event_id, event_type, sender, "
                    "origin_ts, message_type, content, metadata FROM timeline_events "
                    "WHERE room_id = '%1' AND event_type = 'm.room.encrypted' "
                    "ORDER BY origin_ts ASC, event_id ASC").arg(roomId)))
                return fail("could not inspect pending encrypted-event query plan");
            while (planQuery.next())
                queryPlan.append(planQuery.value(3).toString());
        }
        planDatabase.close();
    }
    QSqlDatabase::removeDatabase(connectionName);
    bool usesOrderedRoomTypeIndex = false;
    bool sortsWithTemporaryBtree = false;
    for (const QString &detail : queryPlan) {
        usesOrderedRoomTypeIndex = usesOrderedRoomTypeIndex ||
            detail.contains(QStringLiteral("idx_timeline_events_room_encrypted_time"));
        sortsWithTemporaryBtree = sortsWithTemporaryBtree ||
            detail.contains(QStringLiteral("USE TEMP B-TREE FOR ORDER BY"));
    }
    if (!usesOrderedRoomTypeIndex || sortsWithTemporaryBtree)
        return fail("room-wide encrypted-event retry must use the ordered room/type index without a temporary sort");

    QStringList senderQueryPlan;
    {
        QSqlDatabase planDatabase = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
            QStringLiteral("sender-event-plan-test"));
        planDatabase.setDatabaseName(profileDirectory.filePath(QStringLiteral("matrix.db")));
        if (!planDatabase.open())
            return fail("could not open Matrix database for the sender query-plan test");
        {
            QSqlQuery planQuery(planDatabase);
            if (!planQuery.exec(QStringLiteral(
                    "EXPLAIN QUERY PLAN SELECT room_id, event_id, event_type, sender, "
                    "origin_ts, message_type, content, metadata FROM timeline_events "
                    "WHERE room_id = '%1' AND sender = '@sender:example.org' "
                    "ORDER BY origin_ts ASC, event_id ASC").arg(roomId)))
                return fail("could not inspect sender-scoped history query plan");
            while (planQuery.next())
                senderQueryPlan.append(planQuery.value(3).toString());
        }
        planDatabase.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("sender-event-plan-test"));
    bool usesSenderIndex = false;
    bool senderQuerySorts = false;
    for (const QString &detail : senderQueryPlan) {
        usesSenderIndex = usesSenderIndex ||
            detail.contains(QStringLiteral("idx_timeline_events_room_sender_time"));
        senderQuerySorts = senderQuerySorts ||
            detail.contains(QStringLiteral("USE TEMP B-TREE FOR ORDER BY"));
    }
    if (!usesSenderIndex || senderQuerySorts)
        return fail("sender-scoped history must use the ordered room/sender index without a temporary sort");

    database.close();
    return 0;
}

int runDecryptedMegolmPersistenceTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary Megolm profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@test:example.org")))
        return fail("could not open temporary Megolm database");

    const QString sessionId = QStringLiteral("atomic-session");
    const QString roomId = QStringLiteral("!atomic:example.org");
    const QString senderKey = QStringLiteral("atomic-sender-key");
    const QByteArray initialPickle = QByteArrayLiteral("initial-session-pickle");
    const QByteArray advancedPickle = QByteArrayLiteral("advanced-session-pickle");
    if (!database.saveMegolmSession(sessionId, roomId, senderKey, initialPickle,
            QStringLiteral("atomic-claimed-ed25519"), QStringLiteral("[\"atomic-chain\"]")))
        return fail("could not seed an inbound Megolm session");

    bool replayDetected = true;
    if (!database.persistDecryptedMegolmEvent(sessionId, 7, QStringLiteral("$event-7"),
            roomId, senderKey, advancedPickle, replayDetected) || replayDetected)
        return fail("first decrypted event must atomically persist its index and session pickle");

    QString storedRoomId;
    QString storedSenderKey;
    QByteArray storedPickle;
    if (!database.loadMegolmSession(sessionId, storedRoomId, storedSenderKey, storedPickle) ||
        storedRoomId != roomId || storedSenderKey != senderKey || storedPickle != advancedPickle)
        return fail("decrypted event persistence must store the advanced session pickle");

    replayDetected = false;
    if (!database.persistDecryptedMegolmEvent(sessionId, 7, QStringLiteral("$different-event"),
            roomId, senderKey, QByteArrayLiteral("must-not-replace-session-pickle"), replayDetected) ||
        !replayDetected)
        return fail("a different event reusing a Megolm message index must be detected as replay");
    if (!database.loadMegolmSession(sessionId, storedRoomId, storedSenderKey, storedPickle) ||
        storedPickle != advancedPickle)
        return fail("replayed event must not replace the persisted session pickle");

    database.close();
    return 0;
}

int runCombinedSyncMegolmPersistenceTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create combined-sync profile directory");
    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@combined:example.org")))
        return fail("could not open combined-sync database");
    const QString roomId = QStringLiteral("!combined:example.org");
    const QString sessionId = QStringLiteral("combined-session");
    if (!database.saveMegolmSession(sessionId, roomId, QStringLiteral("sender-key"),
            QByteArrayLiteral("old-pickle"), QStringLiteral("claimed-ed25519"),
            QStringLiteral("[\"forwarded-key\"]")))
        return fail("could not seed combined-sync session");
    MatrixTimelineEvent event;
    event.roomId = roomId;
    event.eventId = QStringLiteral("$combined-event");
    event.eventType = QStringLiteral("m.room.message");
    event.sender = QStringLiteral("@combined:example.org");
    event.originTs = 1700000000000LL;
    event.content = QStringLiteral("decrypted body");
    event.metadata.insert(QStringLiteral("body"), event.content);
    QList<MatrixTimelineEvent> events{event};
    MatrixMegolmDecryption megolm;
    megolm.sessionId = sessionId;
    megolm.messageIndex = 7;
    megolm.eventId = event.eventId;
    megolm.roomId = roomId;
    megolm.senderKey = QStringLiteral("sender-key");
    megolm.pickle = QByteArrayLiteral("advanced-pickle");
    QList<MatrixMegolmDecryption> megolmEvents{megolm};
    MatrixRoomSyncMetadata room;
    room.roomId = roomId;
    room.name = QStringLiteral("combined room");
    room.membership = QStringLiteral("join");
    QList<MatrixRoomSyncMetadata> rooms{room};
    MatrixSyncStateBatch state;
    const QString nextBatch = QStringLiteral("combined-next-batch");
    if (!database.persistSyncBatch(events, nextBatch, state, rooms, megolmEvents))
        return fail("combined sync batch must persist timeline, metadata, Megolm, and cursor");

    const MatrixHistoryPageResult storedPage = database.loadHistoryPage(roomId, 10);
    QString storedRoom;
    QString storedSender;
    QByteArray storedPickle;
    const bool megolmLoaded = database.loadMegolmSession(sessionId, storedRoom,
        storedSender, storedPickle);
    const bool passed = storedPage.success && storedPage.events.size() == 1 &&
        storedPage.events.first().content == QStringLiteral("decrypted body") &&
        megolmEvents.first().persisted && !megolmEvents.first().replayDetected &&
        megolmLoaded && storedPickle == QByteArrayLiteral("advanced-pickle") &&
        database.nextBatch() == nextBatch;
    database.close();
    if (!passed)
        return fail("combined sync batch must commit consistent decrypted timeline and Megolm state");
    return 0;
}

namespace
{
bool check(bool condition, const char *message)
{
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

MatrixTextEvent event(const QString &room, const QString &id, const QString &sender,
    const QString &body, const QString &timestamp)
{
    MatrixTextEvent result;
    result.eventId = id;
    result.roomId = room;
    result.userId = sender;
    result.content = body;
    result.timestamp = timestamp;
    result.eventType = QStringLiteral("m.room.message");
    result.messageType = QStringLiteral("m.text");
    result.attachments = {QStringLiteral("mxc://example.org/file")};
    result.metadata.insert(QStringLiteral("formatted_body"), QStringLiteral("<b>backup</b>"));
    result.metadata.insert(QStringLiteral("sender_is_self"), sender == QStringLiteral("@me:example.org"));
    return result;
}
}

int runMatrixHistoryBackupTests()
{
    QTemporaryDir tempDir;
    if (!check(tempDir.isValid(), "temporary profile directory is available"))
        return 1;

    const QString roomId = QStringLiteral("!room:example.org");
    const QString otherRoomId = QStringLiteral("!other:example.org");
    const MatrixHistoryBackup backup(tempDir.path(), QStringLiteral("https://example.org"),
        QStringLiteral("@me:example.org"));
    const MatrixHistoryBackup otherAccount(tempDir.path(), QStringLiteral("https://example.org"),
        QStringLiteral("@other:example.org"));

    QList<MatrixTextEvent> messages = {
        event(roomId, QStringLiteral("$late"), QStringLiteral("@me:example.org"),
            QStringLiteral("later"), QStringLiteral("2000")),
        event(roomId, QStringLiteral("$early"), QStringLiteral("@alice:example.org"),
            QStringLiteral("earlier"), QStringLiteral("1000")),
        event(roomId, QStringLiteral("$early"), QStringLiteral("@alice:example.org"),
            QStringLiteral("duplicate"), QStringLiteral("1000")),
        event(otherRoomId, QStringLiteral("$other-room"), QStringLiteral("@alice:example.org"),
            QStringLiteral("wrong room"), QStringLiteral("1500"))
    };

    if (!check(backup.saveMessageHistory(roomId, messages), "backup snapshot is written atomically"))
        return 1;

    QList<MatrixTextEvent> loaded;
    if (!check(backup.loadMessageHistory(roomId, loaded), "backup snapshot can be read") ||
        !check(loaded.size() == 2, "room filter and event-ID deduplication are applied") ||
        !check(loaded.at(0).eventId == QStringLiteral("$early") &&
            loaded.at(0).content == QStringLiteral("earlier") &&
            loaded.at(1).eventId == QStringLiteral("$late"),
            "messages are ordered chronologically and preserve content") ||
        !check(loaded.at(0).userId == QStringLiteral("@alice:example.org") &&
            loaded.at(0).eventType == QStringLiteral("m.room.message") &&
            loaded.at(0).messageType == QStringLiteral("m.text") &&
            loaded.at(0).attachments.size() == 1 &&
            loaded.at(0).metadata.value(QStringLiteral("formatted_body")).toString() ==
                QStringLiteral("<b>backup</b>"),
            "sender and render metadata round-trip") ||
        !check(loaded.at(0).toBasicMessage().direction() == BasicMessage::Incoming &&
            loaded.at(1).toBasicMessage().direction() == BasicMessage::Outgoing,
            "backup conversion preserves Matrix sender direction"))
        return 1;

    if (!check(backup.backupFilePath(roomId) != backup.backupFilePath(otherRoomId) &&
        backup.backupFilePath(roomId) != otherAccount.backupFilePath(roomId),
        "backup files are isolated by room and account"))
        return 1;

#if defined(Q_OS_UNIX)
    const QFile::Permissions permissions = QFileInfo(backup.backupFilePath(roomId)).permissions();
    if (!check(!(permissions & (QFileDevice::ReadGroup | QFileDevice::WriteGroup |
            QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther |
            QFileDevice::ExeOther)), "backup file is not accessible by group or other users"))
        return 1;
#endif

    QList<MatrixTextEvent> missing;
    if (!check(!backup.loadMessageHistory(otherRoomId, missing) && missing.isEmpty(),
        "missing room backup is reported without returning stale events"))
        return 1;

    const QString appendRoom = QStringLiteral("!append:example.org");
    const MatrixTextEvent firstAppend = event(appendRoom, QStringLiteral("$append-1"),
        QStringLiteral("@alice:example.org"), QStringLiteral("first"), QStringLiteral("1000"));
    const MatrixTextEvent secondAppend = event(appendRoom, QStringLiteral("$append-2"),
        QStringLiteral("@alice:example.org"), QStringLiteral("second"), QStringLiteral("2000"));
    const QString snapshotPath = backup.backupFilePath(appendRoom);
    if (!check(backup.saveMessageHistory(appendRoom, {firstAppend}),
            "first full history snapshot is written"))
        return 1;
    const qint64 snapshotSize = QFileInfo(snapshotPath).size();
    const QString snapshotJournalPath = snapshotPath + QStringLiteral(".jsonl");
    if (!check(backup.appendMessageHistory(appendRoom, {secondAppend}),
            "incremental history record is appended"))
        return 1;
    if (!check(!QFileInfo(snapshotPath).exists() &&
            QFileInfo(snapshotJournalPath).exists() &&
            QFileInfo(snapshotJournalPath).size() > snapshotSize,
            "incremental appends migrate the legacy snapshot into a delta journal"))
        return 1;
    const qint64 journalSizeBeforeAppend = QFileInfo(snapshotJournalPath).size();
    const MatrixTextEvent thirdAppend = event(appendRoom, QStringLiteral("$append-3"),
        QStringLiteral("@bob:example.org"), QStringLiteral("third"), QStringLiteral("3000"));
    if (!check(backup.appendMessageHistory(appendRoom, {thirdAppend}) &&
            QFileInfo(snapshotJournalPath).size() > journalSizeBeforeAppend,
            "subsequent incremental events grow only the delta journal"))
        return 1;
    QFile appendJournal(snapshotJournalPath);
    if (!check(appendJournal.open(QIODevice::ReadOnly),
            "incremental history journal can be inspected"))
        return 1;
    int journalLines = 0;
    while (!appendJournal.atEnd()) {
        appendJournal.readLine();
        ++journalLines;
    }
    if (!check(journalLines == 4,
            "delta journal contains a header, migrated record and subsequent append"))
        return 1;
    QList<MatrixTextEvent> appended;
    if (!check(backup.loadMessageHistory(appendRoom, appended) && appended.size() == 3 &&
            appended.at(0).eventId == firstAppend.eventId &&
            appended.at(1).eventId == secondAppend.eventId &&
            appended.at(2).eventId == thirdAppend.eventId,
            "incremental history remains ordered and readable"))
        return 1;

    std::cout << "Matrix history backup tests passed\n";
    return 0;
}

int runBatchedDeviceKeysTest(const QStringList &arguments)
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return fail("could not create temporary device-key profile");
    MatrixDatabase database;
    database.setProfileDirectory(profile.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
                                 QStringLiteral("@batch-test:example.org")))
        return fail("could not open temporary device-key database");
    if (!database.saveDeviceKeys(QStringLiteral("@alice:example.org"), QStringLiteral("A"),
        QByteArrayLiteral("{\"keys\":{\"ed25519:A\":\"alice-A\"}}")) ||
        !database.saveDeviceKeys(QStringLiteral("@alice:example.org"), QStringLiteral("B"),
        QByteArrayLiteral("{\"keys\":{\"ed25519:B\":\"alice-B\"}}")) ||
        !database.saveDeviceKeys(QStringLiteral("@bob:example.org"), QStringLiteral("C"),
        QByteArrayLiteral("{\"keys\":{\"ed25519:C\":\"bob-C\"}}")))
        return fail("could not seed synthetic device keys");

    if (!database.saveDeviceTrust(QStringLiteral("@alice:example.org"), QStringLiteral("B"),
            QStringLiteral("alice-B"), QStringLiteral("verified")))
        return fail("could not seed verified trust for unchanged device-key batch test");

    QMap<QString, QByteArray> deviceKeyUpdates;
    deviceKeyUpdates.insert(QStringLiteral("A"),
        QByteArrayLiteral("{\"keys\":{\"ed25519:A\":\"alice-A\"}}"));
    deviceKeyUpdates.insert(QStringLiteral("B"),
        QByteArrayLiteral("{\"keys\":{\"ed25519:B\":\"alice-B-new\"}}"));
    QMap<QString, bool> changedDevices;
    if (!database.saveDeviceKeysBatch(QStringLiteral("@alice:example.org"),
            deviceKeyUpdates, changedDevices) || changedDevices.size() != 2 ||
        changedDevices.value(QStringLiteral("A")) ||
        !changedDevices.value(QStringLiteral("B")))
        return fail("batched device-key persistence must report per-device key changes");

    QMap<QString, bool> emptyChangedDevices;
    if (!database.saveDeviceKeysBatch(QStringLiteral("@alice:example.org"),
            {}, emptyChangedDevices) || !emptyChangedDevices.isEmpty())
        return fail("empty batched device-key persistence must succeed without results");

    QMap<QString, QMap<QString, QByteArray>> multiUserDeviceKeys;
    multiUserDeviceKeys[QStringLiteral("@alice:example.org")].insert(QStringLiteral("A"),
        QByteArrayLiteral("{\"keys\":{\"ed25519:A\":\"alice-A-batched\"}}"));
    QMap<QString, QMap<QString, bool>> multiUserChangedDevices;
    if (!database.saveDeviceKeysBatch(multiUserDeviceKeys, multiUserChangedDevices) ||
        !multiUserChangedDevices.contains(QStringLiteral("@alice:example.org")) ||
        !multiUserChangedDevices.value(QStringLiteral("@alice:example.org")).contains(QStringLiteral("A")))
        return fail("multi-user device-key batch must execute its nested per-user batch in one transaction");
    QByteArray batchedDeviceKey;
    if (!database.loadDeviceKeys(QStringLiteral("@alice:example.org"), QStringLiteral("A"),
            batchedDeviceKey) ||
        batchedDeviceKey != QByteArrayLiteral("{\"keys\":{\"ed25519:A\":\"alice-A-batched\"}}"))
        return fail("multi-user device-key batch must commit nested device-key writes");

    const auto keys = database.loadDeviceKeysForUsers({
        QStringLiteral("@alice:example.org"), QStringLiteral("@bob:example.org"),
        QStringLiteral("@alice:example.org"), QString()});
    if (keys.size() != 2 || keys.value(QStringLiteral("@alice:example.org")).size() != 2 ||
        keys.value(QStringLiteral("@alice:example.org")).value(QStringLiteral("A")) !=
            QByteArrayLiteral("{\"keys\":{\"ed25519:A\":\"alice-A-batched\"}}") ||
        keys.value(QStringLiteral("@alice:example.org")).value(QStringLiteral("B")) !=
            QByteArrayLiteral("{\"keys\":{\"ed25519:B\":\"alice-B-new\"}}") ||
        keys.value(QStringLiteral("@bob:example.org")).size() != 1 ||
        keys.value(QStringLiteral("@bob:example.org")).value(QStringLiteral("C")) !=
            QByteArrayLiteral("{\"keys\":{\"ed25519:C\":\"bob-C\"}}"))
        return fail("batched device-key load must preserve user/device mapping and deduplicate IDs");
    if (!database.loadDeviceKeysForUsers({}).isEmpty())
        return fail("empty batched device-key request must return no rows");

    QStringList largeUserSet{QStringLiteral("@alice:example.org"),
                              QStringLiteral("@bob:example.org")};
    for (int i = 0; i < 501; ++i)
        largeUserSet.append(QStringLiteral("@absent-%1:example.org").arg(i));
    const auto chunkedKeys = database.loadDeviceKeysForUsers(largeUserSet);
    if (chunkedKeys != keys)
        return fail("batched device-key load must handle more users than one SQLite bind batch");

    if (!database.saveOlmSession(QStringLiteral("@alice:example.org"), QStringLiteral("A"),
            QStringLiteral("olm-A-old"), QByteArrayLiteral("pickle-A-old")) ||
        !database.saveOlmSession(QStringLiteral("@alice:example.org"), QStringLiteral("A"),
            QStringLiteral("olm-A"), QByteArrayLiteral("pickle-A")) ||
        !database.saveOlmSession(QStringLiteral("@alice:example.org"), QStringLiteral("B"),
            QStringLiteral("olm-B"), QByteArrayLiteral("pickle-B")) ||
        !database.saveOlmSession(QStringLiteral("@bob:example.org"), QStringLiteral("C"),
            QStringLiteral("olm-C"), QByteArrayLiteral("pickle-C")) ||
        !database.saveMegolmKeyShare(QStringLiteral("outbound-session"),
            QStringLiteral("@alice:example.org"), QStringLiteral("A"), 4) ||
        !database.saveMegolmKeyShare(QStringLiteral("outbound-session"),
            QStringLiteral("@old:example.org"), QStringLiteral("OLD"), 2))
        return fail("could not seed outbound room-key dispatch test rows");

    QMap<QString, QByteArray> deviceKeysById;
    QMap<QString, bool> keyChangedById;
    QMap<QString, QPair<QString, QByteArray>> olmSessionsById;
    QList<QPair<QString, QString>> previouslySharedDevices;
    if (!database.loadOutboundRoomKeyDeviceStates({
            QStringLiteral("@alice:example.org"), QStringLiteral("@bob:example.org"),
            QStringLiteral("@alice:example.org")}, QStringLiteral("outbound-session"),
            QStringLiteral("@alice:example.org"), QStringLiteral("A"), deviceKeysById,
            keyChangedById, olmSessionsById, previouslySharedDevices))
        return fail("batched outbound room-key device-state lookup must succeed");
    const QString aliceB = QStringLiteral("@alice:example.org\nB");
    const QString bobC = QStringLiteral("@bob:example.org\nC");
    if (deviceKeysById.size() != 2 ||
        !deviceKeysById.contains(aliceB) || !deviceKeysById.contains(bobC) ||
        !keyChangedById.value(aliceB) || keyChangedById.value(bobC) ||
        olmSessionsById.value(aliceB).first != QStringLiteral("olm-B") ||
        olmSessionsById.value(aliceB).second != QByteArrayLiteral("pickle-B") ||
        olmSessionsById.value(bobC).first != QStringLiteral("olm-C") ||
        previouslySharedDevices.size() != 2)
        return fail("batched recipient state must retain changed-key/session data and omit only the local device");

    QMap<QString, QPair<QString, QByteArray>> updatedOlmSessions;
    updatedOlmSessions.insert(aliceB,
        qMakePair(QStringLiteral("olm-B"), QByteArrayLiteral("pickle-B-updated")));
    updatedOlmSessions.insert(bobC,
        qMakePair(QStringLiteral("olm-C"), QByteArrayLiteral("pickle-C-updated")));
    if (!database.persistOutboundRoomKeyDeviceUpdates(QStringLiteral("outbound-session"), 7,
            updatedOlmSessions))
        return fail("batched outbound room-key session/share persistence must succeed");
    QString savedSessionId;
    QByteArray savedPickle;
    if (!database.loadOlmSession(QStringLiteral("@alice:example.org"), QStringLiteral("B"),
            savedSessionId, savedPickle) || savedPickle != QByteArrayLiteral("pickle-B-updated") ||
        database.megolmKeyShareIndex(QStringLiteral("outbound-session"),
            QStringLiteral("@bob:example.org"), QStringLiteral("C")) != 7)
        return fail("batched outbound updates must persist each Olm pickle and Megolm share index");
    if (arguments.contains(QStringLiteral("--forwarded-room-key-only")) &&
        (savedPickle != QByteArrayLiteral("pickle-B-updated") ||
         database.megolmKeyShareIndex(QStringLiteral("outbound-session"),
             QStringLiteral("@alice:example.org"), QStringLiteral("B")) != 7))
        return fail("forwarded room-key persistence must write the updated Olm pickle and share index together");
    return 0;
}

int runBatchedMegolmPersistenceTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary batched Megolm profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@batch-megolm:example.org")))
        return fail("could not open temporary batched Megolm database");

    const QString sessionId = QStringLiteral("batch-session");
    const QString roomId = QStringLiteral("!batch:example.org");
    const QString senderKey = QStringLiteral("batch-sender-key");
    const QString claimed = QStringLiteral("claimed-ed25519");
    const QString forwarding = QStringLiteral("[\"curve-key\"]");
    const QByteArray initialPickle = QByteArrayLiteral("initial-pickle");
    if (!database.saveMegolmSession(sessionId, roomId, senderKey,
            initialPickle, claimed, forwarding))
        return fail("could not seed a Megolm session for batch persistence");

    MatrixMegolmDecryption first;
    first.sessionId = sessionId;
    first.messageIndex = 1;
    first.eventId = QStringLiteral("$batch-1");
    first.roomId = roomId;
    first.senderKey = senderKey;
    first.pickle = QByteArrayLiteral("pickle-1");
    first.claimedEd25519 = claimed;
    first.forwardingChainJson = forwarding;
    MatrixMegolmDecryption second = first;
    second.messageIndex = 2;
    second.eventId = QStringLiteral("$batch-2");
    second.pickle = QByteArrayLiteral("pickle-2");
    MatrixMegolmDecryption replay = first;
    replay.eventId = QStringLiteral("$batch-replay");
    replay.pickle = QByteArrayLiteral("must-not-replace-pickle");

    QList<MatrixMegolmDecryption> batch{first, second, replay};
    if (!database.persistDecryptedMegolmEvents(batch) ||
        !batch.at(0).persisted || !batch.at(1).persisted ||
        !batch.at(2).persisted || !batch.at(2).replayDetected)
        return fail("batched Megolm persistence must persist new indices and flag replay");

    QMap<QString, QString> rooms;
    QMap<QString, QString> senders;
    QMap<QString, QByteArray> pickles;
    QMap<QString, QString> claimedKeys;
    QMap<QString, QString> forwardingChains;
    if (!database.loadMegolmSessions({sessionId}, rooms, senders, pickles,
            &claimedKeys, &forwardingChains))
        return fail("could not load the batched Megolm session");
    if (pickles.value(sessionId) != QByteArrayLiteral("pickle-2") ||
        claimedKeys.value(sessionId) != claimed ||
        forwardingChains.value(sessionId) != forwarding)
        return fail("batched persistence must keep the last valid pickle and E2EE key metadata");

    QList<MatrixMegolmDecryption> emptyBatch;
    if (!database.persistDecryptedMegolmEvents(emptyBatch))
        return fail("an empty batched Megolm persistence request must succeed");

    database.close();
    return 0;
}

int runBatchedMegolmInvalidEntryTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary invalid-entry profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@batch-invalid:example.org")))
        return fail("could not open temporary invalid-entry database");

    const QString roomId = QStringLiteral("!batch-invalid:example.org");
    const QString sessionId = QStringLiteral("invalid-entry-session");
    if (!database.saveMegolmSession(sessionId, roomId, QStringLiteral("sender"),
            QByteArrayLiteral("initial-pickle"), QStringLiteral("claimed"),
            QStringLiteral("[\"forwarded\"]")))
        return fail("could not seed session for invalid-entry batch test");

    MatrixMegolmDecryption valid;
    valid.sessionId = sessionId;
    valid.messageIndex = 1;
    valid.eventId = QStringLiteral("$valid-entry");
    valid.roomId = roomId;
    valid.senderKey = QStringLiteral("sender");
    valid.pickle = QByteArrayLiteral("updated-pickle");
    MatrixMegolmDecryption invalid = valid;
    invalid.messageIndex = 2;
    invalid.eventId = QStringLiteral("$invalid-entry");
    invalid.roomId.clear();
    QList<MatrixMegolmDecryption> batch{valid, invalid};

    const bool saved = database.persistDecryptedMegolmEvents(batch);
    const bool passed = check(saved && batch.at(0).persisted && !batch.at(1).persisted,
        "one malformed Megolm item must not roll back valid items in the same sync batch");
    database.close();
    return passed ? 0 : 1;
}

int runBatchedRoomMetadataTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary room-metadata profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@room-batch:example.org")))
        return fail("could not open temporary room-metadata database");

    const QString roomId = QStringLiteral("!room-batch:example.org");
    MatrixRoomSyncMetadata room;
    room.roomId = roomId;
    room.name = QStringLiteral("Batch room");
    room.membership = QStringLiteral("join");
    room.isEncrypted = true;
    room.encryptionStateKnown = true;
    room.prevBatch = QStringLiteral("s_batch_1");
    room.limited = true;
    room.accountData.insert(QStringLiteral("m.tag"), QByteArrayLiteral("{}"));
    if (!database.saveRoomSyncMetadataBatch({room}))
        return fail("could not persist a batched room metadata entry");

    QMap<QString, QString> prevBatches;
    QMap<QString, bool> limited;
    if (!database.loadRoomTimelineBoundaries({roomId}, prevBatches, limited) ||
        prevBatches.value(roomId) != room.prevBatch || !limited.value(roomId, false))
        return fail("batched room metadata must persist the timeline boundary");
    bool foundRoom = false;
    for (const MatrixStoredRoom &stored : database.roomStates()) {
        if (stored.roomId != roomId)
            continue;
        foundRoom = true;
        if (stored.name != room.name || !stored.isEncrypted)
            return fail("batched room metadata must persist room state");
    }
    if (!foundRoom)
        return fail("batched room metadata entry was not stored");

    QList<MatrixRoomSyncMetadata> emptyBatch;
    if (!database.saveRoomSyncMetadataBatch(emptyBatch))
        return fail("an empty batched room metadata request must succeed");

    database.close();
    return 0;
}

int runBatchedSyncStateTest()
{
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary sync-state profile directory");

    MatrixDatabase database;
    database.setProfileDirectory(profileDirectory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@sync-state:example.org")))
        return fail("could not open temporary sync-state database");

    const QString roomId = QStringLiteral("!sync-state:example.org");
    const QString userId = QStringLiteral("@alice:example.org");
    if (!database.saveRoomMemberHistory(roomId, userId, QStringLiteral("join"),
            QStringLiteral("Alice"), QString(), 1000, QStringLiteral("$old")))
        return fail("could not seed member history for batched sync-state test");

    QMap<QString, QSet<QString>> requests;
    requests[roomId].insert(userId);
    QMap<QString, QMap<QString, QList<MatrixMemberDisplayNameVersion>>> histories;
    if (!database.historicalMemberDisplayNameHistoryBatch(requests, histories) ||
        histories.value(roomId).value(userId).size() != 1 ||
        histories.value(roomId).value(userId).first().displayName != QStringLiteral("Alice"))
        return fail("batched historical member-name load must return stored versions");

    MatrixSyncStateBatch batch;
    MatrixSyncRoomType typeUpdate;
    typeUpdate.roomId = roomId;
    typeUpdate.roomType = QStringLiteral("m.room.type");
    typeUpdate.roomVersion = QStringLiteral("11");
    batch.roomTypes.append(typeUpdate);
    MatrixSyncMember memberUpdate;
    memberUpdate.roomId = roomId;
    memberUpdate.userId = userId;
    memberUpdate.membership = QStringLiteral("join");
    memberUpdate.displayName = QStringLiteral("Alice");
    memberUpdate.eventId = QStringLiteral("$new");
    memberUpdate.timestamp = 2000;
    batch.members.append(memberUpdate);
    MatrixSyncReceipt receiptUpdate;
    receiptUpdate.roomId = roomId;
    receiptUpdate.userId = userId;
    receiptUpdate.eventId = QStringLiteral("$new");
    receiptUpdate.receiptType = QStringLiteral("m.read");
    receiptUpdate.timestamp = 2000;
    batch.receipts.append(receiptUpdate);
    if (!database.saveSyncStateBatch(batch))
        return fail("could not persist a batched sync-state update");
    if (database.historicalMemberDisplayName(roomId, userId, 2500) != QStringLiteral("Alice"))
        return fail("batched sync-state write must preserve member history");

    MatrixSyncMember leaveUpdate;
    leaveUpdate.roomId = roomId;
    leaveUpdate.userId = userId;
    leaveUpdate.membership = QStringLiteral("leave");
    leaveUpdate.recordHistory = false;
    MatrixSyncStateBatch leaveBatch;
    leaveBatch.members.append(leaveUpdate);
    if (!database.saveSyncStateBatch(leaveBatch) || !database.roomMembers(roomId).isEmpty() ||
        database.historicalMemberDisplayName(roomId, userId, 3000) != QStringLiteral("Alice"))
        return fail("batched room leave must update membership without adding synthetic history");

    MatrixSyncStateBatch cleanupBatch;
    cleanupBatch.departedDeviceUsers.append(userId);
    cleanupBatch.updateDirectRooms = true;
    cleanupBatch.directRoomIds.insert(QStringLiteral("!direct-old:example.org"));
    if (!database.saveDeviceKeys(userId, QStringLiteral("DEVICE"),
            QByteArrayLiteral("{\"device_id\":\"DEVICE\",\"keys\":{\"ed25519:DEVICE\":\"identity\"}}")))
        return fail("could not seed device key for batched sync cleanup fixture");
    if (!database.saveDeviceTrust(userId, QStringLiteral("DEVICE"),
            QStringLiteral("identity"), QStringLiteral("verified")))
        return fail("could not seed device trust for batched sync cleanup fixture");
    if (!database.saveOlmSession(userId, QStringLiteral("DEVICE"),
            QStringLiteral("olm-session"), QByteArrayLiteral("pickle")))
        return fail("could not seed Olm session for batched sync cleanup fixture");
    if (!database.saveMegolmKeyShare(QStringLiteral("megolm-session"), userId,
            QStringLiteral("DEVICE"), 4))
        return fail("could not seed Megolm share for batched sync cleanup fixture");
    if (!database.saveDirectRooms({QStringLiteral("!direct-new:example.org"),
            QStringLiteral("!direct-stale:example.org")}))
        return fail("could not seed direct rooms for batched sync cleanup fixture");
    if (!database.saveSyncStateBatch(cleanupBatch) ||
        !database.loadDeviceKeysForUser(userId).isEmpty() ||
        database.isDeviceVerified(userId, QStringLiteral("DEVICE")) ||
        database.loadOlmSessions(userId, QStringLiteral("DEVICE")).size() != 0 ||
        database.megolmKeyShareIndex(QStringLiteral("megolm-session"), userId,
            QStringLiteral("DEVICE")) >= 0 ||
        database.directRooms() != cleanupBatch.directRoomIds)
        return fail("sync cleanup and direct-room changes must persist in the existing batch");

    MatrixRoomSyncMetadata combinedRoom;
    combinedRoom.roomId = roomId;
    combinedRoom.name = QStringLiteral("Combined room");
    combinedRoom.membership = QStringLiteral("join");
    MatrixMegolmDecryption combinedMegolm;
    combinedMegolm.sessionId = QStringLiteral("combined-metadata-session");
    combinedMegolm.eventId = QStringLiteral("$combined-metadata-event");
    combinedMegolm.roomId = roomId;
    combinedMegolm.senderKey = QStringLiteral("combined-metadata-sender");
    combinedMegolm.pickle = QByteArrayLiteral("combined-metadata-pickle");
    QList<MatrixMegolmDecryption> combinedMegolmBatch{combinedMegolm};
    QList<MatrixRoomSyncMetadata> combinedRooms{combinedRoom};
    if (!database.persistSyncMetadataBatch(batch, combinedRooms, combinedMegolmBatch))
        return fail("sync state, room metadata, and Megolm state must commit as one metadata batch");
    bool combinedRoomStored = false;
    for (const MatrixStoredRoom &stored : database.roomStates())
        if (stored.roomId == roomId && stored.name == combinedRoom.name)
            combinedRoomStored = true;
    QString combinedMegolmRoom;
    QString combinedMegolmSender;
    QByteArray combinedMegolmPickle;
    if (!combinedRoomStored || !combinedMegolmBatch.at(0).persisted ||
        !database.loadMegolmSession(combinedMegolm.sessionId, combinedMegolmRoom,
            combinedMegolmSender, combinedMegolmPickle) ||
        combinedMegolmPickle != combinedMegolm.pickle)
        return fail("combined metadata batch must commit room and Megolm state");

    MatrixSyncStateBatch emptyBatch;
    if (!database.saveSyncStateBatch(emptyBatch))
        return fail("an empty batched sync-state request must succeed");

    database.close();
    return 0;
}

int runDirectSyncBatchSmokeTest()
{
    QTemporaryDir directory;
    if (!directory.isValid())
        return fail("could not create direct sync batch test directory");
    MatrixDatabase database;
    database.setProfileDirectory(directory.path());
    if (!database.openForAccount(QStringLiteral("https://example.org"),
            QStringLiteral("@direct-batch:example.org")))
        return fail("could not open direct sync batch test database");
    const QString room = QStringLiteral("!direct-batch:example.org");
    MatrixTimelineEvent event;
    event.roomId = room;
    event.eventId = QStringLiteral("$direct-batch-event");
    event.eventType = QStringLiteral("m.room.message");
    event.sender = QStringLiteral("@alice:example.org");
    event.originTs = 1234;
    event.messageType = QStringLiteral("m.text");
    event.content = QStringLiteral("batched sync payload");
    const QString cursor = QStringLiteral("batch-cursor");
    const bool persisted = database.persistSyncBatch({event}, cursor);
    const QList<MatrixTimelineEvent> stored = database.getEvents(room);
    const bool cursorSaved = database.nextBatch() == cursor;
    database.close();
    if (!persisted || !cursorSaved || stored.size() != 1 ||
        stored.first().eventId != event.eventId || stored.first().content != event.content)
        return fail("persistSyncBatch must atomically keep the sync cursor and events");
    return 0;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--account-restore-state-only")))
        return runAccountRestoreStateTest();
    if (app.arguments().contains(QStringLiteral("--verification-mac-key-batch-only")))
        return runVerificationMacKeyBatchTest();
    if (app.arguments().contains(QStringLiteral("--device-trust-batch-read-only")))
        return runDeviceTrustBatchReadTest();
    if (app.arguments().contains(QStringLiteral("--megolm-session-save-batch-only")))
        return runMegolmSessionSaveBatchTest();
    if (app.arguments().contains(QStringLiteral("--outbound-room-key-batch-only")) ||
        app.arguments().contains(QStringLiteral("--forwarded-room-key-only")))
        return runBatchedDeviceKeysTest(app.arguments());
    if (app.arguments().contains(QStringLiteral("--batched-megolm-only")))
        return runBatchedMegolmPersistenceTest() || runBatchedMegolmInvalidEntryTest();
    if (app.arguments().contains(QStringLiteral("--combined-sync-megolm-only")))
        return runCombinedSyncMegolmPersistenceTest();
    const int backupResult = runMatrixHistoryBackupTests();
    const int paginationResult = runHistoryPaginationTest();
    const int backfillResult = runHistoryBackfillTest();
    const int encryptedQueryResult = runPendingEncryptedEventQueryTest();
    const int decryptedMegolmPersistenceResult = runDecryptedMegolmPersistenceTest() ||
        runCombinedSyncMegolmPersistenceTest();
    const int batchedDeviceKeysResult = runBatchedDeviceKeysTest();
    const int batchedMegolmResult = runBatchedMegolmPersistenceTest();
    const int batchedMegolmInvalidEntryResult = runBatchedMegolmInvalidEntryTest();
    const int batchedRoomMetadataResult = runBatchedRoomMetadataTest();
    const int batchedSyncStateResult = runBatchedSyncStateTest();
    const int directSyncBatchResult = runDirectSyncBatchSmokeTest();
    const int verificationMacKeysResult = runVerificationMacKeyBatchTest();
    const int deviceTrustBatchReadResult = runDeviceTrustBatchReadTest();
    const int megolmSessionBatchResult = runMegolmSessionSaveBatchTest();
    return backupResult == 0 && paginationResult == 0 && backfillResult == 0 &&
        encryptedQueryResult == 0 && decryptedMegolmPersistenceResult == 0 &&
        batchedDeviceKeysResult == 0 && batchedMegolmResult == 0 &&
        batchedMegolmInvalidEntryResult == 0 && batchedRoomMetadataResult == 0 &&
        batchedSyncStateResult == 0 && directSyncBatchResult == 0 &&
        verificationMacKeysResult == 0 &&
        megolmSessionBatchResult == 0 && deviceTrustBatchReadResult == 0 ? 0 : 1;
}
