#ifndef MATRIXDATABASE_H
#define MATRIXDATABASE_H

#include "matrixmemberdisplaynameversion.h"
#include "matrixrelationtargetbatch.h"

#include <QString>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QDateTime>
#include <QMap>
#include <QByteArray>
#include <QList>
#include <QSet>

// Timeline Event: protocol-neutral structure for room timeline events
struct MatrixTimelineEvent {
    QString roomId;       // m.room.id (e.g. "!xyz:matrix.org")
    QString eventId;      // Event identifier
    QString eventType;    // Event type (m.room.message, m.sticker, etc.)
    QString sender;       // Matrix user ID (sender)
    qint64 originTs;      // Event timestamp (ms since epoch)
    QString messageType;  // Message subtype (m.text, m.emote, m.image, etc.)
    QString content;      // Main text body or fallback content
    QStringList attachments; // URLs or filenames
    QHash<QString, QVariant> metadata; // Additional event metadata

    MatrixTimelineEvent() : originTs(0) {}
    bool isValid() const {
        return !roomId.isEmpty() && !eventId.isEmpty() && originTs > 0;
    }
};

struct MatrixOutboxEntry
{
    QString roomId;
    QString transactionId;
    QString body;
    QString status;
};

// One decrypted Megolm event to persist as part of a sync batch.
struct MatrixMegolmDecryption {
    QString sessionId;
    quint32 messageIndex = 0;
    QString eventId;
    QString roomId;
    QString senderKey;
    QByteArray pickle;
    QString claimedEd25519;
    QString forwardingChainJson;
    bool replayDetected = false;
    bool persisted = false;
};

struct MatrixInboundMegolmSession {
    QString sessionId;
    QString roomId;
    QString senderKey;
    QByteArray pickle;
    QString claimedEd25519;
    QString forwardingChainJson;
};

struct MatrixVerifiedDeviceTrustRequest {
    QString userId;
    QString deviceId;
};


// Room metadata collected during one sync and persisted in a single batch.
struct MatrixRoomSyncMetadata {
    QString roomId;
    QString name;
    QString topic;
    QString avatarUrl;
    QString membership;
    QString roomType;
    QString roomVersion;
    bool isDirect = false;
    bool isEncrypted = false;
    bool encryptionStateKnown = false;
    QString replacementRoomId;
    QString prevBatch;
    bool limited = false;
    QMap<QString, QByteArray> accountData;
};

struct MatrixSyncRoomType {
    QString roomId;
    QString roomType;
    QString roomVersion;
};

struct MatrixSyncMember {
    QString roomId;
    QString userId;
    QString membership;
    QString displayName;
    QString avatarUrl;
    QString eventId;
    qint64 timestamp = 0;
    bool recordHistory = true;
};

struct MatrixSyncReceipt {
    QString roomId;
    QString userId;
    QString eventId;
    QString receiptType;
    qint64 timestamp = 0;
};

struct MatrixSyncStateBatch {
    QList<MatrixSyncRoomType> roomTypes;
    QList<MatrixSyncMember> members;
    QList<MatrixSyncReceipt> receipts;
    QList<QString> departedDeviceUsers;
    bool updateDirectRooms = false;
    QSet<QString> directRoomIds;
    QMap<QString, QStringList> reconcileDeviceIdsByUser;
    QSet<QString> clearOlmSessionUsers;
};

struct MatrixStoredRoom
{
    QString roomId;
    QString name;
    QString topic;
    QString avatarUrl;
    QString roomType;
    QString membership;
    bool isDirect = false;
    bool isEncrypted = false;
    bool encryptionStateKnown = false;
};

struct MatrixStoredMember
{
    QString userId;
    QString membership;
    QString displayName;
    QString avatarUrl;
};

struct MatrixStoredKeyRequestState
{
    QString roomId;
    QString senderKey;
    bool hasMegolmPickle = false;
    bool requesterVerified = false;
    bool sessionOwnerMatches = false;
    bool requestAuthorized = false;
    bool previouslyShared = false;
    int previousShareIndex = -1;
    bool requestKnown = false;
    bool requestSaved = false;
};

// History page result for keyset pagination
struct MatrixHistoryPageResult {
    QList<MatrixTimelineEvent> events;
    bool hasMore = false;
    bool success = false;
};

