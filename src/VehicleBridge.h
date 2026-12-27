#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>

class VehicleBridge : public QObject
{
    Q_OBJECT

public:
    explicit VehicleBridge(QObject *parent = nullptr);
    ~VehicleBridge() override;

    QJsonObject snapshot() const { return m_snapshot; }
    bool isConnected() const { return m_busReady; }

    Q_INVOKABLE void pollNow();

private:
    bool ensureDbus();
    int getInt16Prop(const char *path, const char *iface, qint16 propId, bool *ok);

    struct DbusApi;
    DbusApi *m_api = nullptr;
    void *m_lib = nullptr;
    void *m_conn = nullptr;
    bool m_busReady = false;
    int m_ticks = 0;

    QJsonObject m_snapshot;
    QTimer m_timer;
};
