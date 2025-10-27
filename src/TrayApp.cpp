#include "TrayApp.h"
#include <QApplication>
#include <QPainter>
#include <QDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QColor>

TrayApp::TrayApp(QObject* parent)
    : QObject(parent)
    , settings_("ExampleCo", "OBS_Tray_Guard")
{
    // Load config
    cfg_.host = settings_.value("host", "127.0.0.1").toString();
    cfg_.port = settings_.value("port", 4455).toUInt();
    cfg_.password = settings_.value("password", "").toString();
    cfg_.sourceName = settings_.value("source", "").toString();
    cfg_.filterName = settings_.value("filter", "").toString();
    cfg_.autoconnect = settings_.value("autoconnect", false).toBool();

    gray_ = makeDot(QColor("#808080"));
    red_  = makeDot(QColor("#E53935"));
    redH_ = makeDot(QColor("#E53935"), true);
    yel_  = makeDot(QColor("#FDD835"));
    yelH_ = makeDot(QColor("#FDD835"), true);

    tray_.setIcon(gray_);
    tray_.setToolTip("OBS Tray Guard");
    tray_.setVisible(true);

    actConnect_ = menu_.addAction("Connect", this, &TrayApp::onConnect);
    actDisconnect_ = menu_.addAction("Disconnect", this, &TrayApp::onDisconnect);
    menu_.addSeparator();
    actToggle_ = menu_.addAction("Toggle Filter", this, &TrayApp::onToggleFilter);
    menu_.addSeparator();
    actPrefs_ = menu_.addAction("Preferences…", this, &TrayApp::onPreferences);
    menu_.addSeparator();
    actQuit_ = menu_.addAction("Quit", this, &TrayApp::onQuit);
    tray_.setContextMenu(&menu_);

    connect(&blinkTimer_, &QTimer::timeout, this, &TrayApp::onBlink);
    blinkTimer_.setInterval(500);

    // Wire OBS client
    connect(&obs_, &ObsClient::connected, this, &TrayApp::onConnected);
    connect(&obs_, &ObsClient::disconnected, this, &TrayApp::onDisconnected);
    connect(&obs_, &ObsClient::filterEnabledChanged, this, &TrayApp::onFilterState);
}

void TrayApp::start() {
    applyDisconnected();
    if (cfg_.autoconnect && !cfg_.sourceName.isEmpty() && !cfg_.filterName.isEmpty())
        obs_.connectObs(cfg_);
}

QIcon TrayApp::makeDot(const QColor& color, bool hollow, int size) const {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int m = 2;
    QRect r(m, m, size-2*m, size-2*m);
    if (hollow) {
        QPen pen(color, 2);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(r);
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(r);
    }
    return QIcon(pm);
}

void TrayApp::onConnect() {
    if (cfg_.sourceName.isEmpty() || cfg_.filterName.isEmpty()) {
        onPreferences();
        if (cfg_.sourceName.isEmpty() || cfg_.filterName.isEmpty()) return;
    }
    obs_.connectObs(cfg_);
}

void TrayApp::onDisconnect() {
    obs_.disconnectObs();
}

void TrayApp::onToggleFilter() {
    obs_.toggleFilter();
}

void TrayApp::onPreferences() {
    QDialog dlg;
    dlg.setWindowTitle("OBS Tray Guard – Preferences");
    auto* host = new QLineEdit(cfg_.host);
    auto* port = new QLineEdit(QString::number(cfg_.port));
    auto* pass = new QLineEdit(cfg_.password); pass->setEchoMode(QLineEdit::Password);
    auto* source = new QLineEdit(cfg_.sourceName);
    auto* filter = new QLineEdit(cfg_.filterName);
    auto* autocon = new QCheckBox("Auto-connect on launch"); autocon->setChecked(cfg_.autoconnect);

    QFormLayout form;
    form.addRow("Host", host);
    form.addRow("Port", port);
    form.addRow("Password", pass);
    form.addRow("Source Name", source);
    form.addRow("Filter Name", filter);
    form.addRow("", autocon);

    QDialogButtonBox btns(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(&btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(&btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    QVBoxLayout root;
    root.addLayout(&form);
    root.addWidget(&btns);
    dlg.setLayout(&root);

    if (dlg.exec() == QDialog::Accepted) {
        bool ok = false;
        auto p = port->text().toUInt(&ok);
        if (!ok) p = 4455;
        cfg_.host = host->text().trimmed();
        cfg_.port = static_cast<quint16>(p);
        cfg_.password = pass->text();
        cfg_.sourceName = source->text().trimmed();
        cfg_.filterName = filter->text().trimmed();
        cfg_.autoconnect = autocon->isChecked();

        settings_.setValue("host", cfg_.host);
        settings_.setValue("port", cfg_.port);
        settings_.setValue("password", cfg_.password);
        settings_.setValue("source", cfg_.sourceName);
        settings_.setValue("filter", cfg_.filterName);
        settings_.setValue("autoconnect", cfg_.autoconnect);
    }
}

void TrayApp::onQuit() {
    QApplication::quit();
}

void TrayApp::onConnected() {
    connected_ = true;
    tray_.setToolTip("OBS Tray Guard – Connected");
    // wait for initial filter state; keep gray for a moment
}

void TrayApp::onDisconnected(const QString& reason) {
    Q_UNUSED(reason);
    connected_ = false;
    filterEnabled_.reset();
    applyDisconnected();
}

void TrayApp::onFilterState(bool enabled) {
    filterEnabled_ = enabled;
    applyBlinkState();
}

void TrayApp::applyDisconnected() {
    blinkTimer_.stop();
    tray_.setIcon(gray_);
}

void TrayApp::applyBlinkState() {
    blinkOn_ = false;
    blinkTimer_.start();
    onBlink(); // update immediately
}

void TrayApp::onBlink() {
    if (!connected_ || !filterEnabled_.has_value()) {
        tray_.setIcon(gray_);
        return;
    }
    blinkOn_ = !blinkOn_;
    const bool enabled = filterEnabled_.value();
    if (enabled) {
        // Redaction ON -> blink yellow
        tray_.setIcon(blinkOn_ ? yel_ : yelH_);
        tray_.setToolTip("Redaction ON (filter enabled)");
    } else {
        // Redaction OFF -> blink red
        tray_.setIcon(blinkOn_ ? red_ : redH_);
        tray_.setToolTip("WARNING: Redaction OFF (filter disabled)");
    }
}