Q_DECLARE_METATYPE(MatrixTimelineEvent)
Q_DECLARE_METATYPE(QList<MatrixTimelineEvent>)
Q_DECLARE_METATYPE(MatrixHistoryPageResult)

// Prepared statements shared by all events of one write batch. Preparing the
// same SQL once per batch avoids SQLite parse/prepare overhead per event.
struct MatrixTimelineWriteStatements
{
    QSqlQuery timelineEvent;
    QSqlQuery materializedMessage;
    QSqlQuery timelineRelation;
    QSqlQuery timelineEventUpdate;
    QSqlQuery relationTargetSelect;
    QSqlQuery relationTargetUpdate;
    MatrixRelationTargetBatch relationTargets;

    explicit MatrixTimelineWriteStatements(const QSqlDatabase &database)
        : timelineEvent(database), materializedMessage(database), timelineRelation(database),
          timelineEventUpdate(database), relationTargetSelect(database), relationTargetUpdate(database)
    {
        timelineEvent.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO timeline_events "
            "(room_id, event_id, event_type, sender, origin_ts, message_type, "
            "content, metadata, sync_token) "
            "VALUES (:room_id, :event_id, :event_type, :sender, :origin_ts, "
            ":message_type, :content, :metadata, :sync_token)"));
        materializedMessage.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO messages "
            "(event_id, room_id, sender, msgtype, body, timestamp, transaction_id, send_state) "
            "VALUES (:event_id, :room_id, :sender, :msgtype, :body, :timestamp, :transaction_id, :send_state)"));
        timelineRelation.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO timeline_relations "
            "(source_event_id, room_id, target_event_id, relation_type, relation_json) "
            "VALUES (:source, :room, :target, :type, :json)"));
        timelineEventUpdate.prepare(QStringLiteral(
            "UPDATE timeline_events SET event_type = :event_type, sender = :sender, "
            "origin_ts = :origin_ts, message_type = :message_type, content = :content, "
            "metadata = :metadata WHERE room_id = :room_id AND event_id = :event_id"));
        relationTargetSelect.prepare(QStringLiteral(
            "SELECT metadata FROM timeline_events WHERE room_id = :room "
            "AND event_id = :event"));
        relationTargetUpdate.prepare(QStringLiteral(
            "UPDATE timeline_events SET metadata = :metadata "
            "WHERE room_id = :room AND event_id = :event"));
    }

    // Applies accumulated relation dependencies once per target. Must run
    // before the enclosing write transaction is committed.
    bool flushRelationTargetUpdates();
};

// Database singleton for Matrix account-per-room timeline persistence
class MatrixDatabase
{
public:
    MatrixDatabase();
    ~MatrixDatabase();

    bool isOpen() const;

    // Singleton access
    static MatrixDatabase &instance();
    static void cleanup(); // Close database on shutdown

    // Account-specific database opening
    bool openForAccount(const QString &serverUrl, const QString &userId);
    void setProfileDirectory(const QString &profileDirectory);
    QString profileDirectory() const;
    void close();

