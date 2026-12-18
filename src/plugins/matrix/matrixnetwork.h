#ifndef MATRIXNETWORK_H
#define MATRIXNETWORK_H

#include <QObject>
#include <QDateTime>
#include <QTimeZone>
#include <QString>
#include <QStringList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonObject>
#include <QJsonArray>
#include <QVector>
#include <QImage>
#include <QList>
#include <QMap>
#include <QSet>
#include <QElapsedTimer>
#include <QTimer>
#include <QVariant>
#include <atomic>
#include <QtPlugin>
#include <interfaces/imessage.h>
#include <interfaces/iprotocolroster.h>
#include <interfaces/iprotocolnotifications.h>
#include <interfaces/iprotocolpresence.h>
#include "matrixdatabaseworker.h"

namespace MatrixTimestamps {
inline QDateTime fromUnixMilliseconds(qint64 timestamp)
{
	return QDateTime::fromMSecsSinceEpoch(timestamp, QTimeZone::utc());
}
}

struct MatrixTextEvent {
	QString eventId;
	QString roomId;
	QString userId;
	QString content;
	QString timestamp;
	QString eventType;
	QString messageType;
	QStringList attachments;
	QVariantMap metadata;
	bool activeImageFetchPending = false;

	BasicMessage toBasicMessage() const
	{
		const BasicMessage::Direction direction =
			metadata.value(QStringLiteral("sender_is_self")).toBool() ?
			BasicMessage::Outgoing : BasicMessage::Incoming;
		return BasicMessage(eventId, roomId, userId, QString(), content,
			MatrixTimestamps::fromUnixMilliseconds(timestamp.toLongLong()),
			QStringLiteral("matrix"), direction).setMetadata(metadata);
	}
};

/* Protocol-neutral type wrappers for Matrix-specific data */
struct MatrixPresenceEvent {
	QString userId;
    QString presence;      /* m.presence presence value */
    QString statusMessage; /* m.presence status message */
    qint64 lastActiveTs;    /* m.presence last_active_ts */
};

struct MatrixTypingEvent {
	QString roomId;
	QString userId;        /* m.room.typing user who started typing */
	bool active;           /* m.room.typing typing state true/false */
 };
struct MatrixReceipt {
	QString roomId;
	QString userId;
	QString eventId;
	QString receiptType;
	qint64 timestamp = 0;
};
Q_DECLARE_METATYPE(MatrixReceipt)

struct MatrixNotificationEvent {
	QString eventId;
	QString roomId;
	QString roomType;
	QString sender;
	QString type;
	QJsonObject content;
	qint64 timestamp = 0;
	bool historical = false;
};
Q_DECLARE_METATYPE(MatrixNotificationEvent)

#include "matrixdatabase.h"

namespace MatrixRoomCacheMapping {
void applyStoredRoom(const MatrixStoredRoom &stored,
	const QList<MatrixStoredMember> &members, ProtocolRoom &room);
}

#include <functional>
#include "matrixolm.h"
#include "matrixroomapi.h"

class MatrixNetwork : public QObject
{
	Q_OBJECT
public:
	enum RequestType {
		RequestNone,
		RequestLogin,
		RequestSync,
		RequestSend
	};

	explicit MatrixNetwork(QObject *parent = nullptr);

	// Set server URL - validates and normalizes it
	Q_INVOKABLE void setServerUrl(const QString &serverUrl);
	Q_INVOKABLE void setDatabaseProfileDirectory(const QString &profileDirectory);
	Q_INVOKABLE void setHistoryBackupDirectory(const QString &backupDirectory);

	// Getters for current state
	QString userId() const { return FUserId; }

	Q_INVOKABLE QString login(const QString &userId, const QString &password, const QString &deviceId = QString());
	Q_INVOKABLE QString loginForSession(const QString &userId, const QString &password,
		const QString &deviceId, quint64 sessionGeneration);
	Q_INVOKABLE void loginWithAccessToken(const QString &userId, const QString &accessToken,
		const QString &deviceId = QString());
	Q_INVOKABLE void loginWithAccessTokenForSession(const QString &userId, const QString &accessToken,
		const QString &deviceId, quint64 sessionGeneration);

