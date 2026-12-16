#include "matrixdatabaseworker.h"
#include "matrixnetwork.h"
#include "matrixolm.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QNetworkReply>
#include <QEventLoop>
#include <QHostAddress>
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QStringList>

#include <cstring>
#include <iostream>

bool testForcedOlmRecoveryAvoidsDatabaseRoundTrip();

class MatrixNetworkTestAccess
{
public:
    static void processSyncResponse(MatrixNetwork &network, QNetworkReply *reply)
    {
        network.onSyncFinished(reply);
    }

    static void resetDatabaseDispatchStats(MatrixNetwork &network)
    {
        network.resetDatabaseDispatchStats();
    }

    static MatrixOlmCrypto &crypto(MatrixNetwork &network)
    {
        return network.FOlmCrypto;
    }

    static bool decryptOlm(MatrixNetwork &network, const QString &sender,
        const QString &senderKey, int messageType, const QByteArray &ciphertext,
        QString &sessionId, const QString &senderDevice)
    {
        QByteArray plaintext;
        network.runDatabase([&](MatrixDatabase &database) {
            plaintext = network.FOlmCrypto.decryptOlm(database, sender, senderKey,
                messageType, ciphertext, sessionId, senderDevice);
        });
        return !plaintext.isEmpty();
    }

    static bool requestOlmSessionRecovery(MatrixNetwork &network,
        const QString &userId, const QString &deviceId)
    {
        return network.sendEncryptedToDeviceEvent(userId, deviceId,
            QStringLiteral("m.dummy"), QJsonObject(), true);
    }

    static void configureE2eeSync(MatrixNetwork &network, MatrixDatabaseWorker *worker,
        const QString &userId, const QString &deviceId)
    {
        network.FUserId = userId;
        network.FDeviceId = deviceId;
        network.FAccesToken = QStringLiteral("synthetic-e2ee-token");
        network.FFilterCreationAttempted = true;
        network.setDatabaseWorker(worker);
    }

    static QList<MatrixTextEvent> history(const MatrixNetwork &network, const QString &roomId)
    {
        return network.FMessageHistory.value(roomId);
    }

    static int pendingOlmRoomKeyCount(const MatrixNetwork &network, const QString &userId)
    {
        return network.FPendingOlmRoomKeyEvents.value(userId).size();
    }

    static void retryPendingOlmRoomKeyEvents(MatrixNetwork &network, const QString &userId)
    {
        network.retryPendingOlmRoomKeyEvents(userId);
    }

    static int namedDatabaseDispatchCount(const MatrixNetwork &network, const QString &name)
    {
        return network.namedDatabaseDispatchCount(name);
    }

    static void resetNamedDatabaseDispatchStats(MatrixNetwork &network)
    {
        network.resetNamedDatabaseDispatchStats();
    }

    static int pendingOlmRoomKeyEventCount(MatrixNetwork &network, const QString &userId)
    {
        return network.FPendingOlmRoomKeyEvents.value(userId).size();
    }

    static int retryMegolmPersistenceCallCount(const MatrixNetwork &network)
    {
        return network.namedDatabaseDispatchCount(QStringLiteral("sync.to_device_retry_persist"));
    }

    static int inboundMegolmBatchPersistCount(const MatrixNetwork &network)
    {
        return network.namedDatabaseDispatchCount(QStringLiteral("sync.to_device_megolm_persist"));
    }


    static int namedDatabaseHandoffCount(const MatrixNetwork &network)
    {
        return static_cast<int>(network.FDatabaseDispatchHandOffCount);
    }

    static int verificationMacTrustHandoffCount(const MatrixNetwork &network)
    {
        return network.namedDatabaseDispatchCount(QStringLiteral("verification.mac_trust"));
    }

    static int secretTrustHandoffCount(const MatrixNetwork &network)
    {
        return network.namedDatabaseDispatchCount(QStringLiteral("sync.to_device_secret_trust"));
    }

    static void setAccessToken(MatrixNetwork &network, const QString &token)
    {
        network.FAccesToken = token;
    }

    static void setInitialSyncComplete(MatrixNetwork &network, bool complete)
    {
        network.FInitialSyncComplete = complete;
    }

    static void resetPendingOlmRoomKeyEvents(MatrixNetwork &network, const QString &userId)
    {
        network.FPendingOlmRoomKeyEvents.remove(userId);
    }

    static bool loadOlmSession(MatrixDatabaseWorker *worker, const QString &userId,
        const QString &deviceId, QString &sessionId, QByteArray *storedPickle = nullptr)
    {
        bool loaded = false;
        QMetaObject::invokeMethod(worker, [&]() {
            worker->execute([&](MatrixDatabase &database) {
                QByteArray pickle;
                loaded = database.loadOlmSession(userId, deviceId, sessionId, pickle);
                if (storedPickle)
                    *storedPickle = pickle;
            });
        }, Qt::BlockingQueuedConnection);
        return loaded;
    }

    static QString olmSessionId(MatrixNetwork &network, const QString &userId,
        const QString &deviceId)
    {
        QString sessionId;
        network.runDatabase([&](MatrixDatabase &database) {
            sessionId = network.FOlmCrypto.olmSessionId(database, userId, deviceId);
        });
        return sessionId;
    }


    static bool loadDeviceKeys(MatrixDatabaseWorker *worker, const QString &userId,
        const QString &deviceId, QByteArray *storedKeys = nullptr)
    {
        bool loaded = false;
        QMetaObject::invokeMethod(worker, [&]() {
            worker->execute([&](MatrixDatabase &database) {
                QByteArray keys;
                loaded = database.loadDeviceKeys(userId, deviceId, keys);
                if (storedKeys)
                    *storedKeys = keys;
            });
        }, Qt::BlockingQueuedConnection);
        return loaded;
    }

    static bool loadMegolmSession(MatrixDatabaseWorker *worker, const QString &sessionId,
        QString &roomId, QString &senderKey)
    {
        bool loaded = false;
        QMetaObject::invokeMethod(worker, [&]() {
            worker->execute([&](MatrixDatabase &database) {
                QByteArray pickle;
                loaded = database.loadMegolmSession(sessionId, roomId, senderKey, pickle);
            });
        }, Qt::BlockingQueuedConnection);
        return loaded;
    }

    static void setUserId(MatrixNetwork &network, const QString &userId)
    {
        network.FUserId = userId;
    }

    static void setRedactionIdentity(MatrixNetwork &network, const QString &userId)
    {
        network.FUserId = userId;
        network.FActiveLoginGeneration = 7;
    }

    static bool roomIsEncrypted(const MatrixNetwork &network, const QString &roomId)
    {
        return network.FRooms.value(roomId).isEncrypted;
    }

    static bool roomEncryptionStateKnown(const MatrixNetwork &network, const QString &roomId)
    {
        return network.FRooms.value(roomId).encryptionStateKnown;
    }

    static bool roomExists(const MatrixNetwork &network, const QString &roomId)
    {
        return network.FRooms.contains(roomId);
    }

    static void addUnknownJoinedRoom(MatrixNetwork &network, const QString &roomId)
    {
        ProtocolRoom room;
        room.id = roomId;
        room.name = roomId;
        room.membership = QStringLiteral("join");
        room.isJoined = true;
        room.isAvailable = true;
        network.FRooms.insert(roomId, room);
    }

    static void addDirectRoom(MatrixNetwork &network, const QString &roomId,
        const QStringList &memberIds, bool isDirect, bool isJoined)
    {
        ProtocolRoom room;
        room.id = roomId;
        room.name = roomId;
        room.membership = isJoined ? QStringLiteral("join") : QStringLiteral("leave");
        room.isJoined = isJoined;
        room.isAvailable = true;
        room.isDirect = isDirect;
        for (const QString &memberId : memberIds) {
            ProtocolRosterEntry member;
            member.id = memberId;
            member.isValid = true;
            room.members.append(member);
        }
        network.FRooms.insert(roomId, room);
        if (isDirect) {
            network.FDirectRoomIds.insert(roomId);
            network.FHasDirectRoomData = true;
        }
    }

    static void suppressBackgroundSync(MatrixNetwork &network)
    {
        network.FSyncInFlight = true;
    }

    static void restorePersistedRooms(MatrixNetwork &network)
    {
        auto *worker = qobject_cast<MatrixDatabaseWorker *>(network.FDatabaseWorker);
        QList<MatrixCachedRoom> cachedRooms;
        if (worker)
            QMetaObject::invokeMethod(worker, [worker, &cachedRooms]() {
                cachedRooms = worker->loadPersistedRooms();
            }, Qt::BlockingQueuedConnection);
        network.restorePersistedRooms(cachedRooms);
    }

    static QStringList redactionMetadataKeys()
    {
        return {QStringLiteral("body"), QStringLiteral("format"), QStringLiteral("formatted_body"),
            QStringLiteral("m.new_content"), QStringLiteral("m.relates_to"), QStringLiteral("url"),
            QStringLiteral("file"), QStringLiteral("thumbnail_url"), QStringLiteral("filename"),
            QStringLiteral("attachments"), QStringLiteral("attachment_url"),
            QStringLiteral("attachment_file"), QStringLiteral("attachment_thumbnail_url"),
            QStringLiteral("image_data"), QStringLiteral("image_url"), QStringLiteral("file_path")};
    }

    static void seedCachedTextEvent(MatrixNetwork &network, const QString &eventId, const QString &roomId,
        const QString &senderId, const QString &timestamp, const QString &contentBody)
    {
        MatrixTextEvent event;
        event.roomId = roomId;
        event.eventId = eventId;
        event.userId = senderId;
        event.timestamp = timestamp;
        event.content = contentBody;
        event.messageType = QStringLiteral("m.text");
        event.attachments = {QStringLiteral("mxc://example.org/private-file")};
        for (const QString &key : redactionMetadataKeys())
            event.metadata.insert(key, QStringLiteral("private value"));
        event.metadata.insert(QStringLiteral("sentinel_field"), QStringLiteral("preserve"));
        network.FMessageHistory[roomId].append(event);
    }