    // Timeline queries
    MatrixHistoryPageResult loadHistoryPage(const QString &roomId, int limit,
                                            qint64 beforeOriginTs = 0,
                                            const QString &beforeEventId = QString()) const;
    bool appendTimelineEvents(const QString &roomId, const QList<MatrixTimelineEvent> &events);
    bool persistHistoryBackfillPage(const QString &roomId,
                                    const QList<MatrixTimelineEvent> &events,
                                    const QString &nextPrevBatch, bool limited);
    bool persistSyncBatch(const QList<MatrixTimelineEvent> &events, const QString &nextBatch);
    bool persistSyncBatch(QList<MatrixTimelineEvent> &events, const QString &nextBatch,
                          const MatrixSyncStateBatch &state,
                          const QList<MatrixRoomSyncMetadata> &rooms,
                          QList<MatrixMegolmDecryption> &megolmEvents);
    bool beginSyncMetadataBatch();
    bool commitSyncMetadataBatch();
    void rollbackSyncMetadataBatch();
    bool replaceTimelineEventId(const QString &roomId, const QString &oldEventId,
                                const QString &newEventId);
    bool updateTimelineEvent(const MatrixTimelineEvent &event,
                             MatrixTimelineWriteStatements *statements = nullptr);
    bool updateTimelineEvents(const QList<MatrixTimelineEvent> &events);
    bool loadMegolmSessions(const QStringList &sessionIds,
                            QMap<QString, QString> &roomIds,
                            QMap<QString, QString> &senderKeys,
                            QMap<QString, QByteArray> &pickles,
                            QMap<QString, QString> *claimedEd25519 = nullptr,
                            QMap<QString, QString> *forwardingChainJson = nullptr);
    // Event deduplication and ordering
    bool hasEvent(const QString &roomId, const QString &eventId) const;
    QList<MatrixTimelineEvent> getEvents(const QString &roomId, int limit = 0) const;
    QList<MatrixTimelineEvent> roomTimelineEvents(const QString &roomId,
        qint64 beforeOriginTs = 0) const;
    bool loadTimelineEvent(const QString &roomId, const QString &eventId,
                           MatrixTimelineEvent &event) const;
    QList<MatrixTimelineEvent> eventsForSender(const QString &roomId,
                                                const QString &sender) const;
    QList<MatrixTimelineEvent> pendingEncryptedEvents(const QString &roomId,
                                                       const QString &sessionId = QString()) const;
    QStringList roomIds() const;
    QList<MatrixStoredRoom> roomStates() const;
    QList<MatrixStoredMember> roomMembers(const QString &roomId) const;
    bool loadAccountRestoreState(QList<MatrixStoredRoom> &rooms,
                                 QMap<QString, QList<MatrixStoredMember>> &membersByRoom,
                                 QMap<QString, QString> &previousBatches,
                                 QMap<QString, bool> &limitedByRoom,
                                 QSet<QString> &directRoomIds,
                                 QString &nextBatch,
                                 QString &syncFilter,
                                 QStringList &timelineRoomIds);

    
    // Sync state
    bool setNextBatch(const QString &nextBatch);
    QString nextBatch() const;
    bool saveSyncFilter(const QString &filterId);
    QString syncFilter() const;
    bool removeSyncFilter();
    bool saveRoomState(const QString &roomId, const QString &name, const QString &topic,
                       const QString &avatarUrl, const QString &membership, bool isDirect,
                       bool isEncrypted, bool encryptionStateKnown,
                       const QString &replacementRoomId,
                       const QString &prevBatch);
    bool saveRoomEncryptionState(const QString &roomId, bool isEncrypted,
                                 bool encryptionStateKnown);
    bool saveRoomType(const QString &roomId, const QString &roomType,
                      const QString &roomVersion);
    bool saveRoomTimelineBoundary(const QString &roomId, const QString &prevBatch,
                                  bool limited);
    bool loadRoomTimelineBoundary(const QString &roomId, QString &prevBatch,
                                  bool &limited) const;
    bool loadRoomTimelineBoundaries(const QStringList &roomIds,
                                    QMap<QString, QString> &prevBatches,
                                    QMap<QString, bool> &limited) const;
    bool saveRoomSyncMetadataBatch(const QList<MatrixRoomSyncMetadata> &rooms);
    bool saveSyncStateBatch(const MatrixSyncStateBatch &batch);
    bool persistSyncMetadataBatch(const MatrixSyncStateBatch &state,
                                  const QList<MatrixRoomSyncMetadata> &rooms,
                                  QList<MatrixMegolmDecryption> &megolmEvents);
    bool saveRoomMember(const QString &roomId, const QString &userId, const QString &membership,
                        const QString &displayName, const QString &avatarUrl,
                        const QString &eventId);
    bool saveRoomMembers(const QString &roomId, const QList<MatrixStoredMember> &members);
    bool saveRoomMemberHistory(const QString &roomId, const QString &userId,
                               const QString &membership, const QString &displayName,
                               const QString &avatarUrl, qint64 validFrom,
                               const QString &eventId);
    QString historicalMemberDisplayName(const QString &roomId, const QString &userId,
                                        qint64 timestamp) const;
    QList<MatrixMemberDisplayNameVersion> historicalMemberDisplayNameHistory(
        const QString &roomId, const QString &userId) const;
    bool historicalMemberDisplayNameHistoryBatch(
        const QMap<QString, QSet<QString>> &requests,
        QMap<QString, QMap<QString, QList<MatrixMemberDisplayNameVersion>>> &histories) const;
    bool saveDirectRooms(const QSet<QString> &roomIds);
    QSet<QString> directRooms() const;
    bool setReadMarkers(const QString &roomId, const QString &fullyReadEventId, const QString &readEventId);
    bool saveReceipt(const QString &roomId, const QString &userId, const QString &eventId,
                     const QString &receiptType, qint64 timestamp);
    bool saveRoomAccountData(const QString &roomId, const QString &eventType,
                             const QByteArray &contentJson);
    bool saveOutboxMessage(const QString &roomId, const QString &transactionId,
                           const QString &body, const QString &status);
    bool removeOutboxMessage(const QString &transactionId);
    QList<MatrixOutboxEntry> failedOutboxMessages() const;
    bool saveOlmAccount(const QString &userId, const QString &deviceId,
                       const QByteArray &pickleKey, const QByteArray &pickle);
    bool hasOlmAccount(const QString &userId, const QString &deviceId) const;
    bool loadOlmAccount(const QString &userId, const QString &deviceId,
                       QByteArray &pickleKey, QByteArray &pickle) const;
    bool saveMegolmSession(const QString &sessionId, const QString &roomId,
                           const QString &senderKey, const QByteArray &pickle,
                           const QString &claimedEd25519 = QString(),
                           const QString &forwardingChainJson = QString());
    bool saveMegolmSessionsBatch(const QList<MatrixInboundMegolmSession> &sessions);
    bool loadMegolmSession(const QString &sessionId, QString &roomId,
                           QString &senderKey, QByteArray &pickle,
                           QString *claimedEd25519 = nullptr,
                           QString *forwardingChainJson = nullptr) const;
    bool persistDecryptedMegolmEvent(const QString &sessionId, quint32 messageIndex,
                                    const QString &eventId, const QString &roomId,
                                    const QString &senderKey, const QByteArray &pickle,
                                    bool &replayDetected);
    bool persistDecryptedMegolmEvents(QList<MatrixMegolmDecryption> &events);
    bool removeMegolmSession(const QString &sessionId);
    bool saveOutboundMegolmSession(const QString &roomId, const QString &sessionId,
                                   const QByteArray &pickle, qint64 createdAt = 0);
    bool loadOutboundMegolmSession(const QString &roomId, QString &sessionId,
                                   QByteArray &pickle) const;
    qint64 outboundMegolmSessionCreatedAt(const QString &roomId) const;
    bool saveMegolmKeyShare(const QString &sessionId, const QString &userId,
                            const QString &deviceId, quint32 minimumIndex = 0);
    bool wasMegolmKeyShared(const QString &sessionId, const QString &userId,
                            const QString &deviceId) const;
    int megolmKeyShareIndex(const QString &sessionId, const QString &userId,
                            const QString &deviceId) const;
    QList<QPair<QString, QString>> megolmKeyShareDevices(const QString &sessionId) const;
    bool saveKeyRequest(const QString &requestId, const QString &sender,
                        const QString &deviceId, const QString &roomId,
                        const QString &sessionId);
    bool loadAndRegisterKeyRequest(const QString &requestId, const QString &sender,
                                   const QString &deviceId, const QString &roomId,
                                   const QString &sessionId, const QString &localUserId,
                                   const QString &localCurveKey, bool requesterVerified,
                                   MatrixStoredKeyRequestState &state);

