#include "StatusBarBackend.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QTcpSocket>

namespace {
constexpr quint16 kStatusBarPort = 47101;
const QString kPidPath = QStringLiteral("/tmp/projectbavn-statusbar.pid");
} // namespace

StatusBarBackend::StatusBarBackend(QObject *parent)
    : QObject(parent)
{
    QFile pidFile(kPidPath);
    if (pidFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        pidFile.write(QByteArray::number(QCoreApplication::applicationPid()));
        pidFile.close();
    }

    updateClock();
    pollNet();
    startIpc();

    m_clockTimer.setInterval(5000);
    connect(&m_clockTimer, &QTimer::timeout, this, &StatusBarBackend::updateClock);
    m_clockTimer.start();

    m_netTimer.setInterval(4000);
    connect(&m_netTimer, &QTimer::timeout, this, &StatusBarBackend::pollNet);
    m_netTimer.start();

    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(4000);
    connect(&m_toastTimer, &QTimer::timeout, this, [this]() {
        if (!m_toastVisible)
            return;
        m_toastVisible = false;
        emit toastChanged();
    });
}

StatusBarBackend::~StatusBarBackend()
{
    m_ipc.close();
    QFile::remove(kPidPath);
}

void StatusBarBackend::updateClock()
{
    const QString next = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm"));
    if (next != m_clockText) {
        m_clockText = next;
        emit clockChanged();
    }
}

void StatusBarBackend::pollNet()
{
    QString label = QStringLiteral("Sin red");
    bool connected = false;
    int bestRank = 99;

    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
        const QString name = iface.name();
        if (name == QLatin1String("lo") || name == QLatin1String("sit0") || name == QLatin1String("ncm0"))
            continue;
        bool hasIp = false;
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback()) {
                hasIp = true;
                break;
            }
        }
        if (!hasIp)
            continue;
        int rank = 3;
        QString cand = name;
        if (name.startsWith(QLatin1String("usb")) || name.startsWith(QLatin1String("rndis")) || name.startsWith(QLatin1String("eth"))) {
            rank = 0;
            cand = QStringLiteral("USB");
        } else if (name.startsWith(QLatin1String("bnep"))) {
            rank = 1;
            cand = QStringLiteral("BT");
        } else if (name.startsWith(QLatin1String("wlan"))) {
            rank = 2;
            cand = QStringLiteral("Wi-Fi");
        }
        if (rank < bestRank) {
            bestRank = rank;
            label = cand;
            connected = true;
        }
    }

    if (label != m_netLabel || connected != m_netConnected) {
        m_netLabel = label;
        m_netConnected = connected;
        emit netChanged();
    }
}

void StatusBarBackend::startIpc()
{
    if (!m_ipc.listen(QHostAddress::LocalHost, kStatusBarPort))
        return;
    connect(&m_ipc, &QTcpServer::newConnection, this, [this]() {
        while (QTcpSocket *sock = m_ipc.nextPendingConnection()) {
            connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
                while (sock->canReadLine())
                    handleLine(sock->readLine().trimmed());
            });
            connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        }
    });
}

void StatusBarBackend::handleLine(const QByteArray &line)
{
    if (line.isEmpty())
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(line);
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    const QString cmd = obj.value(QStringLiteral("cmd")).toString().trimmed().toLower();
    if (cmd == QLatin1String("toast")) {
        m_toastTitle = obj.value(QStringLiteral("title")).toString(QStringLiteral("Aviso"));
        m_toastBody = obj.value(QStringLiteral("body")).toString();
        m_toastType = obj.value(QStringLiteral("type")).toString(QStringLiteral("info"));
        m_toastVisible = true;
        emit toastChanged();
        m_toastTimer.start();
    } else if (cmd == QLatin1String("statusbar")) {
        const bool next = obj.value(QStringLiteral("visible")).toBool(true);
        if (next != m_barVisible) {
            m_barVisible = next;
            emit barVisibleChanged();
        }
        emit visibilityRequested(next);
    }
}