	Q_INVOKABLE void logout();  // Clears access token and sync state
	Q_INVOKABLE void shutdown(); // Abort network activity before thread teardown
	Q_INVOKABLE void sync(bool roomsOnly = false);    // Manual sync trigger
	Q_INVOKABLE void requestSsssRecovery(const QString &passphraseOrRecoveryKey);
	Q_INVOKABLE void requestSsssRecoveryFromVerifiedDevices();
	Q_INVOKABLE QByteArray takeSsssSecret(const QString &secretName);
	Q_INVOKABLE bool importRoomKeyFile(const QString &filePath, const QString &passphrase, QString &error);
	Q_INVOKABLE void uploadOwnDeviceSignature(const QByteArray &selfSigningSeed);
	Q_INVOKABLE void uploadRecoveredMasterKeySignature();
	Q_INVOKABLE void uploadUserMasterSignature(const QString &userId,
		const QByteArray &userSigningSeed);
	Q_INVOKABLE void setActiveRoom(const QString &roomId);
	Q_INVOKABLE void setDatabaseWorker(QObject *worker);
	bool loadOrCreateLocalHistoryBackup(const QString &roomId,
		QList<MatrixTextEvent> &history);
	static QString cachedMediaPath(const QVariantMap &metadata,
		const QString &profileDirectory);
	Q_INVOKABLE void setPresence(const QString &userId, const QString &presence,
		const QString &statusMessage = QString());
	Q_INVOKABLE void setTyping(const QString &roomId, bool typing);
	Q_INVOKABLE void sendTextMessage(const QString &roomId, const QString &text, const QString &txnId);
	Q_INVOKABLE void sendMessageEvent(const QString &roomId, const QJsonObject &content, const QString &txnId = QString());
	Q_INVOKABLE void sendRoomEvent(const QString &roomId, const QString &eventType,
		const QJsonObject &content, const QString &txnId = QString());
	Q_INVOKABLE void joinRoom(const QString &roomId);
	Q_INVOKABLE void searchPublicRooms(const QString &directoryServer, const QString &searchTerm,
		int limit = 25, const QString &since = QString());
	Q_INVOKABLE void startDirectChat(const QString &userId);
	Q_INVOKABLE void inviteUserToRoom(const QString &roomId, const QString &userId);
	Q_INVOKABLE void leaveRoom(const QString &roomId);
	Q_INVOKABLE void changeRoomMember(const QString &roomId, const QString &userId,
		const QString &action, const QString &reason = QString());
	Q_INVOKABLE void updateRoomPowerLevels(const QString &roomId, const QString &memberId,
		const QJsonObject &content);
	Q_INVOKABLE void redactMemberMessages(const QString &roomId, const QString &memberId,
		const QString &reason = QString());
	Q_INVOKABLE void uploadFileAndSend(const QString &roomId, const QString &filePath, const QString &mimeType,
		const QString &messageType, const QString &body, const QString &txnId);
	Q_INVOKABLE void retryFailedOutbox();
	Q_INVOKABLE void requestAvatar(const QString &key, const QString &mxcUrl);
	Q_INVOKABLE void requestImage(const MatrixTextEvent &event);
	Q_INVOKABLE void requestDisplayName(const QString &userId);
	Q_INVOKABLE void requestRoomName(const QString &roomId);
	Q_INVOKABLE void refreshRoomMetadata(const QString &roomId);
	Q_INVOKABLE void requestRoomPowerLevels(const QString &roomId);
	Q_INVOKABLE void requestJoinedMembers(const QString &roomId, bool forceRefresh = false);
	Q_INVOKABLE void refreshRosterSnapshot();
	Q_INVOKABLE void setKnownRoomTypes(const QVariantMap &roomTypes);
	Q_INVOKABLE void requestHistoricalImages(const QString &roomId,
		const QList<MatrixTimelineEvent> &events);
	Q_INVOKABLE bool requestSasVerification(const QString &transactionId, const QString &userId,
		const QString &deviceId);
	Q_INVOKABLE bool cancelSasVerification(const QString &transactionId, const QString &userId,
		const QString &deviceId);
	Q_INVOKABLE bool acceptSasVerification(const QString &transactionId, const QString &userId,
		const QString &deviceId);
	Q_INVOKABLE bool startSasVerification(const QString &transactionId, const QString &userId,
		const QString &deviceId);
	Q_INVOKABLE bool confirmSasVerification(const QString &transactionId, const QString &userId,
		const QString &deviceId);
	Q_INVOKABLE bool markRoomRead(const QString &roomId, const QString &eventId);
	QList<MatrixTextEvent> messageHistory(const QString &roomId);
	void requestMessageHistory(const QString &roomId);
	QList<MatrixTextEvent> historyBackfill(const QString &roomId, int limit);
	Q_INVOKABLE bool requestUndecryptableEventKey(const QString &roomId, const QString &eventId);
	Q_INVOKABLE void setOwnAvatar(const QByteArray &imageData);
	Q_INVOKABLE void setOwnDisplayName(const QString &displayName);

signals:
	void connectionStateChanged(int state);  // 0=disconnected, 1=connecting, 2=connected
	void loginSuccess(const QString &userId, const QString &accessToken,
		const QString &deviceId);
	void loginSuccessForSession(const QString &userId, const QString &accessToken,
		const QString &deviceId, quint64 sessionGeneration);
	void loginError(const QString &error);
	void loginErrorForSession(const QString &error, quint64 sessionGeneration);
	void syncReceived(const QList<MatrixTextEvent> &events);
	void accountAvatarUpdateFinished(const QString &userId, bool success,
		const QString &avatarUrl, const QString &error);
	void accountDisplayNameUpdateFinished(const QString &userId, bool success,
		const QString &displayName, const QString &error);
	void initialSyncCompleted();
	void ssssRecoveryFinished(bool success, const QString &error);
	void syncError(const QString &error);
	void messageSent(const QString &messageId);
	void sendError(const QString &error);
	void messageDeliveryChanged(const QString &conversationId, const QString &transactionId,
		const QString &status, const QString &serverEventId);
	void messageReceived(const BasicMessage &message);  // Protocol-neutral message signal
	void messageHistoryChanged(const QString &roomId, const QList<MatrixTextEvent> &events);
	void historyBackupWriteFinished(const QString &roomId);
	void historicalBackupFinished();
	void presenceReceived(const ProtocolPresenceUpdate &update);  // Protocol-neutral presence signal
	void typingChanged(const ProtocolTypingUpdate &update);  // Protocol-neutral typing signal
	void receiptReceived(const MatrixReceipt &receipt);
	void notificationEventReceived(const MatrixNotificationEvent &event);
	void roomInviteReceived(const QString &roomId, const QString &inviterId,
		const QString &roomName);
	void avatarImageReceived(const QString &key, const QImage &image);
	void displayNameReceived(const QString &userId, const QString &displayName);
	void roomNameReceived(const QString &roomId, const QString &roomName);
	void publicRoomsReceived(const MatrixPublicRooms::Result &result);
	void roomMembershipResult(const QString &roomId, const QString &action,
		bool success, const QString &error);
	void directRoomCreated(const QString &userId, const QString &roomId, const QString &error);
	void rosterChanged(const QList<ProtocolRoom> &rooms);
	void roomMetadataChanged(const ProtocolRoom &room);
	void roomPowerLevelsChanged(const QString &roomId, const QJsonObject &content);
	void memberRedactionFinished(const QString &roomId, const QString &memberId,
		int succeeded, int total, const QString &error);
	void roomMemberActionFailed(const QString &roomId, const QString &memberId,
		const QString &action, const QString &error);
	void roomKeyRequestReceived(const QString &sender, const QString &deviceId,
		const QString &roomId, const QString &sessionId, const QString &requestId);
	void deviceKeysReceived(const QString &userId, const QString &deviceId,
		const QJsonObject &deviceKeys);
	void oneTimeKeyReceived(const QString &userId, const QString &deviceId,
		const QString &keyId, const QString &key);
	void verificationStateChanged(const QString &transactionId, const QString &state);
	void verificationRequestReceived(const QString &transactionId, const QString &userId,
		const QString &deviceId);
	void deviceTrustChanged(const QString &userId, const QString &deviceId);
	void verificationSasAvailable(const QString &transactionId, const QStringList &emoji,
		const QString &decimal);

private slots:
	void onReplyFinished(QNetworkReply *reply);
	void onLoginFinished(QNetworkReply *reply);
	void uploadOlmKeys(int generateCount = 50, bool replaceFallback = false);
	void createSyncFilter(bool roomsOnly);
	void queryDeviceKeys(const QString &userId, const QString &deviceId = QString());
	void queryOwnDevices();
	void claimOneTimeKey(const QString &userId, const QString &deviceId);
	void onSyncFinished(QNetworkReply *reply);
	void dispatchSyncEventBatch(const QList<MatrixTextEvent> &events);
	void onSendFinished(QNetworkReply *reply);
	void onRoomEncryptionStateFinished(QNetworkReply *reply);
	void onRoomPowerLevelsStateFinished(QNetworkReply *reply);
	void onRoomMetadataStateFinished(QNetworkReply *reply);
	void onMemberRedactionFinished(QNetworkReply *reply);

private:
	friend class MatrixNetworkTestAccess;
	void completeHistoryBackupWrite(const QString &roomId);

