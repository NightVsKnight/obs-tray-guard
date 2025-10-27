#pragma once
#include <QObject>
#include <QWebSocket>
#include <QTimer>
#include <QJsonObject>

struct ObsSettings {
    QString host = "127.0.0.1";
    quint16 port = 4455;
    QString password;
    QString sourceName;
    QString filterName;
    bool autoconnect = false;
};

class ObsClient : public QObject {
    Q_OBJECT
public:
    explicit ObsClient(QObject* parent = nullptr);
    void connectObs(const ObsSettings& s);
    void disconnectObs();
    void toggleFilter(); // SetSourceFilterEnabled inverse

signals:
    void connected();
    void disconnected(const QString& reason);
    void filterEnabledChanged(bool enabled); // true=redaction ON
    void log(const QString& line);

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError);
    void onTextMessageReceived(const QString& msg);

private:
    void sendJson(const QJsonObject& obj);
    void startAuth(const QJsonObject& hello);
    QString computeAuth(const QString& challenge, const QString& salt) const;
    void identify();
    void requestInitialFilterState();
    void setFilterEnabled(bool enabled);
    bool parseAndMaybeEmitFilterEvent(const QJsonObject& obj);

private:
    QWebSocket ws_;
    ObsSettings cfg_;
    bool identified_ = false;
    quint64 reqCounter_ = 1;
};
