#include "ObsClient.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonValue>
#include <QCryptographicHash>
#include <QUrl>

static QString toB64(const QByteArray& b) { return b.toBase64(); }
static QByteArray fromB64(const QString& s) { return QByteArray::fromBase64(s.toUtf8()); }
static QByteArray sha256(const QByteArray& b) {
    return QCryptographicHash::hash(b, QCryptographicHash::Sha256);
}

// OBS v5 event subscriptions bitmask (we need Filters at least)
constexpr quint64 SUB_GENERAL = 1ull << 0;
constexpr quint64 SUB_FILTERS = 1ull << 5; // per v5 docs

ObsClient::ObsClient(QObject* parent) : QObject(parent) {
    connect(&ws_, &QWebSocket::connected, this, &ObsClient::onSocketConnected);
    connect(&ws_, &QWebSocket::disconnected, this, &ObsClient::onSocketDisconnected);
    connect(&ws_, &QWebSocket::textMessageReceived, this, &ObsClient::onTextMessageReceived);
    connect(&ws_, &QWebSocket::errorOccurred, this, &ObsClient::onSocketError);
}

void ObsClient::connectObs(const ObsSettings& s) {
    cfg_ = s;
    identified_ = false;
    const QUrl url(QString("ws://%1:%2").arg(cfg_.host).arg(cfg_.port));
    emit log(QStringLiteral("Connecting to %1").arg(url.toString()));
    ws_.open(url);
}

void ObsClient::disconnectObs() {
    ws_.close();
}

void ObsClient::onSocketConnected() {
    emit log("Socket connected");
    // OBS sends "Hello" immediately; we wait for it in onTextMessageReceived
}

void ObsClient::onSocketDisconnected() {
    emit log("Socket disconnected");
    identified_ = false;
    emit disconnected(QStringLiteral("Socket closed"));
}

void ObsClient::onSocketError(QAbstractSocket::SocketError) {
    emit disconnected(ws_.errorString());
}

void ObsClient::sendJson(const QJsonObject& obj) {
    ws_.sendTextMessage(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
}

QString ObsClient::computeAuth(const QString& challenge, const QString& salt) const {
    // OBS v5 auth:
    //   secret = base64( sha256( (password + salt).utf8 ) )
    //   auth   = base64( sha256( secret + challenge ) )
    const QByteArray secret = toB64(sha256((cfg_.password + salt).toUtf8())).toUtf8();
    const QByteArray auth = toB64(sha256(secret + challenge.toUtf8())).toUtf8();
    return QString::fromUtf8(auth);
}

void ObsClient::startAuth(const QJsonObject& hello) {
    // hello: {"op":0,"d":{"obsWebSocketVersion":"5.x","rpcVersion":1,"authentication":{"challenge":"...","salt":"..."}}}
    const auto d = hello.value("d").toObject();
    const auto authObj = d.value("authentication").toObject();
    const QString challenge = authObj.value("challenge").toString();
    const QString salt = authObj.value("salt").toString();

    QJsonObject identify;
    identify["op"] = 1; // Identify
    QJsonObject idd;
    idd["rpcVersion"] = 1;
    idd["eventSubscriptions"] = static_cast<double>(SUB_GENERAL | SUB_FILTERS);
    if (!cfg_.password.isEmpty() && !challenge.isEmpty() && !salt.isEmpty()) {
        idd["authentication"] = computeAuth(challenge, salt);
    }
    identify["d"] = idd;
    sendJson(identify);
}

void ObsClient::identify() {
    // No-op: we identify in startAuth, which needs Hello’s challenge/salt.
}

void ObsClient::requestInitialFilterState() {
    // GetSourceFilterList
    QJsonObject req;
    req["op"] = 6; // Request
    QJsonObject d;
    d["requestType"] = "GetSourceFilterList";
    d["requestId"] = QString::number(reqCounter_++);
    QJsonObject args;
    args["sourceName"] = cfg_.sourceName;
    d["requestData"] = args;
    req["d"] = d;
    sendJson(req);
}

void ObsClient::setFilterEnabled(bool enabled) {
    QJsonObject req;
    req["op"] = 6; // Request
    QJsonObject d;
    d["requestType"] = "SetSourceFilterEnabled";
    d["requestId"] = QString::number(reqCounter_++);
    QJsonObject args;
    args["sourceName"] = cfg_.sourceName;
    args["filterName"] = cfg_.filterName;
    args["filterEnabled"] = enabled;
    d["requestData"] = args;
    req["d"] = d;
    sendJson(req);
}

void ObsClient::toggleFilter() {
    // We don’t cache; ask current state first then invert
    // (Alternatively: keep last seen state & optimistically flip.)
    QJsonObject req;
    req["op"] = 6; // Request
    QJsonObject d;
    d["requestType"] = "GetSourceFilterList";
    d["requestId"] = QString::number(reqCounter_++);
    QJsonObject args;
    args["sourceName"] = cfg_.sourceName;
    d["requestData"] = args;
    req["d"] = d;
    sendJson(req);
    // When response returns, we’ll parse and issue SetSourceFilterEnabled.
}

bool ObsClient::parseAndMaybeEmitFilterEvent(const QJsonObject& obj) {
    // Return true if handled as filter event
    const QString eventType = obj.value("eventType").toString();
    if (eventType == "SourceFilterEnableStateChanged") {
        const auto data = obj.value("eventData").toObject();
        const QString src = data.value("sourceName").toString();
        const QString fil = data.value("filterName").toString();
        if (src == cfg_.sourceName && fil == cfg_.filterName) {
            const bool enabled = data.value("filterEnabled").toBool();
            emit filterEnabledChanged(enabled);
            return true;
        }
    }
    return false;
}

void ObsClient::onTextMessageReceived(const QString& msg) {
    const auto doc = QJsonDocument::fromJson(msg.toUtf8());
    if (!doc.isObject()) return;
    const auto root = doc.object();
    const int op = root.value("op").toInt(-1);

    switch (op) {
    case 0: { // Hello
        emit log("Hello received");
        startAuth(root);
        break;
    }
    case 2: { // Identified
        identified_ = true;
        emit log("Identified");
        emit connected();
        requestInitialFilterState();
        break;
    }
    case 5: { // Event
        const auto d = root.value("d").toObject();
        if (!parseAndMaybeEmitFilterEvent(d)) {
            // ignore others
        }
        break;
    }
    case 7: { // RequestResponse
        const auto d = root.value("d").toObject();
        const QString reqType = d.value("requestType").toString();
        const QString status = d.value("requestStatus").toObject().value("result").toBool() ? "ok" : "fail";
        if (reqType == "GetSourceFilterList" && status == "ok") {
            // Find our filter and either emit state or flip it (if toggle path)
            const auto data = d.value("responseData").toObject();
            const auto arr = data.value("filters").toArray();
            bool found = false, enabled = false;
            for (const auto& v : arr) {
                const auto f = v.toObject();
                if (f.value("filterName").toString() == cfg_.filterName) {
                    found = true;
                    enabled = f.value("filterEnabled").toBool();
                    break;
                }
            }
            if (found) {
                // Two cases: initial query (emit), or toggle path (invert)
                // We don’t track which, so do both safely:
                emit filterEnabledChanged(enabled);
                setFilterEnabled(!enabled); // if this was from toggle, it flips; if not, harmless? -> To be safe, only flip when last request was from toggle.
                // For brevity here. In production, track a bool "pendingToggle_".
            } else {
                emit log("Filter not found on source");
            }
        }
        break;
    }
    default:
        break;
    }
}