	void runDatabaseAt(int sourceLine,
		const std::function<void(MatrixDatabase &)> &operation);
	void runDatabase(const std::function<void(MatrixDatabase &)> &operation)
	{
		runDatabaseAt(__LINE__, operation);
	}
	void runDatabaseNamed(const char *operationName,
		const std::function<void(MatrixDatabase &)> &operation);
	void resetNamedDatabaseDispatchStats();
	int namedDatabaseDispatchCount(const QString &operationName) const;
	void reportDatabaseDispatchStats();
	void resetDatabaseDispatchStats();

	quint64 lastSyncDatabaseDispatchCount() const { return FLastSyncDatabaseDispatchCount; }

	QString databaseProfileDirectory() const;
	bool validateAndNormalizeServerUrl(const QString &serverUrl, QString &normalized) const;
	QString constructUrl(const QString &path) const;
	void setDefaultRequestHeaders(QNetworkRequest &request) const;
	void setAuthenticatedJsonRequestHeaders(QNetworkRequest &request) const;
	void issueRoomStateRequest(const QString &roomId, const QString &statePath,
		const QString &requestType, quint64 requestId);
	void restorePersistedAccountState();
	QNetworkReply *postRoomAction(const QString &roomId, const QString &action,
		const QJsonObject &content, const QString &requestType,
		const QString &memberId = QString());
	void updateOwnAvatarProfile(const QString &userId, const QString &avatarUrl);
	QString generateTransactionId() const;
	void emitLoginFailure(const QString &error, quint64 sessionGeneration);