    bool hasKeyRequest(const QString &requestId) const;
    bool saveDeviceKeys(const QString &userId, const QString &deviceId,
                        const QByteArray &keysJson);
    bool loadVerificationMacKeys(const QString &userId, const QString &deviceId,
                                 QByteArray &deviceKeysJson,
                                 QMap<QString, QByteArray> &crossSigningKeys) const;
    bool saveDeviceKeysBatch(const QMap<QString, QMap<QString, QByteArray>> &deviceKeysByUser,
                             QMap<QString, QMap<QString, bool>> &keyChangedByUser,
                             const QMap<QString, QMap<QString, QByteArray>> &crossSigningKeysByUser = {},
                             const QMap<QString, QMap<QString, QString>> &verifiedDevicesByUser = {},
                             const QMap<QString, QSet<QString>> &removedCrossSigningKeysByUser = {},
                             const QMap<QString, QSet<QString>> &removedDeviceUsers = {},
                             const QMap<QString, QStringList> &reconcileDeviceIdsByUser = {},
                             const QSet<QString> &clearOlmSessionUsers = {});
    bool saveDeviceKeysBatch(const QString &userId,
                             const QMap<QString, QByteArray> &deviceKeys,
                             QMap<QString, bool> &keyChangedByDevice);
    bool removeDeviceKeysExcept(const QString &userId, const QStringList &deviceIds);
    bool removeDeviceKeysForUser(const QString &userId);
    bool loadDeviceKeys(const QString &userId, const QString &deviceId,
                        QByteArray &keysJson) const;
    QMap<QString, QByteArray> loadDeviceKeysForUser(const QString &userId) const;
    QMap<QString, QMap<QString, QByteArray>> loadDeviceKeysForUsers(
        const QStringList &userIds) const;
    bool deviceKeyChanged(const QString &userId, const QString &deviceId) const;
    bool isDeviceVerified(const QString &userId, const QString &deviceId) const;
    bool deviceVerificationStates(const QList<MatrixVerifiedDeviceTrustRequest> &requests,
                                  QList<bool> &states) const;
    bool userVerificationStates(const QStringList &userIds, QMap<QString, bool> &states) const;
    bool saveCrossSigningKey(const QString &userId, const QString &keyType,
                             const QByteArray &keyJson);
    bool removeCrossSigningKey(const QString &userId, const QString &keyType);
    bool loadCrossSigningKey(const QString &userId, const QString &keyType,
                             QByteArray &keyJson) const;
    bool hasCompleteCrossSigningKeys(const QString &userId) const;
    bool saveVerificationState(const QString &transactionId, const QString &userId,
                               const QString &deviceId, const QString &state,
                               const QByteArray &eventJson);
    bool saveDeviceTrust(const QString &userId, const QString &deviceId,
                         const QString &identityKey, const QString &trustState);
    bool saveOlmSession(const QString &userId, const QString &deviceId,
                        const QString &sessionId, const QByteArray &pickle);
    bool loadOutboundRoomKeyDeviceStates(const QStringList &userIds,
                                         const QString &sessionId,
                                         const QString &localUserId,
                                         const QString &localDeviceId,
                                         QMap<QString, QByteArray> &deviceKeysById,
                                         QMap<QString, bool> &keyChangedById,
                                         QMap<QString, QPair<QString, QByteArray>> &olmSessionsById,
                                         QList<QPair<QString, QString>> &previouslySharedDevices) const;
    bool persistOutboundRoomKeyDeviceUpdates(const QString &sessionId, quint32 minimumIndex,
        const QMap<QString, QPair<QString, QByteArray>> &olmSessionsById);
    bool bindOlmSessionDevice(const QString &userId, const QString &oldDeviceKey,
                              const QString &deviceId, const QString &sessionId,
                              const QByteArray &pickle);
    bool loadOlmSession(const QString &userId, const QString &deviceId,
                        QString &sessionId, QByteArray &pickle) const;
    bool clearOlmSessionsForUser(const QString &userId);
    bool removeOlmSessionsForDevice(const QString &userId, const QString &deviceId);
    bool ensureOlmSessionContext(const QString &userId, const QString &deviceId, bool &changed);
    bool removeOlmSession(const QString &userId, const QString &deviceId, const QString &sessionId);
    QList<QPair<QString, QByteArray>> loadOlmSessions(const QString &userId,
                                                       const QString &deviceId) const;
    bool checkAndSaveMegolmMessageIndex(const QString &sessionId, quint32 messageIndex,
                                        const QString &eventId, bool &replayDetected);

private:
    // Database management
    void createTables();
    QString databasePath(const QString &userId) const;
    
    // Internal helpers
    bool createConnection();
    // Batched callers pass a prepared statement bundle; single-event callers
    // leave it null. Duplicates are detected via numRowsAffected() instead of
    // a COUNT(*) pre-query.
    bool insertEvent(const MatrixTimelineEvent &event,
                     MatrixTimelineWriteStatements *statements = nullptr);
    bool updateSyncTokenOnEvent(const QString &roomId, const QString &eventId, qint64 ts);
    
    QSqlDatabase FDatabase;
    QString FServerUrl;
    QString FUserId;
    QString FProfileDirectory;
    bool FisOpen;
    bool FSchemaInitialized = false;
    bool FSyncMetadataTransactionActive = false;
    bool FDeviceKeyBatchTransactionActive = false;
};

#endif // MATRIXDATABASE_H