    static void prepareE2eeSync(MatrixNetwork &network, MatrixDatabaseWorker *worker,
        const QString &userId, const QString &deviceId)
    {
        network.FUserId = userId;
        network.FDeviceId = deviceId;
        network.FAccesToken = QStringLiteral("synthetic-e2ee-token");
        network.FFilterCreationAttempted = true;
        network.setDatabaseWorker(worker);
    }

    static QList<MatrixTextEvent> cachedTextEvents(const MatrixNetwork &network,
        const QString &roomId)
    {
        return network.FMessageHistory.value(roomId);
    }

    static QString serverUrl(const MatrixNetwork &network)
    {
        return network.FServerUrl;
    }

    static int pendingForcedOlmEventCount(const MatrixNetwork &network)
    {
        return network.FPendingForcedOlmEvents.size();
    }

    static int pendingDatabaseHandoffCount(const MatrixNetwork &network)
    {
        return static_cast<int>(network.FDatabaseDispatchHandOffCount);
    }

    static int eventDatabaseHandoffCount(const MatrixNetwork &network)
    {
        return static_cast<int>(network.FDatabaseDispatchHandOffCount);
    }

    static int lastSyncDatabaseDispatchCount(const MatrixNetwork &network)
    {
        return static_cast<int>(network.FLastSyncDatabaseDispatchCount);
    }

    static int databaseNamedDispatchCount(const MatrixNetwork &network, const QString &name)
    {
        return static_cast<int>(network.FDatabaseNamedDispatchCounts.value(name));
    }


    static int decryptDispatchCount(const MatrixNetwork &network)
    {
        return static_cast<int>(network.FDatabaseNamedDispatchCounts.value(
            QStringLiteral("sync.to_device_decrypt")));
    }


    static int namedDispatchCount(const MatrixNetwork &network, const QString &name)
    {
        return static_cast<int>(network.FDatabaseNamedDispatchCounts.value(name));
    }

    static int deviceKeyQueryCount(const MatrixNetwork &network)
    {
        return network.FDeviceKeyQueries.size();
    }

};

namespace {

template <typename RequestHandler>
void connectHttpRequestHandler(QTcpServer &server, RequestHandler handleRequest)
{
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&server, handleRequest]() {
        while (server.hasPendingConnections()) {
            QTcpSocket *socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, handleRequest]() { handleRequest(socket); });
            if (socket->bytesAvailable() > 0)
                handleRequest(socket);
        }
    });
}

class SyntheticSyncReply final : public QNetworkReply
{
public:
    explicit SyntheticSyncReply(const QByteArray &body, QObject *parent = nullptr)
        : QNetworkReply(parent), FBody(body)
    {
        const QNetworkRequest request(QUrl(QStringLiteral("https://matrix.example/_matrix/client/v3/sync")));
        setRequest(request);
        setUrl(request.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, 200);
        open(QIODevice::ReadOnly);
        setFinished(true);
    }

    void abort() override {}
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        if (FOffset >= FBody.size())
            return -1;
        const qint64 size = qMin(maxSize, static_cast<qint64>(FBody.size()) - FOffset);
        std::memcpy(data, FBody.constData() + FOffset, static_cast<size_t>(size));
        FOffset += size;
        return size;
    }

private:
    QByteArray FBody;
    qint64 FOffset = 0;
};

bool readStoredEncryption(MatrixDatabaseWorker *worker, const QString &roomId, bool &encrypted,
    bool &encryptionStateKnown)
{
    bool found = false;
    QMetaObject::invokeMethod(worker, [worker, roomId, &found, &encrypted, &encryptionStateKnown]() {
        worker->execute([roomId, &found, &encrypted, &encryptionStateKnown](MatrixDatabase &database) {
            for (const MatrixStoredRoom &room : database.roomStates()) {
                if (room.roomId == roomId) {
                    found = true;
                    encrypted = room.isEncrypted;
                    encryptionStateKnown = room.encryptionStateKnown;
                    break;
                }
            }
        });
    }, Qt::BlockingQueuedConnection);
    return found;
}

bool testRoomEncryptionLookup(MatrixNetwork &network, const QString &roomId, bool encryptedState)
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return false;
    const bool startedUnknown = MatrixNetworkTestAccess::roomExists(network, roomId) &&
        !MatrixNetworkTestAccess::roomEncryptionStateKnown(network, roomId);
    int requestCount = 0;
    int stateRequests = 0;
    int outboundEvents = 0;
    bool sendAcknowledged = false;
    bool unexpectedRequest = false;
    QList<QByteArray> requestLines;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    const auto handleRequest = [&requestCount, &stateRequests, &outboundEvents, &unexpectedRequest,
        &requestLines, &loop, encryptedState](QTcpSocket *socket) {
        const QByteArray request = socket->readAll();
        if (request.isEmpty())
            return;
        ++requestCount;
        const QByteArray requestLine = request.left(request.indexOf(char(13)));
        requestLines.append(requestLine);
        QJsonObject responseObject;
        QByteArray statusLine;
        if (requestLine.startsWith("GET ") && requestLine.contains("/state/m.room.encryption/")) {
            ++stateRequests;
            if (encryptedState) {
                responseObject = QJsonObject{{QStringLiteral("algorithm"),
                    QStringLiteral("m.megolm.v1.aes-sha2")}};
                statusLine = QByteArrayLiteral("HTTP/1.1 200 OK\r\n");
            } else {
                responseObject = QJsonObject{{QStringLiteral("errcode"), QStringLiteral("M_NOT_FOUND")},
                    {QStringLiteral("error"), QStringLiteral("No encryption state")}};
                statusLine = QByteArrayLiteral("HTTP/1.1 404 Not Found\r\n");
            }
        } else if (requestLine.startsWith("PUT ") && requestLine.contains("/send/")) {
            ++outboundEvents;
            responseObject = QJsonObject{{QStringLiteral("event_id"), QStringLiteral("$synthetic-send")}};
            statusLine = QByteArrayLiteral("HTTP/1.1 200 OK\r\n");
        } else {
            unexpectedRequest = true;
            responseObject = QJsonObject{{QStringLiteral("errcode"), QStringLiteral("M_UNRECOGNIZED")}};
            statusLine = QByteArrayLiteral("HTTP/1.1 400 Bad Request\r\n");
        }
        const QByteArray body = QJsonDocument(responseObject).toJson(QJsonDocument::Compact);
        QByteArray response = statusLine + QByteArrayLiteral("Content-Type: application/json\r\nContent-Length: ");
        response += QByteArray::number(body.size());
        response += QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + body;
        socket->write(response);
        socket->disconnectFromHost();
    };
    connectHttpRequestHandler(server, handleRequest);

    const QString originalServer = MatrixNetworkTestAccess::serverUrl(network);
    network.setServerUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("synthetic-token"));
    const auto resolvedConnection = QObject::connect(&network, &MatrixNetwork::rosterChanged,
        &loop, [&loop, &network, roomId, encryptedState, &outboundEvents]() {
            if (MatrixNetworkTestAccess::roomEncryptionStateKnown(network, roomId) &&
                (encryptedState || outboundEvents > 0))
                loop.quit();
        });
    const auto sentConnection = QObject::connect(&network, &MatrixNetwork::messageSent,
        &loop, [&loop, &sendAcknowledged](const QString &messageId) {
            if (messageId == QStringLiteral("$synthetic-send")) {
                sendAcknowledged = true;
                loop.quit();
            }
        });
    MatrixNetworkTestAccess::resetDatabaseDispatchStats(network);
    MatrixNetworkTestAccess::resetNamedDatabaseDispatchStats(network);
    timeout.start(3000);
    network.sendTextMessage(roomId,
        QStringLiteral("synthetic plaintext"), QStringLiteral("txn-unknown-state"));
    loop.exec();
    QObject::disconnect(resolvedConnection);
    QObject::disconnect(sentConnection);

    MatrixNetworkTestAccess::setAccessToken(network, QString());
    network.setServerUrl(originalServer);
    const bool correctSend = encryptedState ? outboundEvents == 0 :
        outboundEvents == 1 && sendAcknowledged && requestLines.size() == 2 &&
            requestLines.last().contains("/send/m.room.message/txn-unknown-state");
    const bool requestedState = startedUnknown && stateRequests == 1 && correctSend && !unexpectedRequest &&
        MatrixNetworkTestAccess::roomEncryptionStateKnown(network, roomId) &&
        MatrixNetworkTestAccess::roomIsEncrypted(network, roomId) == encryptedState;
    if (!requestedState) {
        std::cerr << "state lookup requests=" << stateRequests << ", outbound events="
            << outboundEvents << ", total requests=" << requestCount << '\n';
        for (const QByteArray &line : requestLines)
            std::cerr << line.constData() << '\n';
    }
    return requestedState;
}