	// In-flight request tracking
	bool isRequestInProgress() const;
	void setRequestType(RequestType type);

	void cleanupReply(QNetworkReply *reply);
	void scheduleSyncRetry(int delayMs = 1000);
	void loadMessageHistory();
	void trimMessageHistory(const QString &roomId);
	void scheduleHistoryBackupWrite(const QString &roomId, QList<MatrixTextEvent> events);
	void flushHistoryBackupWrite(const QString &roomId);
	void saveMessageHistory(const QString &roomId) const;
	void saveSyncHistoryBackup(const QList<MatrixTextEvent> &events);
	void checkHistoricalBackup();
	void restorePersistedRooms(const QList<MatrixCachedRoom> &cachedRooms);
	void emitRosterSnapshot(bool refreshVerificationStates = true);
	void flushRosterSnapshot();
	void emitRoomMetadataUpdate(const QString &roomId, bool refreshVerificationStates = true);
	bool mergeMessageEvent(const MatrixTextEvent &event, bool fromHistoryBackfill = false,
		bool deferUiDelivery = false);
	void dispatchRetriedEncryptedEvents(const QList<MatrixTextEvent> &events);
	bool replacePendingEvent(const QString &roomId, const QString &transactionId,
		const MatrixTextEvent &serverEvent);
	void retryPendingEncryptedEvents(const QString &roomId, const QString &sessionId);
	void retryPendingOlmRoomKeyEvents(const QString &userId,
		const QMap<QString, QByteArray> *verifiedDeviceKeys = nullptr);
	void sendForwardedRoomKey(const QString &userId, const QString &deviceId,
		const QString &roomId, const QString &sessionId, const QString &requestId,
		quint32 minimumIndex = 0);
	void requestMissingRoomKey(const QString &sender, const QString &senderKey,
		const QString &roomId, const QString &sessionId,
		const QString &targetDeviceId = QString());
	bool sendEncryptedToDeviceEvent(const QString &userId, const QString &deviceId,
		const QString &eventType, const QJsonObject &eventContent,
		bool forceNewSession = false);
	void cancelMissingRoomKeyRequest(const QString &roomId, const QString &senderKey,
		const QString &sessionId);
	void schedulePendingEncryptedEventRetry(const QString &roomId, const QString &sessionId);
	bool distributeOutboundRoomKey(const QString &roomId, const QString &sessionId,
		const QByteArray &sessionKey);
	bool sendVerificationEvent(const QString &eventType, const QString &transactionId,
		const QString &userId, const QString &deviceId, const QJsonObject &content);
	void uploadOwnMasterKeySignature(const QJsonObject &masterKey);
	void requestSsssKeyDescription(const QString &keyId);
	void requestSsssSecret(const QString &secretName);
	void requestSsssSecretFromDevices(const QString &secretName);
	bool validateRecoveredMasterSecret();
	bool isOwnDeviceCrossSigningVerified(const QString &deviceId) const;
	void changeRoomMembership(const QString &roomId, const QString &action);
	void requestRoomEncryptionState(const QString &roomId);
	void queryDeviceKeysForRoom(const QString &roomId);
	void sendNextMemberRedaction(const QString &batchId);
	void finishMemberRedaction(const QString &batchId, const QString &error = QString());
	struct MemberRedactionBatch
	{
		QString roomId;
		QString memberId;
		QString reason;
		QString userId;
		QStringList eventIds;
		int nextEvent = 0;
		int succeeded = 0;
		quint64 loginGeneration = 0;
	};

