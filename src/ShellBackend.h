#pragma once

#include <QElapsedTimer>
#include <QLocalServer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTimer>
#include <QVariantList>

class QIODevice;
class VehicleBridge;

class ShellBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString activePage READ activePage NOTIFY activePageChanged)
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    Q_PROPERTY(int repaintTick READ repaintTick NOTIFY repaintTickChanged)
    Q_PROPERTY(QString clockText READ clockText NOTIFY clockChanged)
    Q_PROPERTY(QString memText READ memText NOTIFY memChanged)
    Q_PROPERTY(int topInset READ topInset NOTIFY topInsetChanged)
    Q_PROPERTY(bool notifVisible READ notifVisible NOTIFY notifChanged)
    Q_PROPERTY(QString notifTitle READ notifTitle NOTIFY notifChanged)
    Q_PROPERTY(QString notifBody READ notifBody NOTIFY notifChanged)
    Q_PROPERTY(QString notifType READ notifType NOTIFY notifChanged)
    Q_PROPERTY(bool dialogVisible READ dialogVisible NOTIFY dialogChanged)
    Q_PROPERTY(QString dialogTitle READ dialogTitle NOTIFY dialogChanged)
    Q_PROPERTY(QString dialogBody READ dialogBody NOTIFY dialogChanged)
    Q_PROPERTY(QString dialogConfirmText READ dialogConfirmText NOTIFY dialogChanged)
    Q_PROPERTY(QString dialogCancelText READ dialogCancelText NOTIFY dialogChanged)
    Q_PROPERTY(bool usbNetPresent READ usbNetPresent NOTIFY usbNetChanged)
    Q_PROPERTY(QString usbNetIface READ usbNetIface NOTIFY usbNetChanged)
    Q_PROPERTY(QString usbNetIp READ usbNetIp NOTIFY usbNetChanged)
    Q_PROPERTY(QString btNetIp READ btNetIp NOTIFY usbNetChanged)
    Q_PROPERTY(QString otaStatus READ otaStatus NOTIFY otaChanged)
    Q_PROPERTY(bool otaBusy READ otaBusy NOTIFY otaChanged)
    Q_PROPERTY(QVariantList otaUpdates READ otaUpdates NOTIFY otaChanged)

public:
    explicit ShellBackend(QObject *parent = nullptr);
    ~ShellBackend() override;

    QString activePage() const { return m_activePage; }
    QVariantList apps() const { return m_apps; }
    int repaintTick() const { return m_repaintTick; }
    QString clockText() const { return m_clockText; }
    QString memText() const { return m_memText; }
    int topInset() const { return m_topInset; }
    bool notifVisible() const { return m_notifVisible; }
    QString notifTitle() const { return m_notifTitle; }
    QString notifBody() const { return m_notifBody; }
    QString notifType() const { return m_notifType; }
    bool dialogVisible() const { return m_dialogVisible; }
    QString dialogTitle() const { return m_dialogTitle; }
    QString dialogBody() const { return m_dialogBody; }
    QString dialogConfirmText() const { return m_dialogConfirmText; }
    QString dialogCancelText() const { return m_dialogCancelText; }
    bool usbNetPresent() const { return m_usbNetPresent; }
    QString usbNetIface() const { return m_usbNetIface; }
    QString usbNetIp() const { return m_usbNetIp; }
    QString btNetIp() const { return m_btNetIp; }
    QString otaStatus() const { return m_otaStatus; }
    bool otaBusy() const { return m_otaBusy; }
    QVariantList otaUpdates() const { return m_otaUpdates; }

    void notifySurfaceShown();

    Q_INVOKABLE void refreshApps();
    Q_INVOKABLE void openPage(const QString &pageId);
    Q_INVOKABLE void pushNotification(const QString &title, const QString &body,
                                        const QString &type = QStringLiteral("info"));
    Q_INVOKABLE void dismissNotification();
    Q_INVOKABLE void showDialog(const QString &title, const QString &body,
                                  const QString &confirmText = QStringLiteral("Aceptar"),
                                  const QString &cancelText = QStringLiteral("Cancelar"));
    Q_INVOKABLE void dismissDialog(bool confirmed);
    Q_INVOKABLE void toggleFullscreenBar();
    Q_INVOKABLE void launchExternalApp(const QString &appId);
    Q_INVOKABLE void reconnectUsbNet();
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void installUpdate(const QString &appId);

signals:
    void activePageChanged();
    void appsChanged();
    void repaintTickChanged();
    void clockChanged();
    void memChanged();
    void topInsetChanged();
    void notifChanged();
    void dialogChanged();
    void usbNetChanged();
    void otaChanged();
    void hideRequested();

private:
    void updateClock();
    void updateMemory();
    void pollUsbNet();
    void ensureIosTetherReady(bool triggerPair);
    void maybeSyncClock();
    void startIpcServer();
    void handleIpcLine(const QByteArray &line, QIODevice *replyDev);

    QString m_activePage = QStringLiteral("home");
    QVariantList m_apps;
    int m_repaintTick = 0;
    QString m_clockText = QStringLiteral("00:00");
    QString m_memText = QStringLiteral("-- MB");
    int m_topInset = 0;

    bool m_notifVisible = false;
    QString m_notifTitle;
    QString m_notifBody;
    QString m_notifType = QStringLiteral("info");

    bool m_dialogVisible = false;
    QString m_dialogTitle;
    QString m_dialogBody;
    QString m_dialogConfirmText = QStringLiteral("Aceptar");
    QString m_dialogCancelText = QStringLiteral("Cancelar");

    bool m_usbNetPresent = false;
    QString m_usbNetIface;
    QString m_usbNetIp;
    QString m_btNetIp;
    QElapsedTimer m_usbDhcpCooldown;
    QElapsedTimer m_iosPairCooldown;
    QNetworkAccessManager m_timeNet;
    QElapsedTimer m_timeSyncCooldown;
    bool m_timeSyncInFlight = false;

    QString m_otaStatus = QStringLiteral("Listo para buscar");
    bool m_otaBusy = false;
    QVariantList m_otaUpdates;
    int m_otaPendingChecks = 0;
    int m_otaSucceededChecks = 0;

    QLocalServer m_ipcServer;
    QTcpServer m_tcpIpcServer;
    VehicleBridge *m_vehicle = nullptr;
    QTimer m_clockTimer;
    QTimer m_memTimer;
    QTimer m_notifTimer;
};
