#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QVariantList>

class NetworkBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString address READ address NOTIFY linkChanged)
    Q_PROPERTY(QString connectedSsid READ connectedSsid NOTIFY linkChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(bool wifiOff READ wifiOff NOTIFY radioChanged)
    Q_PROPERTY(bool adapterPresent READ adapterPresent NOTIFY radioChanged)
    Q_PROPERTY(bool hardBlocked READ hardBlocked NOTIFY radioChanged)
    Q_PROPERTY(QString interfaceName READ interfaceName NOTIFY radioChanged)

public:
    explicit NetworkBackend(QObject *parent = nullptr);
    QVariantList networks() const { return m_networks; }
    QString status() const { return m_status; }
    QString address() const { return m_address; }
    QString connectedSsid() const { return m_connectedSsid; }
    bool busy() const { return m_task != Idle; }
    bool wifiOff() const { return m_wifiOff; }
    bool adapterPresent() const { return m_adapterPresent; }
    bool hardBlocked() const { return m_hardBlocked; }
    QString interfaceName() const { return m_interface; }

    Q_INVOKABLE void scan();
    Q_INVOKABLE void enableWifi();
    Q_INVOKABLE void disableWifi();
    Q_INVOKABLE void renewIp();
    Q_INVOKABLE void connectNetwork(const QString &bssid, const QString &password);
    Q_INVOKABLE void disconnectNetwork();
    Q_INVOKABLE void forgetNetwork(const QString &ssid);

signals:
    void networksChanged();
    void statusChanged();
    void linkChanged();
    void radioChanged();

private:
    enum Task { Idle, UnblockingRadio, BlockingRadio, StartingInterface, StartingSupplicant, Scanning, Joining, Addressing };
    struct AccessPoint {
        QString bssid;
        QByteArray ssid;
        int signal;
        bool secured;
        bool supported;
        QString security;
    };

    bool prepareSupplicant();
    QByteArray controlPath() const;
    bool starting() const {
        return m_task == UnblockingRadio || m_task == BlockingRadio
            || m_task == StartingInterface || m_task == StartingSupplicant;
    }
    void refreshRadio();
    void maybeScanAutomatically();
    void startSetup(Task task, const QString &status, const QString &program, const QStringList &arguments);
    void setupFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void setupFailed(const QString &detail);
    QByteArray request(const QByteArray &command) const;
    void refresh();
    void beginScan();
    void finishScan();
    void updateLink(const QString &ssid, const QString &address);
    void setTask(Task task, const QString &status);
    bool startDhcp();
    void stopDhcp();
    void loadSavedNetworks();
    void saveSavedNetworks() const;

    QList<AccessPoint> m_accessPoints;
    QVariantList m_networks;
    QHash<QByteArray, QByteArray> m_savedPsks;
    QByteArray m_pendingSsid;
    QByteArray m_pendingPsk;
    QString m_status;
    QString m_address;
    QString m_connectedSsid;
    QByteArray m_networkId;
    QTimer m_timer;
    QTimer m_setupDeadline;
    QProcess m_setupProcess;
    QElapsedTimer m_elapsed;
    QElapsedTimer m_autoScanCooldown;
    QElapsedTimer m_reassociationGrace;
    Task m_task = Idle;
    QString m_interface;
    bool m_wifiOff = false;
    bool m_adapterPresent = false;
    bool m_hardBlocked = false;
    bool m_autoStarted = false;
    bool m_userDisabled = false;
    bool m_rfkillRetried = false;
    bool m_autoReconnectSuspended = false;
    int m_autoUnblockCount = 0;
    int m_dhcpRetries = 0;
    int m_missedStatusCount = 0;
    int m_retiringDhcpPid = 0;
};