bool testRoomNameFallsBackToFullState()
{
    const QString roomId = QStringLiteral("!room-name:example.org");
    const QString expectedName = QStringLiteral("Fallback room name");
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return false;

    MatrixNetwork network;
    network.setServerUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("synthetic-room-name-token"));

    QList<QByteArray> requestLines;
    QString receivedName;
    bool receivedRoomName = false;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&network, &MatrixNetwork::roomNameReceived, &loop,
        [&loop, &roomId, &receivedName, &receivedRoomName](const QString &receivedRoomId,
            const QString &roomName) {
            if (receivedRoomId != roomId)
                return;
            receivedName = roomName;
            receivedRoomName = true;
            loop.quit();
        });

    const auto handleRequest = [&requestLines](QTcpSocket *socket) {
        QByteArray request = socket->property("roomNameRequestBuffer").toByteArray();
        request += socket->readAll();
        socket->setProperty("roomNameRequestBuffer", request);
        if (socket->property("roomNameResponseSent").toBool())
            return;
        const int headerEnd = request.indexOf(QByteArrayLiteral("\r\n\r\n"));
        if (headerEnd < 0)
            return;
        socket->setProperty("roomNameResponseSent", true);
        const QByteArray requestLine = request.left(request.indexOf('\r'));
        requestLines.append(requestLine);

        QByteArray statusLine;
        QByteArray body;
        if (requestLine.contains("/state/m.room.name ")) {
            statusLine = QByteArrayLiteral("HTTP/1.1 404 Not Found\r\n");
            body = QByteArrayLiteral("{\"errcode\":\"M_NOT_FOUND\",\"error\":\"no name state\"}");
        } else if (requestLine.contains("/state ")) {
            statusLine = QByteArrayLiteral("HTTP/1.1 200 OK\r\n");
            body = QByteArrayLiteral(
                "[{\"type\":\"m.room.name\",\"state_key\":\"\","
                "\"content\":{\"name\":\"Fallback room name\"}}]");
        } else {
            statusLine = QByteArrayLiteral("HTTP/1.1 400 Bad Request\r\n");
            body = QByteArrayLiteral("{}");
        }
        QByteArray response = statusLine + QByteArrayLiteral(
            "Content-Type: application/json\r\nContent-Length: ");
        response += QByteArray::number(body.size());
        response += QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + body;
        socket->write(response);
        socket->flush();
        socket->disconnectFromHost();
    };
    connectHttpRequestHandler(server, handleRequest);

    timeout.start(3000);
    network.requestRoomName(roomId);
    loop.exec();
    MatrixNetworkTestAccess::setAccessToken(network, QString());

    const QByteArray directPath = QByteArrayLiteral(
        "GET /_matrix/client/v3/rooms/%21room-name%3Aexample.org/state/m.room.name ");
    const QByteArray fullStatePath = QByteArrayLiteral(
        "GET /_matrix/client/v3/rooms/%21room-name%3Aexample.org/state ");
    return receivedRoomName && receivedName == expectedName && requestLines.size() == 2 &&
        requestLines.at(0).startsWith(directPath) && requestLines.at(1).startsWith(fullStatePath);
}

bool testRoomPowerLevelsLookup()
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return false;
    MatrixNetwork network;
    const QString roomId = QStringLiteral("!member-actions:example.org");
    MatrixNetworkTestAccess::addUnknownJoinedRoom(network, roomId);
    network.setServerUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("synthetic-token"));

    const QJsonObject expected{{QStringLiteral("users_default"), 0},
        {QStringLiteral("kick"), 50}, {QStringLiteral("ban"), 50}};
    QString receivedRoomId;
    QJsonObject receivedContent;
    int requestCount = 0;
    bool validRequest = false;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&network, &MatrixNetwork::roomPowerLevelsChanged, &loop,
        [&loop, &receivedRoomId, &receivedContent](const QString &receivedRoom,
            const QJsonObject &content) {
            receivedRoomId = receivedRoom;
            receivedContent = content;
            loop.quit();
        });
    const auto handleRequest = [&requestCount, &validRequest](QTcpSocket *socket) {
        const QByteArray request = socket->readAll();
        if (request.isEmpty())
            return;
        ++requestCount;
        const QByteArray requestLine = request.left(request.indexOf(char(13)));
        validRequest = requestLine.startsWith("GET ") &&
            requestLine.contains("/state/m.room.power_levels/") &&
            request.contains("Authorization: Bearer synthetic-token");
        const QByteArray body = QByteArrayLiteral(
            "{\"users_default\":0,\"kick\":50,\"ban\":50}");
        QByteArray response = QByteArrayLiteral(
            "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: ");
        response += QByteArray::number(body.size());
        response += QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + body;
        socket->write(response);
        socket->disconnectFromHost();
    };
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [&server, handleRequest]() {
            while (server.hasPendingConnections()) {
                QTcpSocket *socket = server.nextPendingConnection();
                QObject::connect(socket, &QTcpSocket::readyRead, socket,
                    [socket, handleRequest]() { handleRequest(socket); });
                if (socket->bytesAvailable() > 0)
                    handleRequest(socket);
            }
        });

    timeout.start(1500);
    network.requestRoomPowerLevels(roomId);
    network.requestRoomPowerLevels(roomId); // Duplicate profile queries must coalesce.
    loop.exec();
    MatrixNetworkTestAccess::setAccessToken(network, QString());
    return receivedRoomId == roomId && receivedContent == expected &&
        requestCount == 1 && validRequest;
}

bool testRoomMemberModeration()
{
    const QString roomId = QStringLiteral("!moderation:example.org");
    const QString memberId = QStringLiteral("@member:example.org");
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return false;
    MatrixNetwork network;
    MatrixNetworkTestAccess::addUnknownJoinedRoom(network, roomId);
    network.setServerUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("moderation-test-token"));

    QList<QByteArray> requestLines;
    QList<QByteArray> requestHeaders;
    QList<QByteArray> requestBodies;
    QList<QPair<QString, QString>> failures;
    bool failureContextCorrect = true;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&network, &MatrixNetwork::roomMemberActionFailed, &loop,
        [&failures, &failureContextCorrect, &requestLines, &roomId, &memberId, &loop](
            const QString &failedRoom, const QString &failedMember, const QString &action,
            const QString &error) {
            failureContextCorrect = failureContextCorrect && failedRoom == roomId &&
                failedMember == memberId && !error.isEmpty();
            failures.append(qMakePair(action, error));
            if (failures.size() == 2 && requestLines.size() == 4)
                loop.quit();
        });
    const auto handleRequest = [&requestLines, &requestHeaders, &requestBodies, &failures, &loop](QTcpSocket *socket) {
        QByteArray request = socket->property("moderationRequestBuffer").toByteArray();
        request += socket->readAll();
        socket->setProperty("moderationRequestBuffer", request);
        const int headerEnd = request.indexOf(QByteArrayLiteral("\r\n\r\n"));
        if (headerEnd < 0)
            return;
        const QByteArray headers = request.left(headerEnd);
        int contentLength = 0;
        for (const QByteArray &line : headers.split('\n'))
            if (line.toLower().startsWith("content-length:"))
                contentLength = line.mid(line.indexOf(':') + 1).trimmed().toInt();
        if (request.size() < headerEnd + 4 + contentLength)
            return;
        const QByteArray requestLine = headers.left(headers.indexOf('\r'));
        if (requestLine.contains("/rooms/%21moderation%3Aexample.org/kick") ||
            requestLine.contains("/rooms/%21moderation%3Aexample.org/ban") ||
            requestLine.contains("/rooms/%21moderation%3Aexample.org/leave") ||
            requestLine.contains("/rooms/%21moderation%3Aexample.org/state/m.room.power_levels/")) {
            requestLines.append(requestLine);
            requestHeaders.append(headers);
            requestBodies.append(request.mid(headerEnd + 4, contentLength));
        }
        // Leave /sync unanswered: successful mutation handlers start a sync,
        // but it is outside the four requests under test.
        if (requestLine.contains("/sync"))
            return;
        const bool forbidden = requestLine.contains("/kick") || requestLine.contains("/state/m.room.power_levels/");
        const QByteArray responseBody = forbidden
            ? QByteArrayLiteral("{\"errcode\":\"M_FORBIDDEN\",\"error\":\"not allowed\"}")
            : QByteArrayLiteral("{}");
        QByteArray response = forbidden
            ? QByteArrayLiteral("HTTP/1.1 403 Forbidden\r\nContent-Type: application/json\r\nContent-Length: ")
            : QByteArrayLiteral("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: ");
        response += QByteArray::number(responseBody.size());
        response += QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + responseBody;
        socket->write(response);
        socket->disconnectFromHost();
        if (requestLines.size() == 4 && failures.size() == 2)
            loop.quit();
    };
    connectHttpRequestHandler(server, handleRequest);

    QJsonObject expectedPowerLevels;
    expectedPowerLevels.insert(QStringLiteral("users_default"), 0);
    expectedPowerLevels.insert(QStringLiteral("state_default"), 50);
    QJsonObject users;
    users.insert(memberId, 50);
    expectedPowerLevels.insert(QStringLiteral("users"), users);
    network.changeRoomMember(roomId, memberId, QStringLiteral("kick"), QStringLiteral("kick reason"));
    network.changeRoomMember(roomId, memberId, QStringLiteral("ban"), QStringLiteral("ban reason"));
    network.updateRoomPowerLevels(roomId, memberId, expectedPowerLevels);
    network.leaveRoom(roomId);
    timeout.start(3000);
    loop.exec();
    MatrixNetworkTestAccess::setAccessToken(network, QString());

    const QByteArray roomPath = QByteArrayLiteral("/rooms/%21moderation%3Aexample.org/");
    bool sawKick = false;
    bool sawBan = false;
    bool sawLeave = false;
    bool sawPowerUpdate = false;
    bool validAuthorization = requestHeaders.size() == 4;
    for (int i = 0; i < requestLines.size(); ++i) {
        validAuthorization = validAuthorization &&
            requestHeaders.at(i).contains("Authorization: Bearer moderation-test-token");
        const QByteArray &line = requestLines.at(i);
        const QJsonObject body = QJsonDocument::fromJson(requestBodies.at(i)).object();
        if (line.startsWith("POST ") && line.contains(roomPath + "kick"))
            sawKick = body.value(QStringLiteral("user_id")).toString() == memberId &&
                body.value(QStringLiteral("reason")).toString() == QStringLiteral("kick reason");
        else if (line.startsWith("POST ") && line.contains(roomPath + "ban"))
            sawBan = body.value(QStringLiteral("user_id")).toString() == memberId &&
                body.value(QStringLiteral("reason")).toString() == QStringLiteral("ban reason");
        else if (line.startsWith("POST ") && line.contains(roomPath + "leave"))
            sawLeave = requestBodies.at(i) == QByteArrayLiteral("{}");
        else if (line.startsWith("PUT ") && line.contains(roomPath + "state/m.room.power_levels/"))
            sawPowerUpdate = body == expectedPowerLevels;
    }
    bool sawKickFailure = false;
    bool sawRoleFailure = false;
    for (const auto &failure : failures) {
        sawKickFailure = sawKickFailure || failure.first == QStringLiteral("kick");
        sawRoleFailure = sawRoleFailure || failure.first == QStringLiteral("role");
    }
    return requestLines.size() == 4 && sawKick && sawBan && sawLeave && sawPowerUpdate &&
        validAuthorization && failures.size() == 2 && sawKickFailure && sawRoleFailure &&
        failureContextCorrect;
}

