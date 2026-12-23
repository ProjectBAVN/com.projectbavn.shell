#pragma once

#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTimer>

class StatusBarBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString clockText READ clockText NOTIFY clockChanged)
    Q_PROPERTY(QString netLabel READ netLabel NOTIFY netChanged)
    Q_PROPERTY(bool netConnected READ netConnected NOTIFY netChanged)
    Q_PROPERTY(bool barVisible READ barVisible NOTIFY barVisibleChanged)
    Q_PROPERTY(bool toastVisible READ toastVisible NOTIFY toastChanged)
    Q_PROPERTY(QString toastTitle READ toastTitle NOTIFY toastChanged)
    Q_PROPERTY(QString toastBody READ toastBody NOTIFY toastChanged)
    Q_PROPERTY(QString toastType READ toastType NOTIFY toastChanged)

public:
    explicit StatusBarBackend(QObject *parent = nullptr);
    ~StatusBarBackend() override;

    QString clockText() const { return m_clockText; }
    QString netLabel() const { return m_netLabel; }
    bool netConnected() const { return m_netConnected; }
    bool barVisible() const { return m_barVisible; }
    bool toastVisible() const { return m_toastVisible; }
    QString toastTitle() const { return m_toastTitle; }
    QString toastBody() const { return m_toastBody; }
    QString toastType() const { return m_toastType; }

signals:
    void clockChanged();
    void netChanged();
    void barVisibleChanged();
    void toastChanged();
    void visibilityRequested(bool visible);

private:
    void updateClock();
    void pollNet();
    void startIpc();
    void handleLine(const QByteArray &line);

    QString m_clockText = QStringLiteral("00:00");
    QString m_netLabel = QStringLiteral("Sin red");
    bool m_netConnected = false;
    bool m_barVisible = true;
    bool m_toastVisible = false;
    QString m_toastTitle;
    QString m_toastBody;
    QString m_toastType = QStringLiteral("info");

    QTcpServer m_ipc;
    QTimer m_clockTimer;
    QTimer m_netTimer;
    QTimer m_toastTimer;
};