	QString FServerUrl;
	QString FNormalizedServerUrl;
	QString FDatabaseProfileDirectory;
	QString FHistoryBackupDirectory;
	QString FAccesToken;
	QString FDeviceId;
	MatrixOlmCrypto FOlmCrypto;
	QString FUserId;
	QString FSyncToken;
	QString FActiveRoomId;
	QString FSyncFilterId;
	bool FFilterCreationAttempted = false;
	QMap<QString, ProtocolRoom> FRooms;
	QMap<QString, QString> FKnownRoomTypes;
	QSet<QString> FReplacedRoomIds;
	QSet<QString> FPromptedInviteRoomIds;
	QSet<QString> FDirectRoomIds;
	QSet<QString> FDisplayNameRequests;
	QSet<QString> FRoomNameRequests;
	QMap<QString, quint64> FRoomMetadataRequests;
	quint64 FRoomMetadataRequestCounter = 0;
	QMap<QString, quint64> FRoomEncryptionStateRequests;
	quint64 FRoomEncryptionStateQueryCounter = 0;
	QMap<QString, quint64> FRoomPowerLevelsRequests;
	quint64 FRoomPowerLevelsRequestCounter = 0;
	QMap<QString, MemberRedactionBatch> FMemberRedactionBatches;
	QMap<QString, QJsonArray> FPendingRoomEncryptionSends;
	QSet<QString> FPendingOlmRecoveryDevices;
	QMap<QString, QJsonArray> FPendingOlmRoomKeyEvents;
	QMap<QString, QPair<QString, QJsonObject>> FPendingForcedOlmEvents;
	QSet<QString> FJoinedMembersRequests;
	QSet<QString> FJoinedMembersLoaded;
	QSet<QString> FDeviceKeyQueries;
	QMap<QString, QMap<QString, QByteArray>> FPendingDeviceKeySaves;
	QMap<QString, QMap<QString, QByteArray>> FPendingCrossSigningSaves;
	QMap<QString, QMap<QString, QString>> FPendingVerifiedDeviceSaves;
	QMap<QString, QSet<QString>> FPendingCrossSigningRemovals;
	QMap<QString, QStringList> FPendingDeviceKeyReconciliations;
	QSet<QString> FPendingOlmSessionClears;
	QMap<QString, QMap<QString, QByteArray>> FSyncStoredDeviceKeys;
	QMap<QString, QMap<QString, QByteArray>> FSyncStoredCrossSigningKeys;
	QSet<QString> FAvatarRetries;
	QSet<QString> FAvatarLegacyFallbacks;
	QSet<QString> FAvatarRequestsInFlight;
	QSet<QString> FAvatarUnavailable;
	QSet<QString> FImageRequestsInFlight;
	QSet<QString> FForcedRoomKeyRequests;
	bool FHasDirectRoomData = false;
	bool FSyncInFlight = false;
	bool FSendInFlight = false;
	bool FKeysUploadInFlight = false;
	bool FKeysUploadCollisionRetried = false;
	bool FInitialSyncComplete = false;
	bool FRosterSnapshotScheduled = false;
	bool FRosterSnapshotVerificationRefresh = false;
	QSet<QString> FHistoryBackupWritesInFlight;
	QMap<QString, QList<MatrixTextEvent>> FPendingHistoryBackupEvents;
	QTimer *FHistoricalBackupTimer = nullptr;
	bool FHistoricalBackupInFlight = false;
	bool FUseHttp2 = false;
	QMap<QString, QList<MatrixTextEvent>> FMessageHistory;
	QSet<QString> FHistoryLoadedRooms;
	QSet<QString> FHistoryLoadRequests;
	QSet<QString> FPendingUndecryptableKeyLookups;
	QMap<QString, QString> FRoomPrevBatch;
	QSet<QString> FLimitedRooms;
	QStringList FHighlightBodyPatterns;
	QStringList FHighlightUserPatterns;
	RequestType FInFlightRequest;
	quint64 FActiveLoginGeneration = 0;
	QMap<QString, QJsonObject> FPendingKeyRequests;
	QSet<QString> FRequestedRoomKeys;
	QMap<QString, qint64> FRequestedRoomKeyTimes;
	QMap<QString, QString> FRoomKeyRequestIds;
	QMap<QString, QString> FRoomKeyRequestUsers;
	QMap<QString, QJsonObject> FPendingRoomKeyRequests;
	QMap<QString, QJsonObject> FPendingVerificationMacs;
	QSet<QString> FReadyVerificationMacs;
	QMap<QString, QJsonObject> FVerificationKeyQueryResponses;
	QString FSsssRecoveryInput;
	QString FSsssKeyId;
	QJsonObject FSsssKeyDescription;
	QByteArray FSsssDerivedKey;
	QMap<QString, QByteArray> FSsssSecrets;
	QSet<QString> FSsssPendingSecrets;
	QMap<QString, QString> FSsssSecretRequestIds;
	QMap<QString, QJsonArray> FPendingEncryptedMessages;
	QMap<QString, QString> FSasStates;
	QMap<QString, quint64> FSasTimeoutGenerations;
	QMap<QString, QByteArray> FSasPublicKeys;
	QMap<QString, QByteArray> FSasTheirPublicKeys;
	QMap<QString, QJsonObject> FSasStartContents;
	QMap<QString, QByteArray> FSasCommitments;
	QMap<QString, QString> FSasInitiatorUsers;
	QMap<QString, QString> FSasInitiatorDevices;
	QMap<QString, QString> FSasPeerDevices;
	bool FE2EESyncDiagnosticEmitted = false;

