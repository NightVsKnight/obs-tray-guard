#pragma once
#include <QObject>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QMenu>
#include <QSettings>
#include "ObsClient.h"

class TrayApp : public QObject {
    Q_OBJECT
public:
    explicit TrayApp(QObject* parent = nullptr);
    void start();

private slots:
    void onConnect();
    void onDisconnect();
    void onToggleFilter();
    void onPreferences();
    void onQuit();

    void onConnected();
    void onDisconnected(const QString& reason);
    void onFilterState(bool enabled);
    void onBlink();

private:
    QIcon makeDot(const QColor& color, bool hollow=false, int size=16) const;
    void applyDisconnected();
    void applyBlinkState();

private:
    QSystemTrayIcon tray_;
    QMenu menu_;
    QAction* actConnect_{};
    QAction* actDisconnect_{};
    QAction* actToggle_{};
    QAction* actPrefs_{};
    QAction* actQuit_{};

    QTimer blinkTimer_;
    bool blinkOn_ = false;
    bool connected_ = false;
    std::optional<bool> filterEnabled_; // unknown until set

    QIcon gray_, red_, redH_, yel_, yelH_;

    QSettings settings_; // org/app defaults
    ObsSettings cfg_;
    ObsClient obs_;
};