bool testRoomMemberRedaction(MatrixDatabaseWorker *worker)
{
    if (!worker)
        return false;
    const QString roomId = QStringLiteral("!redaction:example.org");
    const QString memberId = QStringLiteral("@member:example.org");
    QList<MatrixTimelineEvent> cachedEvents;
    for (const QString &eventId : {QStringLiteral("$redact-one:example.org"),
             QStringLiteral("$redact-two:example.org")}) {
        MatrixTimelineEvent event;
        event.roomId = roomId;
        event.eventId = eventId;
        event.eventType = QStringLiteral("m.room.message");
        event.sender = memberId;
        event.originTs = 1700000000000LL + cachedEvents.size();
        cachedEvents.append(event);
    }
    MatrixTimelineEvent unrelated;
    unrelated.roomId = roomId;
    unrelated.eventId = QStringLiteral("$other-sender:example.org");
    unrelated.eventType = QStringLiteral("m.room.message");
    unrelated.sender = QStringLiteral("@other:example.org");
    unrelated.originTs = 1700000000010LL;
    cachedEvents.append(unrelated);
    bool saved = false;
    const bool saveQueued = QMetaObject::invokeMethod(worker, [&]() {
        worker->execute([&](MatrixDatabase &database) {
            saved = database.appendTimelineEvents(roomId, cachedEvents);
        });
    }, Qt::BlockingQueuedConnection);
    if (!saveQueued || !saved)
        return false;

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return false;
    MatrixNetwork network;
    MatrixNetworkTestAccess::addUnknownJoinedRoom(network, roomId);
    network.setServerUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("synthetic-token"));
    MatrixNetworkTestAccess::setRedactionIdentity(network, QStringLiteral("@self:example.org"));
    if (!QMetaObject::invokeMethod(&network, "setDatabaseWorker", Qt::DirectConnection,
            Q_ARG(QObject *, static_cast<QObject *>(worker))))
        return false;

    int succeeded = -1;
    int total = -1;
    QString error;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&network, &MatrixNetwork::memberRedactionFinished, &loop,
        [&loop, &succeeded, &total, &error](const QString &, const QString &,
            int redacted, int count, const QString &failure) {
            succeeded = redacted;
            total = count;
            error = failure;
            loop.quit();
        });

    QList<QByteArray> requestLines;
    QList<QByteArray> bodies;
    bool validAuthorization = true;
    const auto handleRequest = [&requestLines, &bodies, &validAuthorization](QTcpSocket *socket) {
        QByteArray request = socket->property("redactionRequestBuffer").toByteArray();
        request += socket->readAll();
        socket->setProperty("redactionRequestBuffer", request);
        const int headerEnd = request.indexOf(QByteArrayLiteral("\r\n\r\n"));
        if (headerEnd < 0)
            return;
        int contentLength = 0;
        const QByteArray headers = request.left(headerEnd);
        for (const QByteArray &line : headers.split('\n'))
            if (line.toLower().startsWith("content-length:"))
                contentLength = line.mid(line.indexOf(':') + 1).trimmed().toInt();
        if (request.size() < headerEnd + 4 + contentLength)
            return;
        requestLines.append(headers.left(headers.indexOf('\r')));
        bodies.append(request.mid(headerEnd + 4, contentLength));
        validAuthorization = validAuthorization &&
            headers.contains("Authorization: Bearer synthetic-token");
        const QByteArray responseBody = QByteArrayLiteral("{\"event_id\":\"$redacted\"}");
        QByteArray response = QByteArrayLiteral(
            "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: ");
        response += QByteArray::number(responseBody.size());
        response += QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + responseBody;
        socket->write(response);
        socket->disconnectFromHost();
    };
    connectHttpRequestHandler(server, handleRequest);

    timeout.start(3000);
    network.redactMemberMessages(roomId, memberId, QStringLiteral("test reason"));
    loop.exec();
    MatrixNetworkTestAccess::setAccessToken(network, QString());
    QMetaObject::invokeMethod(&network, "setDatabaseWorker", Qt::DirectConnection,
        Q_ARG(QObject *, static_cast<QObject *>(nullptr)));
    const bool validTargets = requestLines.size() == 2 &&
        requestLines.at(0).startsWith("PUT ") &&
        requestLines.at(0).contains("/redact/%24redact-one%3Aexample.org/") &&
        requestLines.at(1).startsWith("PUT ") &&
        requestLines.at(1).contains("/redact/%24redact-two%3Aexample.org/");
    const bool validBodies = bodies.size() == 2 &&
        QJsonDocument::fromJson(bodies.value(0)).object().value(QStringLiteral("reason")).toString() ==
            QStringLiteral("test reason") &&
        QJsonDocument::fromJson(bodies.value(1)).object().value(QStringLiteral("reason")).toString() ==
            QStringLiteral("test reason");
    return succeeded == 2 && total == 2 && error.isEmpty() && validTargets &&
        validAuthorization && validBodies;
}

bool testExistingDirectChatReuse()
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return false;

    MatrixNetwork network;
    const QString ownUserId = QStringLiteral("@self:example.org");
    const QString contactUserId = QStringLiteral("@contact:example.org");
    MatrixNetworkTestAccess::setUserId(network, ownUserId);
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("synthetic-token"));
    network.setServerUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    MatrixNetworkTestAccess::addDirectRoom(network, QStringLiteral("!other-contact:example.org"),
        {ownUserId, QStringLiteral("@other:example.org")}, true, true);
    MatrixNetworkTestAccess::addDirectRoom(network, QStringLiteral("!not-direct:example.org"),
        {ownUserId, contactUserId}, false, true);
    MatrixNetworkTestAccess::addDirectRoom(network, QStringLiteral("!not-joined:example.org"),
        {ownUserId, contactUserId}, true, false);
    const QString matchingRoomId = QStringLiteral("!matching-direct:example.org");
    MatrixNetworkTestAccess::addDirectRoom(network, matchingRoomId,
        {ownUserId, contactUserId}, true, true);

    QString createdForUser;
    QString openedRoomId;
    QString error;
    int requestCount = 0;
    QObject::connect(&network, &MatrixNetwork::directRoomCreated, &network,
        [&createdForUser, &openedRoomId, &error](const QString &userId,
            const QString &roomId, const QString &failure) {
            createdForUser = userId;
            openedRoomId = roomId;
            error = failure;
        });
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [&server, &requestCount]() {
            while (server.hasPendingConnections()) {
                ++requestCount;
                QTcpSocket *socket = server.nextPendingConnection();
                socket->abort();
                socket->deleteLater();
            }
        });

    network.startDirectChat(contactUserId);
    QEventLoop loop;
    QTimer::singleShot(150, &loop, &QEventLoop::quit);
    loop.exec();
    MatrixNetworkTestAccess::setAccessToken(network, QString());
    return createdForUser == contactUserId && openedRoomId == matchingRoomId &&
        error.isEmpty() && requestCount == 0;
}

int fail(const char *message)
{
    std::cerr << message << '\n';
    return 1;
}

bool createLegacyRoomsDatabase(const QString &profileDirectory)
{
    const QString connectionName = QStringLiteral("matrix_room_encryption_legacy");
    bool created = false;
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        database.setDatabaseName(profileDirectory + QStringLiteral("/matrix.db"));
        if (database.open()) {
            QSqlQuery query(database);
            created = query.exec(QStringLiteral(
                "CREATE TABLE rooms (room_id TEXT PRIMARY KEY, room_type TEXT, room_version TEXT, "
                "name TEXT, topic TEXT, avatar_url TEXT, membership TEXT, "
                "is_direct INTEGER NOT NULL DEFAULT 0, is_encrypted INTEGER NOT NULL DEFAULT 0, "
                "replacement_room_id TEXT, prev_batch TEXT, limited INTEGER NOT NULL DEFAULT 0)"))
                && query.exec(QStringLiteral(
                    "INSERT INTO rooms (room_id, name, membership, is_encrypted) VALUES "
                    "('!legacy-encrypted:example.org', 'Legacy encrypted', 'join', 1)"))
                && query.exec(QStringLiteral(
                    "INSERT INTO rooms (room_id, name, membership, is_encrypted) VALUES "
                    "('!legacy-clear:example.org', 'Legacy clear', 'join', 0)"));
        }
    }
    QSqlDatabase::removeDatabase(connectionName);
    return created;
}

bool testStoredRoomMapping()
{
    MatrixStoredRoom stored;
    stored.roomId = QStringLiteral("!cached:example.org");
    stored.topic = QStringLiteral("Cached topic");
    stored.avatarUrl = QStringLiteral("mxc://example.org/room-avatar");
    stored.membership = QStringLiteral("join");
    stored.isDirect = true;
    stored.isEncrypted = true;
    stored.encryptionStateKnown = true;

    MatrixStoredMember member;
    member.userId = QStringLiteral("@member:example.org");
    member.displayName = QStringLiteral("Cached member");
    member.avatarUrl = QStringLiteral("mxc://example.org/member-avatar");
    const QList<MatrixStoredMember> members{member};

    ProtocolRoom room;
    room.roomType = QStringLiteral("preserve-existing-type");
    ProtocolRosterEntry existingMember;
    existingMember.id = QStringLiteral("@existing:example.org");
    room.members.append(existingMember);
    MatrixRoomCacheMapping::applyStoredRoom(stored, members, room);

    if (room.id == stored.roomId && room.name == stored.roomId &&
        room.subject == stored.topic && room.avatarUrl == stored.avatarUrl &&
        room.membership == stored.membership && room.isJoined && room.isDirect &&
        room.isEncrypted && room.encryptionStateKnown && room.isAvailable &&
        room.roomType == QStringLiteral("preserve-existing-type") &&
        room.members.size() == 2 && room.members.last().id == member.userId &&
        room.members.last().name == member.displayName &&
        room.members.last().avatarUrl == member.avatarUrl &&
        room.members.last().presence == QStringLiteral("unknown") &&
        room.members.last().isValid)
        return true;

    std::cerr << "stored room mapping did not preserve or restore protocol fields\n";
    return false;
}

} // namespace