	QNetworkAccessManager *FNetworkAccessManager;
	QObject *FDatabaseWorker = nullptr;
	QElapsedTimer FDatabaseDispatchTimer;
	quint64 FDatabaseDispatchHandOffCount = 0;
	quint64 FDatabaseDispatchWorkerCount = 0;
	quint64 FDatabaseDispatchWallTotalNanoseconds = 0;
	qint64 FDatabaseDispatchWallMaxNanoseconds = 0;
	QMap<int, quint64> FDatabaseDispatchCounts;
	QMap<int, qint64> FDatabaseDispatchTotalNanoseconds;
	QMap<int, qint64> FDatabaseDispatchMaxNanoseconds;
	QMap<QString, quint64> FDatabaseNamedDispatchCounts;
	QMap<QString, qint64> FDatabaseNamedDispatchTotalNanoseconds;
	QMap<QString, qint64> FDatabaseNamedDispatchMaxNanoseconds;
	QMap<int, qint64> FDatabaseDispatchWorkerNanoseconds;
	QMap<QString, qint64> FDatabaseNamedDispatchWorkerNanoseconds;
	quint64 FLastSyncDatabaseDispatchCount = 0;
	std::atomic<quint64> FCurrentSyncDatabaseDispatchCount{0};

};

#endif // MATRIXNETWORK_H