bool testOlmRoomKeyArrivingBeforeDeviceKeys()
{
#if !HAVE_OLM
    return true;
#else
    const QString receiverUser = QStringLiteral("@receiver:example.org");
    const QString receiverDevice = QStringLiteral("RECEIVER");
    const QString senderUser = QStringLiteral("@sender:example.org");
    const QString senderDevice = QStringLiteral("SENDER");
    const QString roomId = QStringLiteral("!olm-room-key:example.org");
    QTemporaryDir profileDirectory;
    QTcpServer server;
    if (!profileDirectory.isValid() || !server.listen(QHostAddress::LocalHost, 0))
        return false;

    QThread databaseThread;
    auto *worker = new MatrixDatabaseWorker;
    worker->moveToThread(&databaseThread);
    QObject::connect(&databaseThread, &QThread::finished, worker, &QObject::deleteLater);
    databaseThread.start();
    bool opened = false;
    QMetaObject::invokeMethod(worker, [&]() {
        opened = worker->openForAccount(profileDirectory.path(),
            QStringLiteral("https://matrix.example"), receiverUser);
    }, Qt::BlockingQueuedConnection);
    if (!opened) {
        databaseThread.quit();
        databaseThread.wait();
        return false;
    }

    MatrixNetwork network;
    MatrixNetworkTestAccess::prepareE2eeSync(network, worker, receiverUser, receiverDevice);
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("synthetic-e2ee-token"));
    network.setServerUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
    MatrixOlmCrypto &receiverCrypto = MatrixNetworkTestAccess::crypto(network);
    QByteArray receiverPickleKey;
    QByteArray receiverPickle;
    const bool receiverInitialized = receiverCrypto.initializeNewAccount(receiverUser,
        receiverDevice, receiverPickleKey, receiverPickle);
    const QJsonObject receiverUpload = receiverInitialized
        ? QJsonDocument::fromJson(receiverCrypto.prepareKeysUpload(receiverUser,
            receiverDevice, 1, false)).object() : QJsonObject();
    const QJsonObject receiverIdentity = QJsonDocument::fromJson(
        receiverCrypto.identityKeysJson()).object();
    const QJsonObject receiverKeys = receiverUpload.value(QStringLiteral("one_time_keys")).toObject();
    const QString receiverOneTimeKey = receiverKeys.isEmpty() ? QString()
        : receiverKeys.constBegin().value().toObject().value(QStringLiteral("key")).toString();
    bool receiverSaved = false;
    QMetaObject::invokeMethod(worker, [&]() {
        worker->execute([&](MatrixDatabase &database) {
            receiverSaved = receiverCrypto.persistAccount(database);
            receiverSaved = receiverSaved && database.saveOlmAccount(receiverUser, receiverDevice,
                receiverPickleKey, receiverPickle);
        });
    }, Qt::BlockingQueuedConnection);
    bool receiverDeviceKeysSaved = false;
    QMetaObject::invokeMethod(worker, [&]() {
        worker->execute([&](MatrixDatabase &database) {
            receiverDeviceKeysSaved = database.saveDeviceKeys(receiverUser, receiverDevice,
                QJsonDocument(receiverUpload.value(QStringLiteral("device_keys")).toObject())
                    .toJson(QJsonDocument::Compact));
        });
    }, Qt::BlockingQueuedConnection);

    MatrixOlmCrypto senderCrypto;
    QByteArray senderPickleKey;
    QByteArray senderPickle;
    const bool senderInitialized = senderCrypto.initializeNewAccount(senderUser,
        senderDevice, senderPickleKey, senderPickle);
    const QJsonObject senderUpload = senderInitialized
        ? QJsonDocument::fromJson(senderCrypto.prepareKeysUpload(senderUser,
            senderDevice, 0, false)).object() : QJsonObject();
    const QJsonObject senderDeviceKeys = senderUpload.value(QStringLiteral("device_keys")).toObject();
    const QJsonObject senderIdentity = QJsonDocument::fromJson(
        senderCrypto.identityKeysJson()).object();
    const QString senderCurve = senderIdentity.value(QStringLiteral("curve25519")).toString();
    const QString senderEd = senderIdentity.value(QStringLiteral("ed25519")).toString();
    const QString receiverCurve = receiverIdentity.value(QStringLiteral("curve25519")).toString();
    const QString receiverEd = receiverIdentity.value(QStringLiteral("ed25519")).toString();

    QString megolmSessionId;
    QByteArray megolmSessionKey;
    QByteArray megolmPickle;
    const bool megolmCreated = senderCrypto.createOutboundMegolmSessionData(roomId,
        megolmSessionId, megolmSessionKey, megolmPickle);
    const QJsonObject roomMessage{
        {QStringLiteral("type"), QStringLiteral("m.room.message")},
        {QStringLiteral("room_id"), roomId},
        {QStringLiteral("sender"), senderUser},
        {QStringLiteral("content"), QJsonObject{
            {QStringLiteral("msgtype"), QStringLiteral("m.text")},
            {QStringLiteral("body"), QStringLiteral("room key recovered")}}}};
    const QByteArray megolmCiphertext = megolmCreated
        ? senderCrypto.encryptMegolmData(roomId,
            QJsonDocument(roomMessage).toJson(QJsonDocument::Compact), megolmSessionId,
            megolmPickle) : QByteArray();
    QString olmSessionId;
    QByteArray olmPickle;
    const bool olmSessionCreated = !receiverOneTimeKey.isEmpty() &&
        senderCrypto.createOlmSessionData(receiverUser, receiverDevice, receiverCurve.toUtf8(),
            receiverOneTimeKey.toUtf8(), olmSessionId, olmPickle);
    const QJsonObject olmPayload{
        {QStringLiteral("sender"), senderUser},
        {QStringLiteral("sender_device"), senderDevice},
        {QStringLiteral("recipient"), receiverUser},
        {QStringLiteral("keys"), QJsonObject{{QStringLiteral("ed25519"), senderEd}}},
        {QStringLiteral("recipient_keys"), QJsonObject{{QStringLiteral("ed25519"), receiverEd}}},
        {QStringLiteral("type"), QStringLiteral("m.room_key")},
        {QStringLiteral("content"), QJsonObject{
            {QStringLiteral("algorithm"), QStringLiteral("m.megolm.v1.aes-sha2")},
            {QStringLiteral("room_id"), roomId},
            {QStringLiteral("session_id"), megolmSessionId},
            {QStringLiteral("session_key"), QString::fromUtf8(megolmSessionKey)}}}};
    QJsonObject deviceKeysForQuery = senderDeviceKeys;
    const QString senderCurveId = QStringLiteral("curve25519:%1").arg(senderDevice);
    QJsonObject senderKeys = deviceKeysForQuery.value(QStringLiteral("keys")).toObject();
    senderKeys.insert(senderCurveId, senderCurve);
    deviceKeysForQuery.insert(QStringLiteral("keys"), senderKeys);
    QJsonObject signedSenderKeys = deviceKeysForQuery;
    signedSenderKeys.remove(QStringLiteral("signatures"));
    signedSenderKeys.remove(QStringLiteral("unsigned"));
    const QByteArray senderDeviceSignature = senderCrypto.signCanonicalJson(
        senderCrypto.canonicalJson(signedSenderKeys));
    deviceKeysForQuery.insert(QStringLiteral("signatures"), QJsonObject{{senderUser,
        QJsonObject{{QStringLiteral("ed25519:%1").arg(senderDevice),
            QString::fromLatin1(senderDeviceSignature)}}}});
    const bool deviceKeyFixtureValid = senderCrypto.verifyDeviceKeys(senderUser,
        senderDevice, deviceKeysForQuery);
    const bool senderCurveMatchesDeviceKey = senderKeys.value(senderCurveId).toString() == senderCurve;
    int olmMessageType = -1;
    const QByteArray olmCiphertext = olmSessionCreated
        ? senderCrypto.encryptOlmData(receiverUser, receiverDevice,
            QJsonDocument(olmPayload).toJson(QJsonDocument::Compact), olmMessageType,
            olmSessionId, olmPickle) : QByteArray();
    if (!receiverInitialized || !receiverSaved || senderDeviceKeys.isEmpty() || !deviceKeyFixtureValid ||
        !senderCurveMatchesDeviceKey || !receiverDeviceKeysSaved ||
        !megolmCreated || megolmCiphertext.isEmpty() || !olmSessionCreated ||
        olmCiphertext.isEmpty() || olmMessageType != 0) {
        std::cerr << "Olm room-key fixture setup: receiver_initialized=" << receiverInitialized
            << ", receiver_account_saved=" << receiverSaved
            << ", receiver_device_keys_saved=" << receiverDeviceKeysSaved
            << ", sender_device_keys=" << !senderDeviceKeys.isEmpty()
            << ", device_key_signature_valid=" << deviceKeyFixtureValid
            << ", sender_curve_matches_device_key=" << senderCurveMatchesDeviceKey
            << ", receiver_device_keys_saved=" << receiverDeviceKeysSaved
            << ", one_time_key_entries=" << receiverKeys.size()
            << ", one_time_key_id=" << receiverKeys.keys().value(0).toStdString()
            << ", megolm_created=" << megolmCreated
            << ", megolm_ciphertext_bytes=" << megolmCiphertext.size()
            << ", receiver_curve_chars=" << receiverCurve.size()
            << ", receiver_otk_chars=" << receiverOneTimeKey.size()
            << ", olm_session_created=" << olmSessionCreated
            << ", olm_ciphertext_bytes=" << olmCiphertext.size()
            << ", olm_message_type=" << olmMessageType << '\n';
        network.setDatabaseWorker(nullptr);
        QMetaObject::invokeMethod(worker, [worker]() { worker->close(); }, Qt::BlockingQueuedConnection);
        databaseThread.quit();
        databaseThread.wait();
        return false;
    }

    const QString receiverCurveId = QStringLiteral("curve25519:%1").arg(receiverDevice);
    const QString receiverCurveKey = receiverUpload.value(QStringLiteral("device_keys")).toObject()
        .value(QStringLiteral("keys")).toObject().value(receiverCurveId).toString();
    const auto encryptedToDeviceEvent = [&](const QByteArray &ciphertext, int messageType) {
        return QJsonObject{
        {QStringLiteral("type"), QStringLiteral("m.room.encrypted")},
        {QStringLiteral("sender"), senderUser},
        {QStringLiteral("content"), QJsonObject{
            {QStringLiteral("algorithm"), QStringLiteral("m.olm.v1.curve25519-aes-sha2")},
            {QStringLiteral("sender_key"), senderCurve},
            {QStringLiteral("ciphertext"), QJsonObject{{receiverCurveKey, QJsonObject{
                {QStringLiteral("type"), messageType},
                {QStringLiteral("body"), QString::fromUtf8(ciphertext)}}}}}}}};
    };
    QJsonArray toDeviceEvents{encryptedToDeviceEvent(olmCiphertext, olmMessageType)};
    for (int i = 0; i < 4; ++i) {
        int dummyMessageType = -1;
        const QByteArray dummyCiphertext = senderCrypto.encryptOlmData(receiverUser,
            receiverDevice, QJsonDocument(QJsonObject{
                {QStringLiteral("sender"), senderUser},
                {QStringLiteral("sender_device"), senderDevice},
                {QStringLiteral("recipient"), receiverUser},
                {QStringLiteral("keys"), QJsonObject{{QStringLiteral("ed25519"), senderEd}}},
                {QStringLiteral("recipient_keys"), QJsonObject{{QStringLiteral("ed25519"), receiverEd}}},
                {QStringLiteral("type"), QStringLiteral("m.dummy")},
                {QStringLiteral("content"), QJsonObject{{QStringLiteral("counter"), i}}}})
                    .toJson(QJsonDocument::Compact), dummyMessageType, olmSessionId, olmPickle);
        if (dummyCiphertext.isEmpty() || dummyMessageType < 0) {
            network.setDatabaseWorker(nullptr);
            QMetaObject::invokeMethod(worker, [worker]() { worker->close(); },
                Qt::BlockingQueuedConnection);
            databaseThread.quit();
            databaseThread.wait();
            return false;
        }
        toDeviceEvents.append(encryptedToDeviceEvent(
            dummyCiphertext, dummyMessageType));
    }
    const QJsonObject encryptionState{
        {QStringLiteral("type"), QStringLiteral("m.room.encryption")},
        {QStringLiteral("state_key"), QString()},
        {QStringLiteral("content"), QJsonObject{{QStringLiteral("algorithm"),
            QStringLiteral("m.megolm.v1.aes-sha2")}}}};
    const QJsonObject encryptedTimelineEvent{
        {QStringLiteral("event_id"), QStringLiteral("$olm-room-message")},
        {QStringLiteral("type"), QStringLiteral("m.room.encrypted")},
        {QStringLiteral("sender"), senderUser},
        {QStringLiteral("origin_server_ts"), 1700000000000LL},
        {QStringLiteral("content"), QJsonObject{
            {QStringLiteral("algorithm"), QStringLiteral("m.megolm.v1.aes-sha2")},
            {QStringLiteral("session_id"), megolmSessionId},
            {QStringLiteral("ciphertext"), QString::fromUtf8(megolmCiphertext)},
            {QStringLiteral("sender_key"), senderCurve}}}};
    const QJsonObject roomData{
        {QStringLiteral("state"), QJsonObject{{QStringLiteral("events"), QJsonArray{encryptionState}}}},
        {QStringLiteral("timeline"), QJsonObject{{QStringLiteral("events"),
            QJsonArray{encryptedTimelineEvent}}}}};
    const QByteArray deviceKeysJson = QJsonDocument(QJsonObject{
        {QStringLiteral("device_keys"), QJsonObject{{senderUser,
            QJsonObject{{senderDevice, deviceKeysForQuery}}}}}}).toJson(QJsonDocument::Compact);
    bool deviceKeysQueryReceived = false;
    bool deviceKeysResponseSent = false;
    int unexpectedRequestCount = 0;
    connectHttpRequestHandler(server, [deviceKeysJson, &deviceKeysQueryReceived,
        &deviceKeysResponseSent, &unexpectedRequestCount](QTcpSocket *socket) {
        const QByteArray request = socket->readAll();
        if (!request.startsWith("POST /_matrix/client/v3/keys/query")) {
            if (request.startsWith("GET ") || request.startsWith("POST "))
                ++unexpectedRequestCount;
            return;
        }
        deviceKeysQueryReceived = true;
        QByteArray response = QByteArrayLiteral(
            "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: ");
        response += QByteArray::number(deviceKeysJson.size());
        response += QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + deviceKeysJson;
        socket->write(response);
        deviceKeysResponseSent = true;
        socket->disconnectFromHost();
    });

    MatrixNetworkTestAccess::resetDatabaseDispatchStats(network);
    MatrixNetworkTestAccess::resetNamedDatabaseDispatchStats(network);
    const QJsonObject syncResponse{
        {QStringLiteral("next_batch"), QStringLiteral("$olm-key-next")},
        {QStringLiteral("to_device"), QJsonObject{{QStringLiteral("events"), toDeviceEvents}}},
        {QStringLiteral("rooms"), QJsonObject{{QStringLiteral("join"),
            QJsonObject{{roomId, roomData}}}}}};
    MatrixNetworkTestAccess::processSyncResponse(network,
        new SyntheticSyncReply(QJsonDocument(syncResponse).toJson(QJsonDocument::Compact), &network));
    const int decryptHandoffs = MatrixNetworkTestAccess::decryptDispatchCount(network);
    const int outboundHandoffs = MatrixNetworkTestAccess::pendingDatabaseHandoffCount(network);
    const int syncHandoffs = MatrixNetworkTestAccess::lastSyncDatabaseDispatchCount(network);
    MatrixNetworkTestAccess::suppressBackgroundSync(network);
    MatrixNetworkTestAccess::setInitialSyncComplete(network, true);
    bool deviceQueryCompleted = false;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&network, &MatrixNetwork::deviceKeysReceived, &loop,
        [&](const QString &userId, const QString &deviceId, const QJsonObject &) {
            if (userId == senderUser && deviceId == senderDevice) {
                deviceQueryCompleted = true;
                loop.quit();
            }
        });
    MatrixNetworkTestAccess::resetDatabaseDispatchStats(network);
    MatrixNetworkTestAccess::resetNamedDatabaseDispatchStats(network);
    timeout.start(3000);
    if (!deviceQueryCompleted)
        loop.exec();
    const int retryDeviceKeyReads = MatrixNetworkTestAccess::namedDatabaseDispatchCount(network,
        QStringLiteral("sync.to_device_retry_device_keys"));
    const int retryPersistenceDispatches = MatrixNetworkTestAccess::namedDatabaseDispatchCount(network,
        QStringLiteral("sync.to_device_retry_persist"));
    const int verificationMacTrustHandoffs =
        MatrixNetworkTestAccess::verificationMacTrustHandoffCount(network);
    QEventLoop settleLoop;
    QTimer::singleShot(50, &settleLoop, &QEventLoop::quit);
    settleLoop.exec();
    const QList<MatrixTextEvent> history = MatrixNetworkTestAccess::history(network, roomId);
    bool recovered = false;
    for (const MatrixTextEvent &event : history)
        recovered = recovered || (event.eventId == QStringLiteral("$olm-room-message") &&
            event.eventType == QStringLiteral("m.room.message") &&
            event.content == QStringLiteral("room key recovered"));
    QString savedRoomId;
    QString savedSenderKey;
    const bool megolmSessionSaved = MatrixNetworkTestAccess::loadMegolmSession(worker,
        megolmSessionId, savedRoomId, savedSenderKey);
    QString boundOlmSessionId;
    const bool olmSessionBound = MatrixNetworkTestAccess::loadOlmSession(worker,
        senderUser, senderDevice, boundOlmSessionId);
    const bool olmSessionStillKeyedByCurve = false;
    const bool senderDeviceKeysPersisted = false;
    const bool persistedCurveMatches = false;
    const bool persistedEdMatches = false;
    const bool olmBindingAttempted = false;
    const bool olmBindingSucceeded = false;
    const bool directBindAttempted = false;
    const bool directBindSucceeded = false;
    const QString inMemoryOlmSessionId = MatrixNetworkTestAccess::olmSessionId(
        network, senderUser, senderDevice);
    MatrixNetworkTestAccess::resetDatabaseDispatchStats(network);
    MatrixNetworkTestAccess::setInitialSyncComplete(network, true);
    const QJsonObject emptySyncResponse{{QStringLiteral("rooms"), QJsonObject()}};
    MatrixNetworkTestAccess::processSyncResponse(network,
        new SyntheticSyncReply(QJsonDocument(emptySyncResponse).toJson(QJsonDocument::Compact), &network));
    const int emptySyncHandoffs = MatrixNetworkTestAccess::eventDatabaseHandoffCount(network);
    if (emptySyncHandoffs != 0)
        std::cerr << "empty incremental sync SQLite handoffs=" << emptySyncHandoffs << '\n';
    if (!deviceQueryCompleted || !recovered)
        std::cerr << "Olm room-key recovery stages: query_received=" << deviceKeysQueryReceived
            << ", response_sent=" << deviceKeysResponseSent
            << ", device_keys_received=" << deviceQueryCompleted
            << ", pending_olm_keys=" << MatrixNetworkTestAccess::pendingOlmRoomKeyCount(network, senderUser)
            << ", olm_session_bound=" << olmSessionBound
            << ", olm_session_still_curve_keyed=" << olmSessionStillKeyedByCurve
            << ", bound_session_id_matches=" << (boundOlmSessionId == olmSessionId)
            << ", old_session_id_matches=unavailable"
            << ", in_memory_session_id_matches=" << (inMemoryOlmSessionId == olmSessionId)
            << ", sender_device_keys_persisted=" << senderDeviceKeysPersisted
            << ", persisted_curve_matches=" << persistedCurveMatches
            << ", persisted_ed_matches=" << persistedEdMatches
            << ", olm_binding_attempted=" << olmBindingAttempted
            << ", olm_binding_succeeded=" << olmBindingSucceeded
            << ", direct_bind_attempted=" << directBindAttempted
            << ", direct_bind_succeeded=" << directBindSucceeded
            << ", megolm_session_saved=" << megolmSessionSaved
            << ", saved_room_matches=" << (savedRoomId == roomId)
            << ", saved_sender_key_matches=" << (savedSenderKey == senderCurve)
            << ", history_events=" << history.size()
            << ", device_key_json_bytes=" << deviceKeysJson.size() << '\n';
    network.setDatabaseWorker(nullptr);
    QMetaObject::invokeMethod(worker, [worker]() { worker->close(); }, Qt::BlockingQueuedConnection);
    databaseThread.quit();
    databaseThread.wait();

    if (decryptHandoffs != 1 || outboundHandoffs != 4 || syncHandoffs != 4)
        std::cerr << "unexpected initial Olm sync handoffs: decrypt=" << decryptHandoffs
            << ", total=" << outboundHandoffs << ", sync=" << syncHandoffs << '\n';
    const int secretTrustHandoffs = MatrixNetworkTestAccess::secretTrustHandoffCount(network);
    if (retryDeviceKeyReads != 0 || retryPersistenceDispatches != 1 ||
        verificationMacTrustHandoffs != 0 || secretTrustHandoffs != 0)
        std::cerr << "unexpected Olm retry handoffs: device_key_reads=" << retryDeviceKeyReads
            << ", persistence=" << retryPersistenceDispatches
            << ", verification_trust=" << verificationMacTrustHandoffs
            << ", secret_trust=" << secretTrustHandoffs << '\n';
    return deviceQueryCompleted && recovered && emptySyncHandoffs == 0 &&
        retryDeviceKeyReads == 0 && retryPersistenceDispatches == 1 &&
        verificationMacTrustHandoffs == 0 && secretTrustHandoffs == 0 &&
        MatrixNetworkTestAccess::pendingOlmRoomKeyCount(network, senderUser) == 0 &&
        decryptHandoffs == 1 && outboundHandoffs == 4 && syncHandoffs == 4;
#endif
}

bool testRedactionMetadataSanitization();

bool testForcedOlmRecoveryAvoidsDatabaseRoundTrip()
{
    QTemporaryDir profile;
    if (!profile.isValid())
        return false;
    QThread thread;
    auto *worker = new MatrixDatabaseWorker;
    worker->moveToThread(&thread);
    QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    thread.start();
    bool opened = false;
    QMetaObject::invokeMethod(worker, [&]() {
        opened = worker->openForAccount(profile.path(), QStringLiteral("https://matrix.example"),
            QStringLiteral("@receiver:example.org"));
    }, Qt::BlockingQueuedConnection);
    if (!opened) {
        thread.quit();
        thread.wait();
        return false;
    }
    MatrixNetwork network;
    MatrixNetworkTestAccess::prepareE2eeSync(network, worker,
        QStringLiteral("@receiver:example.org"), QStringLiteral("RECEIVER"));
    MatrixNetworkTestAccess::setAccessToken(network, QStringLiteral("synthetic-token"));
    MatrixNetworkTestAccess::resetDatabaseDispatchStats(network);
    const bool queued = MatrixNetworkTestAccess::requestOlmSessionRecovery(network,
        QStringLiteral("@sender:example.org"), QStringLiteral("SENDER"));
    const bool passed = queued && MatrixNetworkTestAccess::pendingDatabaseHandoffCount(network) == 0 &&
        MatrixNetworkTestAccess::pendingForcedOlmEventCount(network) == 1 &&
        MatrixNetworkTestAccess::deviceKeyQueryCount(network) == 0;
    network.setDatabaseWorker(nullptr);
    QMetaObject::invokeMethod(worker, [worker]() { worker->close(); }, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
    return passed;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--olm-recovery-handoff-only")))
        return testForcedOlmRecoveryAvoidsDatabaseRoundTrip() ? 0 :
            fail("forced Olm session recovery should not synchronously read SQLite before key claim");
    if (app.arguments().contains(QStringLiteral("--to-device-decrypt-handoff-only")))
        return testOlmRoomKeyArrivingBeforeDeviceKeys() ? 0 :
            fail("Olm to-device decrypt must run in a named batch handoff");
    if (!testStoredRoomMapping())
        return 1;
    if (!testOlmRoomKeyArrivingBeforeDeviceKeys())
        return fail("an Olm room key received before its sender-device query was not retried");
    if (!testExistingDirectChatReuse())
        return fail("Send Message did not reuse the joined direct room for the exact contact");
    if (!testRoomNameFallsBackToFullState())
        return fail("Matrix room-name request did not fall back to full room state");
    if (!testRedactionMetadataSanitization())
        return fail("Redaction metadata sanitization test failed");
    QTemporaryDir profileDirectory;
    if (!profileDirectory.isValid())
        return fail("could not create temporary Matrix profile");
    if (!createLegacyRoomsDatabase(profileDirectory.path()))
        return fail("could not create legacy Matrix database fixture");

    QThread databaseThread;
    auto *worker = new MatrixDatabaseWorker;
    worker->moveToThread(&databaseThread);
    QObject::connect(&databaseThread, &QThread::finished, worker, &QObject::deleteLater);
    databaseThread.start();

    bool opened = false;
    QMetaObject::invokeMethod(worker, [&]() {
        opened = worker->openForAccount(profileDirectory.path(),
            QStringLiteral("https://matrix.example"), QStringLiteral("@test:example.org"));
    }, Qt::BlockingQueuedConnection);
    if (!opened) {
        databaseThread.quit();
        databaseThread.wait();
        return fail("could not open test Matrix database");
    }

    bool legacyEncrypted = false;
    bool legacyEncryptedKnown = false;
    const bool foundLegacyEncrypted = readStoredEncryption(worker,
        QStringLiteral("!legacy-encrypted:example.org"), legacyEncrypted, legacyEncryptedKnown);
    bool legacyClear = true;
    bool legacyClearKnown = true;
    const bool foundLegacyClear = readStoredEncryption(worker,
        QStringLiteral("!legacy-clear:example.org"), legacyClear, legacyClearKnown);

    MatrixNetwork network;
    if (!QMetaObject::invokeMethod(&network, "setDatabaseWorker", Qt::DirectConnection,
            Q_ARG(QObject *, static_cast<QObject *>(worker)))) {
        QMetaObject::invokeMethod(worker, [worker]() { worker->close(); }, Qt::BlockingQueuedConnection);
        databaseThread.quit();
        databaseThread.wait();
        return fail("could not attach test Matrix database worker");
    }
    MatrixNetworkTestAccess::restorePersistedRooms(network);

    const QString roomId = QStringLiteral("!timeline-encryption:example.org");
    const QString clearRoomId = QStringLiteral("!cleartext-room:example.org");
    const QJsonObject roomNameEvent{{QStringLiteral("type"), QStringLiteral("m.room.name")},
        {QStringLiteral("state_key"), QString()},
        {QStringLiteral("content"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Encrypted room")}}}};
    const QJsonObject encryptionEvent{{QStringLiteral("type"), QStringLiteral("m.room.encryption")},
        {QStringLiteral("event_id"), QStringLiteral("$encryption-state")},
        {QStringLiteral("state_key"), QString()},
        {QStringLiteral("sender"), QStringLiteral("@test:example.org")},
        {QStringLiteral("origin_server_ts"), 1700000000000LL},
        {QStringLiteral("content"), QJsonObject{{QStringLiteral("algorithm"),
            QStringLiteral("m.megolm.v1.aes-sha2")}}}};
    const QJsonObject powerLevelsContent{{QStringLiteral("users_default"), 0},
        {QStringLiteral("kick"), 50}, {QStringLiteral("ban"), 50}};
    const QJsonObject powerLevelsEvent{{QStringLiteral("type"), QStringLiteral("m.room.power_levels")},
        {QStringLiteral("state_key"), QString()}, {QStringLiteral("content"), powerLevelsContent}};
    const QJsonObject roomData{{QStringLiteral("state"), QJsonObject{{QStringLiteral("events"),
            QJsonArray{roomNameEvent, powerLevelsEvent}}}},
        {QStringLiteral("timeline"), QJsonObject{{QStringLiteral("prev_batch"), QStringLiteral("$prev")},
            {QStringLiteral("events"), QJsonArray{encryptionEvent}}}}};
    const QJsonObject clearRoomData{{QStringLiteral("state"), QJsonObject{{QStringLiteral("events"),
            QJsonArray{roomNameEvent}}}},
        {QStringLiteral("timeline"), QJsonObject{{QStringLiteral("prev_batch"), QStringLiteral("$prev-clear")},
            {QStringLiteral("events"), QJsonArray{}}}}};
    const QJsonObject response{{QStringLiteral("next_batch"), QStringLiteral("$next")},
        {QStringLiteral("rooms"), QJsonObject{{QStringLiteral("join"),
            QJsonObject{{roomId, roomData}, {clearRoomId, clearRoomData}}}}}};
    QString receivedPowerLevelsRoomId;
    QJsonObject receivedPowerLevels;
    QObject::connect(&network, &MatrixNetwork::roomPowerLevelsChanged,
        [&receivedPowerLevelsRoomId, &receivedPowerLevels](const QString &receivedRoomId,
            const QJsonObject &content) {
            receivedPowerLevelsRoomId = receivedRoomId;
            receivedPowerLevels = content;
        });
    auto *reply = new SyntheticSyncReply(QJsonDocument(response).toJson(QJsonDocument::Compact),
        &network);
    MatrixNetworkTestAccess::processSyncResponse(network, reply);
    MatrixNetworkTestAccess::suppressBackgroundSync(network);
    if (receivedPowerLevelsRoomId != roomId || receivedPowerLevels != powerLevelsContent)
        return fail("sync did not expose the current room power-level state");

    bool persistedEncrypted = false;
    bool persistedEncryptedKnown = false;
    const bool foundRoom = readStoredEncryption(worker, roomId, persistedEncrypted,
        persistedEncryptedKnown);
    bool persistedClearEncrypted = true;
    bool persistedClearKnown = false;
    const bool foundClearRoom = readStoredEncryption(worker, clearRoomId, persistedClearEncrypted,
        persistedClearKnown);
    MatrixNetwork restored;
    const bool restoredWorker = QMetaObject::invokeMethod(&restored, "setDatabaseWorker",
        Qt::DirectConnection, Q_ARG(QObject *, static_cast<QObject *>(worker)));
    if (restoredWorker)
        MatrixNetworkTestAccess::restorePersistedRooms(restored);
    const bool restoredEncrypted = MatrixNetworkTestAccess::roomIsEncrypted(restored, roomId);
    const bool restoredClearKnown = MatrixNetworkTestAccess::roomEncryptionStateKnown(restored, clearRoomId);
    const bool restoredClearEncrypted = MatrixNetworkTestAccess::roomIsEncrypted(restored, clearRoomId);
    const bool restoredLegacyEncryptedKnown = MatrixNetworkTestAccess::roomEncryptionStateKnown(
        restored, QStringLiteral("!legacy-encrypted:example.org"));
    const bool restoredLegacyClearKnown = MatrixNetworkTestAccess::roomEncryptionStateKnown(
        restored, QStringLiteral("!legacy-clear:example.org"));
    const QString unknownRoomId = QStringLiteral("!legacy-clear:example.org");
    const bool unknownRoomPresent = MatrixNetworkTestAccess::roomExists(network, unknownRoomId);
    const bool unknownRoomKnownBeforeSend = MatrixNetworkTestAccess::roomEncryptionStateKnown(network, unknownRoomId);
    const bool unknownSendRetried = testRoomEncryptionLookup(network, unknownRoomId, false);
    bool resolvedLegacyClearEncrypted = true;
    bool resolvedLegacyClearKnown = false;
    const bool foundResolvedLegacyClear = readStoredEncryption(worker, unknownRoomId,
        resolvedLegacyClearEncrypted, resolvedLegacyClearKnown);
    const QString endpointEncryptedRoomId = QStringLiteral("!state-endpoint-encrypted:example.org");
    MatrixNetworkTestAccess::addUnknownJoinedRoom(network, endpointEncryptedRoomId);
    const bool endpointEncryptedStateResolved = testRoomEncryptionLookup(network,
        endpointEncryptedRoomId, true);
    bool endpointEncryptedValue = false;
    bool endpointEncryptedKnown = false;
    const bool foundEndpointEncryptedState = readStoredEncryption(worker, endpointEncryptedRoomId,
        endpointEncryptedValue, endpointEncryptedKnown);
    const bool memberRedactionWorked = testRoomMemberRedaction(worker);
    const bool memberModerationWorked = testRoomMemberModeration();
    if (!unknownSendRetried)
        std::cerr << "unknown room cached=" << unknownRoomPresent << ", status known before send="
            << unknownRoomKnownBeforeSend << '\n';

    QMetaObject::invokeMethod(&network, "setDatabaseWorker", Qt::DirectConnection,
        Q_ARG(QObject *, static_cast<QObject *>(nullptr)));
    QMetaObject::invokeMethod(&restored, "setDatabaseWorker", Qt::DirectConnection,
        Q_ARG(QObject *, static_cast<QObject *>(nullptr)));
    QMetaObject::invokeMethod(worker, [worker]() { worker->close(); }, Qt::BlockingQueuedConnection);
    databaseThread.quit();
    databaseThread.wait();

    if (!MatrixNetworkTestAccess::roomIsEncrypted(network, roomId))
        return fail("sync timeline did not mark the live room encrypted");
    if (!MatrixNetworkTestAccess::roomEncryptionStateKnown(network, roomId))
        return fail("sync timeline did not mark the room encryption state as known");
    if (!foundRoom || !persistedEncrypted)
        return fail("timeline encryption state was not persisted");
    if (!foundLegacyEncrypted || !legacyEncrypted || !legacyEncryptedKnown || !foundLegacyClear ||
        legacyClear || legacyClearKnown || !restoredLegacyEncryptedKnown || restoredLegacyClearKnown)
        return fail("legacy room-state migration did not preserve known/unknown encryption safely");
    if (!persistedEncryptedKnown || !foundClearRoom || !persistedClearKnown || persistedClearEncrypted)
        return fail("known encrypted/unencrypted room state was not persisted");
    if (!restoredWorker || !restoredEncrypted)
        return fail("restored room did not retain timeline encryption state");
    if (!MatrixNetworkTestAccess::roomEncryptionStateKnown(restored, roomId))
        return fail("restored encrypted room did not retain known encryption state");
    if (!MatrixNetworkTestAccess::roomEncryptionStateKnown(network, clearRoomId) ||
        MatrixNetworkTestAccess::roomIsEncrypted(network, clearRoomId))
        return fail("full-state sync did not identify an unencrypted room");
    if (!restoredClearKnown || restoredClearEncrypted)
        return fail("restored unencrypted room did not retain its known clear state");
    if (!unknownSendRetried)
        return fail("message was not retried after the room was confirmed unencrypted");
    if (!unknownRoomPresent || unknownRoomKnownBeforeSend)
        return fail("state lookup test did not start from a cached room with unknown encryption state");
    if (!foundResolvedLegacyClear || !resolvedLegacyClearKnown || resolvedLegacyClearEncrypted)
        return fail("404 room-state lookup result was not persisted as known unencrypted");
    if (!endpointEncryptedStateResolved || !foundEndpointEncryptedState || !endpointEncryptedKnown ||
        !endpointEncryptedValue)
        return fail("200 room-state lookup result was not persisted as known encrypted");
    if (!memberRedactionWorked)
        return fail("cached Matrix messages were not redacted through sequential PUT requests");
    if (!memberModerationWorked)
        return fail("Matrix kick, ban, and power-level updates sent incorrect HTTP requests");
    if (!testRoomPowerLevelsLookup())
        return fail("lazy room power-level lookup did not coalesce or return current state");
    return 0;
}

bool testRedactionMetadataSanitization()
{
    // Create a synthetic sync reply containing an m.room.redaction event
    const QString roomId = QStringLiteral("!redaction-test:example.org");
    const QString eventIdToRedact = QStringLiteral("$event-to-redact:example.org");
    const QString redactingUserId = QStringLiteral("@redactor:example.org");

    MatrixNetwork network;
    MatrixNetworkTestAccess::addUnknownJoinedRoom(network, roomId);
    MatrixNetworkTestAccess::setRedactionIdentity(network, redactingUserId);

    // Seed a cached event with sensitive metadata fields
    MatrixNetworkTestAccess::seedCachedTextEvent(network, eventIdToRedact, roomId,
        QStringLiteral("@sender:example.org"), QStringLiteral("1700000000000"),
        QStringLiteral("This is the test message content"));

    // Create synthetic sync response with redaction event
    QJsonObject redactEvent{
        {QStringLiteral("type"), QStringLiteral("m.room.redaction")},
        {QStringLiteral("event_id"), QStringLiteral("$redaction-event:example.org")},
        {QStringLiteral("sender"), redactingUserId},
        {QStringLiteral("origin_server_ts"), 1700000000001LL},
        {QStringLiteral("content"), QJsonObject{
            {QStringLiteral("redacts"), eventIdToRedact}
        }}
    };

    const QJsonObject roomData{
        {QStringLiteral("timeline"), QJsonObject{{QStringLiteral("events"), QJsonArray{redactEvent}}}},
        {QStringLiteral("state"), QJsonObject{{QStringLiteral("events"), QJsonArray{}}}}
    };
    const QJsonObject response{
        {QStringLiteral("next_batch"), QStringLiteral("$next")},
        {QStringLiteral("rooms"), QJsonObject{{QStringLiteral("join"),
            QJsonObject{{roomId, roomData}}}}}
    };

    SyntheticSyncReply *reply = new SyntheticSyncReply(
        QJsonDocument(response).toJson(QJsonDocument::Compact), &network);
    MatrixNetworkTestAccess::processSyncResponse(network, reply);
    MatrixNetworkTestAccess::suppressBackgroundSync(network);

    // Locate the redacted event in FMessageHistory
    const QList<MatrixTextEvent> history = MatrixNetworkTestAccess::cachedTextEvents(network, roomId);
    const MatrixTextEvent *redactedEvent = nullptr;
    for (const MatrixTextEvent &event : history) {
        if (event.eventId == eventIdToRedact) {
            redactedEvent = &event;
            break;
        }
    }

    // Verify the assertions about the redacted event
    if (!redactedEvent)
        return false;

    for (const QString &key : MatrixNetworkTestAccess::redactionMetadataKeys())
        if (redactedEvent->metadata.contains(key))
            return false;
    return redactedEvent->content == QStringLiteral("message deleted") &&
        redactedEvent->messageType == QStringLiteral("m.text") &&
        redactedEvent->attachments.isEmpty() &&
        redactedEvent->metadata.value(QStringLiteral("msgtype")) == QStringLiteral("m.text") &&
        redactedEvent->metadata.value(QStringLiteral("redacted")).toBool() &&
        redactedEvent->metadata.value(QStringLiteral("sentinel_field")) == QStringLiteral("preserve");
}
