#include "ShellBackend.h"
#include "OtaTls.h"
#include "VehicleBridge.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QTcpSocket>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <sys/time.h>

namespace {

const QString kShellSocketPath = QStringLiteral("/tmp/projectbavn-shell.sock");
constexpr quint16 kShellTcpPort = 47100;

struct AppPreset {
    const char *appId;
    const char *title;
    const char *iconType;
    const char *colorTop;
    const char *colorBottom;
    const char *internalPage;
    int order;
};

const AppPreset kPresets[] = {
    {"com.projectbavn.maps", "Mapas", "nav", "#2fb370", "#1a7d4a", "maps", 1},
    {"com.projectbavn.network", "Red", "wifi", "#2d9cdb", "#19699c", "network", 2},
    {"com.projectbavn.youtube", "YouTube", "media", "#e53935", "#9e1c1c", "", 3},
    {"com.projectbavn.spotify", "Spotify", "spotify", "#1db954", "#138a3e", "", 4},
    {"com.projectbavn.obd", "OBD-II", "obd", "#eb8c34", "#b05914", "", 5},
    {"com.lge.bavn.appradio", "Radio", "radio", "#2d7dd2", "#1a5296", "", 6},
    {"com.lge.bavn.appmediaplayer", "Multimedia", "media", "#e05378", "#a62a4c", "", 7},
    {"com.lge.bavn.settings", "Ajustes", "settings", "#5c6d7e", "#3b4856", "settings", 8},
    {"com.lge.bavn.bluetoothhmi", "Teléfono", "phone", "#32b86a", "#1d8246", "", 9},
    {"com.lge.bavn.appprojection", "Phone Link", "link", "#7c63d6", "#4e3aa1", "", 10},
    {"com.lge.bavn.appcompassecoscore", "Vehículo", "eco", "#2ea89c", "#1a6f67", "", 11},
    {"com.lge.bavn.navi", "Navegación OEM", "nav", "#2fb370", "#1a7d4a", "", 12},
    {"com.lge.bavn.homebrew", "Homebrew", "homebrew", "#1fb59c", "#117867", "", 13}
};

const AppPreset *findPreset(const QString &appId)
{
    for (const AppPreset &p : kPresets) {
        if (appId == QLatin1String(p.appId))
            return &p;
    }
    return nullptr;
}

bool isHiddenSystemApp(const QString &appId)
{
    if (appId == QLatin1String("com.lge.bavn.homescreen") ||
        appId == QLatin1String("com.lge.bavn.statusbar") ||
        appId == QLatin1String("com.lge.bavn.appclock") ||
        appId == QLatin1String("com.projectbavn.shell") ||
        appId == QLatin1String("com.homebrew.launcher") ||
        appId == QLatin1String("com.homebrew.maps") ||
        appId == QLatin1String("com.homebrew.network") ||
        appId == QLatin1String("com.homebrew.youtube") ||
        appId == QLatin1String("com.homebrew.obd")) {
        return true;
    }
    return false;
}

int readProcMemKb(const QString &path, const QByteArray &prefix)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return -1;
    const QByteArray data = file.readAll();
    const QList<QByteArray> lines = data.split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith(prefix)) {
            const QList<QByteArray> parts = line.mid(prefix.size()).trimmed().split(' ');
            if (!parts.isEmpty()) {
                bool ok = false;
                const int kb = parts.first().toInt(&ok);
                if (ok && kb > 0)
                    return kb;
            }
        }
    }
    return -1;
}

void ensureDnsConfigured()
{
    QFile resolv(QStringLiteral("/etc/resolv.conf"));
    if (resolv.open(QIODevice::ReadOnly)) {
        const QByteArray cur = resolv.readAll();
        resolv.close();
        if (cur.contains("nameserver "))
            return;
    }
    if (resolv.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        resolv.write("nameserver 1.1.1.1\nnameserver 8.8.8.8\n");
        resolv.close();
    }
}

bool hasAppleUsbDevice()
{
    const QDir usbDir(QStringLiteral("/sys/bus/usb/devices"));
    const QStringList devs = usbDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &dev : devs) {
        QFile f(usbDir.filePath(dev + QStringLiteral("/idVendor")));
        if (f.open(QIODevice::ReadOnly)) {
            if (QString::fromLatin1(f.readAll()).trimmed().compare(QStringLiteral("05ac"), Qt::CaseInsensitive) == 0)
                return true;
        }
    }
    return false;
}

} // namespace

ShellBackend::ShellBackend(QObject *parent)
    : QObject(parent)
{
    m_topInset = QFileInfo::exists(QStringLiteral("/tmp/projectbavn-statusbar.pid")) ? 48 : 0;
    configureOtaTls(m_timeNet);
    refreshApps();
    updateClock();
    updateMemory();
    pollUsbNet();
    m_vehicle = new VehicleBridge(this);
    startIpcServer();

    m_clockTimer.setInterval(10000);
    connect(&m_clockTimer, &QTimer::timeout, this, &ShellBackend::updateClock);
    m_clockTimer.start();

    m_memTimer.setInterval(3000);
    connect(&m_memTimer, &QTimer::timeout, this, [this]() {
        updateMemory();
        pollUsbNet();
    });
    m_memTimer.start();

    m_notifTimer.setSingleShot(true);
    m_notifTimer.setInterval(3500);
    connect(&m_notifTimer, &QTimer::timeout, this, &ShellBackend::dismissNotification);
}

ShellBackend::~ShellBackend()
{
    m_ipcServer.close();
    m_tcpIpcServer.close();
    QLocalServer::removeServer(kShellSocketPath);
}

void ShellBackend::notifySurfaceShown()
{
    const int desiredInset = QFileInfo::exists(QStringLiteral("/tmp/projectbavn-statusbar.pid")) ? 48 : 0;
    if (desiredInset != m_topInset) {
        m_topInset = desiredInset;
        emit topInsetChanged();
    }
    ++m_repaintTick;
    emit repaintTickChanged();
    QTimer::singleShot(80, this, [this]() {
        ++m_repaintTick;
        emit repaintTickChanged();
    });
}

void ShellBackend::refreshApps()
{
    struct RowItem {
        QVariantMap map;
        int order;
        QString title;
    };
    QList<RowItem> rows;

    const QDir root(QStringLiteral("/app/bin"));
    for (const QString &dirName : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile f(root.filePath(dirName) + QStringLiteral("/appinfo.json"));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject())
            continue;
        const QJsonObject obj = doc.object();
        const QString appId = obj.value(QStringLiteral("id")).toString().trimmed();
        if (appId.isEmpty() || isHiddenSystemApp(appId))
            continue;

        const AppPreset *preset = findPreset(appId);
        const bool isOem = appId.startsWith(QStringLiteral("com.lge.bavn."))
                           && appId != QLatin1String("com.lge.bavn.homebrew");
        if (isOem && !preset)
            continue;

        QVariantMap m;
        m.insert(QStringLiteral("appId"), appId);
        if (preset) {
            m.insert(QStringLiteral("title"), QString::fromUtf8(preset->title));
            m.insert(QStringLiteral("iconType"), QString::fromLatin1(preset->iconType));
            m.insert(QStringLiteral("colorTop"), QString::fromLatin1(preset->colorTop));
            m.insert(QStringLiteral("colorBottom"), QString::fromLatin1(preset->colorBottom));
            m.insert(QStringLiteral("internalPage"), QString::fromLatin1(preset->internalPage));
            rows.append({m, preset->order, QString::fromUtf8(preset->title)});
        } else {
            QString title = obj.value(QStringLiteral("title")).toString().trimmed();
            if (title.isEmpty())
                title = appId.section(QLatin1Char('.'), -1);
            m.insert(QStringLiteral("title"), title);
            m.insert(QStringLiteral("iconType"), QStringLiteral("app"));
            m.insert(QStringLiteral("colorTop"), QStringLiteral("#4a6cf7"));
            m.insert(QStringLiteral("colorBottom"), QStringLiteral("#2c44a8"));
            m.insert(QStringLiteral("internalPage"), QString());
            rows.append({m, 100, title});
        }
    }

    std::sort(rows.begin(), rows.end(), [](const RowItem &a, const RowItem &b) {
        if (a.order != b.order)
            return a.order < b.order;
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });

    QVariantList next;
    for (const RowItem &r : rows)
        next.append(r.map);
    m_apps = next;
    emit appsChanged();
}

void ShellBackend::openPage(const QString &pageId)
{
    QString target = pageId.trimmed().toLower();
    if (target != QLatin1String("home") &&
        target != QLatin1String("maps") &&
        target != QLatin1String("network") &&
        target != QLatin1String("settings")) {
        target = QStringLiteral("home");
    }
    if (m_activePage == target)
        return;
    m_activePage = target;
    emit activePageChanged();
    notifySurfaceShown();
}

void ShellBackend::pushNotification(const QString &title, const QString &body, const QString &type)
{
    m_notifTitle = title;
    m_notifBody = body;
    m_notifType = type.isEmpty() ? QStringLiteral("info") : type;
    m_notifVisible = true;
    emit notifChanged();
    m_notifTimer.start();

    QJsonObject toast;
    toast.insert(QStringLiteral("cmd"), QStringLiteral("toast"));
    toast.insert(QStringLiteral("title"), title);
    toast.insert(QStringLiteral("body"), body);
    toast.insert(QStringLiteral("type"), m_notifType);
    const QByteArray payload = QJsonDocument(toast).toJson(QJsonDocument::Compact) + '\n';

    QTcpSocket *sock = new QTcpSocket(this);
    connect(sock, &QTcpSocket::connected, sock, [sock, payload]() {
        sock->write(payload);
        sock->flush();
        sock->disconnectFromHost();
    });
    connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
    connect(sock, static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error),
            sock, &QObject::deleteLater);
    QTimer::singleShot(1200, sock, &QObject::deleteLater);
    sock->connectToHost(QHostAddress::LocalHost, 47101);
}

void ShellBackend::dismissNotification()
{
    if (!m_notifVisible)
        return;
    m_notifTimer.stop();
    m_notifVisible = false;
    emit notifChanged();
}

void ShellBackend::showDialog(const QString &title, const QString &body,
                              const QString &confirmText, const QString &cancelText)
{
    m_dialogTitle = title;
    m_dialogBody = body;
    m_dialogConfirmText = confirmText.isEmpty() ? QStringLiteral("Aceptar") : confirmText;
    m_dialogCancelText = cancelText.isEmpty() ? QStringLiteral("Cancelar") : cancelText;
    m_dialogVisible = true;
    emit dialogChanged();
}

void ShellBackend::dismissDialog(bool confirmed)
{
    if (!m_dialogVisible)
        return;
    m_dialogVisible = false;
    emit dialogChanged();
    Q_UNUSED(confirmed);
}

void ShellBackend::toggleFullscreenBar()
{
    m_topInset = (m_topInset == 0) ? 48 : 0;
    emit topInsetChanged();
}

void ShellBackend::launchExternalApp(const QString &appId)
{
    if (appId.trimmed().isEmpty())
        return;
    const QString dbusSend = QFileInfo::exists(QStringLiteral("/usr/bin/dbus-send"))
                                 ? QStringLiteral("/usr/bin/dbus-send")
                                 : QStringLiteral("dbus-send");
    QProcess::startDetached(
        dbusSend,
        QStringList()
            << QStringLiteral("--system")
            << QStringLiteral("--print-reply")
            << QStringLiteral("--dest=com.lge.AppManager")
            << QStringLiteral("/com/lge/AppManager")
            << QStringLiteral("com.lge.AppManager.launch")
            << QStringLiteral("string:") + appId
            << QStringLiteral("string:{\"windowType\":\"NORMAL\",\"visible\":true}"));
    QTimer::singleShot(150, this, [this]() {
        emit hideRequested();
    });
}

void ShellBackend::updateClock()
{
    const QString next = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm"));
    if (next != m_clockText) {
        m_clockText = next;
        emit clockChanged();
    }
}

void ShellBackend::updateMemory()
{
    int kb = readProcMemKb(QStringLiteral("/proc/self/smaps_rollup"), "Pss:");
    if (kb <= 0)
        kb = readProcMemKb(QStringLiteral("/proc/self/status"), "VmRSS:");
    const QString next = (kb > 0)
                             ? QStringLiteral("%1 MB").arg(kb / 1024.0, 0, 'f', 1)
                             : QStringLiteral("-- MB");
    if (next != m_memText) {
        m_memText = next;
        emit memChanged();
    }
}

void ShellBackend::ensureIosTetherReady(bool triggerPair)
{
    const QString shellDir = QStringLiteral("/app/bin/com.projectbavn.shell");
    QString usbmuxdCmd = QStringLiteral("/usr/sbin/usbmuxd");
    if (QFileInfo::exists(shellDir + QStringLiteral("/ios/usbmuxd-run")))
        usbmuxdCmd = shellDir + QStringLiteral("/ios/usbmuxd-run");

    QString pairCmd = QStringLiteral("/usr/bin/idevicepair");
    if (QFileInfo::exists(shellDir + QStringLiteral("/ios/idevicepair-run")))
        pairCmd = shellDir + QStringLiteral("/ios/idevicepair-run");

    const QString cmd = QStringLiteral(
        "if [ ! -d /sys/module/ipheth ]; then "
        "  modprobe ipheth 2>/dev/null || "
        "  insmod /app/lib/modules/ipheth.ko 2>/dev/null || "
        "  for k in /lib/modules/*/extra/ipheth.ko /lib/modules/*/kernel/drivers/net/usb/ipheth.ko; do "
        "    [ -f \"$k\" ] && insmod \"$k\" 2>/dev/null && break; "
        "  done; "
        "fi; "
        "if [ -x '%1' ] && [ -z \"$(pidof usbmuxd 2>/dev/null)\" ]; then "
        "  '%1' -f >/dev/null 2>&1 & sleep 1; "
        "fi; ")
        .arg(usbmuxdCmd);

    QString fullCmd = cmd;
    if (triggerPair && QFileInfo::exists(pairCmd))
        fullCmd += QStringLiteral("'%1' pair >/dev/null 2>&1 &").arg(pairCmd);

    QProcess::startDetached(QStringLiteral("sh"), QStringList() << QStringLiteral("-c") << fullCmd);
}

void ShellBackend::pollUsbNet()
{
    QString foundIface;
    QString foundIp;
    QString foundBtIp;

    const QDir netDir(QStringLiteral("/sys/class/net"));
    const QStringList ifaces = netDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &iface : ifaces) {
        if (iface == QLatin1String("lo") || iface == QLatin1String("sit0") ||
            iface == QLatin1String("ncm0") || iface.startsWith(QLatin1String("wlan"))) {
            continue;
        }
        if (iface.startsWith(QLatin1String("bnep"))) {
            const QNetworkInterface btIf = QNetworkInterface::interfaceFromName(iface);
            for (const QNetworkAddressEntry &entry : btIf.addressEntries()) {
                const QHostAddress ip = entry.ip();
                if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback()) {
                    foundBtIp = ip.toString();
                    break;
                }
            }
            continue;
        }
        if (!iface.startsWith(QLatin1String("usb")) &&
            !iface.startsWith(QLatin1String("rndis")) &&
            !iface.startsWith(QLatin1String("eth"))) {
            continue;
        }
        foundIface = iface;
        const QNetworkInterface netIf = QNetworkInterface::interfaceFromName(iface);
        for (const QNetworkAddressEntry &entry : netIf.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback()) {
                foundIp = ip.toString();
                break;
            }
        }
        if (!foundIp.isEmpty())
            break;
    }

    const bool present = !foundIface.isEmpty();
    const bool hadIp = !m_usbNetIp.isEmpty();
    const bool changed = (present != m_usbNetPresent) || (foundIface != m_usbNetIface)
                         || (foundIp != m_usbNetIp) || (foundBtIp != m_btNetIp);

    m_usbNetPresent = present;
    m_usbNetIface = foundIface;
    m_usbNetIp = foundIp;
    m_btNetIp = foundBtIp;

    if (changed)
        emit usbNetChanged();

    if (!foundIp.isEmpty() || !foundBtIp.isEmpty())
        ensureDnsConfigured();

    if (foundIp.isEmpty() && hasAppleUsbDevice()) {
        const bool shouldPair = !m_iosPairCooldown.isValid() || m_iosPairCooldown.elapsed() >= 20000;
        if (shouldPair)
            m_iosPairCooldown.restart();
        ensureIosTetherReady(shouldPair);
    }

    if (present && foundIp.isEmpty() && (!m_usbDhcpCooldown.isValid() || m_usbDhcpCooldown.elapsed() >= 12000)) {
        m_usbDhcpCooldown.restart();
        QProcess::startDetached(
            QStringLiteral("sh"),
            QStringList()
                << QStringLiteral("-c")
                << QStringLiteral("ip link set %1 up 2>/dev/null; "
                                  "(udhcpc -i %1 -n -q -t 5 2>/dev/null || dhclient %1 2>/dev/null) &")
                       .arg(foundIface));
    } else if (!hadIp && !foundIp.isEmpty()) {
        pushNotification(QStringLiteral("Internet por USB"),
                         QStringLiteral("Conectado · ") + foundIp,
                         QStringLiteral("ok"));
    }

    maybeSyncClock();
}

void ShellBackend::maybeSyncClock()
{
    if (QDate::currentDate().year() >= 2025 || m_timeSyncInFlight)
        return;
    if (m_timeSyncCooldown.isValid() && m_timeSyncCooldown.elapsed() < 15000)
        return;

    bool hasNet = !m_usbNetIp.isEmpty() || !m_btNetIp.isEmpty();
    if (!hasNet) {
        for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
            const QString name = iface.name();
            if (name == QLatin1String("lo") || name == QLatin1String("sit0") || name == QLatin1String("ncm0"))
                continue;
            for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
                const QHostAddress ip = entry.ip();
                if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback()) {
                    hasNet = true;
                    break;
                }
            }
            if (hasNet)
                break;
        }
    }
    if (!hasNet)
        return;

    ensureDnsConfigured();
    m_timeSyncInFlight = true;
    m_timeSyncCooldown.restart();

    QNetworkRequest req(QUrl(QStringLiteral("http://clients3.google.com/generate_204")));
    req.setRawHeader("Connection", "close");
    QNetworkReply *reply = m_timeNet.head(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        m_timeSyncInFlight = false;
        const QByteArray rawDate = reply->rawHeader("Date");
        reply->deleteLater();
        if (rawDate.isEmpty())
            return;
        const QDateTime dt = QDateTime::fromString(QString::fromLatin1(rawDate).trimmed(), Qt::RFC2822Date);
        if (!dt.isValid() || dt.date().year() < 2025)
            return;
        struct timeval tv;
        tv.tv_sec = static_cast<time_t>(dt.toTime_t());
        tv.tv_usec = 0;
        ::settimeofday(&tv, nullptr);
        updateClock();
        pushNotification(QStringLiteral("Hora sincronizada"), m_clockText, QStringLiteral("ok"));
    });
}

void ShellBackend::reconnectUsbNet()
{
    m_usbDhcpCooldown.invalidate();
    const bool apple = hasAppleUsbDevice();
    if (apple) {
        m_iosPairCooldown.restart();
        ensureIosTetherReady(true);
    }
    pollUsbNet();
    if (!m_usbNetPresent) {
        pushNotification(QStringLiteral("Internet por USB"),
                         apple ? QStringLiteral("Toca 'Confiar' en tu iPhone y activa Compartir Internet")
                               : QStringLiteral("No se detectó adaptador USB"),
                         apple ? QStringLiteral("info") : QStringLiteral("warn"));
    } else if (m_usbNetIp.isEmpty()) {
        pushNotification(QStringLiteral("Internet por USB"),
                         QStringLiteral("Solicitando dirección IP…"),
                         QStringLiteral("info"));
    }
}

void ShellBackend::startIpcServer()
{
    QLocalServer::removeServer(kShellSocketPath);
    if (m_ipcServer.listen(kShellSocketPath)) {
        connect(&m_ipcServer, &QLocalServer::newConnection, this, [this]() {
            while (QLocalSocket *sock = m_ipcServer.nextPendingConnection()) {
                connect(sock, &QLocalSocket::readyRead, this, [this, sock]() {
                    while (sock->canReadLine())
                        handleIpcLine(sock->readLine().trimmed(), sock);
                });
                connect(sock, &QLocalSocket::disconnected, sock, &QLocalSocket::deleteLater);
            }
        });
    }

    if (m_tcpIpcServer.listen(QHostAddress::LocalHost, kShellTcpPort)) {
        connect(&m_tcpIpcServer, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *sock = m_tcpIpcServer.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
                    while (sock->canReadLine())
                        handleIpcLine(sock->readLine().trimmed(), sock);
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QTcpSocket::deleteLater);
            }
        });
    }
}

void ShellBackend::handleIpcLine(const QByteArray &line, QIODevice *replyDev)
{
    if (line.isEmpty())
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(line);
    if (!doc.isObject()) {
        if (replyDev)
            replyDev->write("{\"ok\":false,\"error\":\"invalid_json\"}\n");
        return;
    }

    const QJsonObject obj = doc.object();
    const QString cmd = obj.value(QStringLiteral("cmd")).toString().trimmed().toLower();
    if (cmd == QLatin1String("toast")) {
        pushNotification(
            obj.value(QStringLiteral("title")).toString(QStringLiteral("Aviso")),
            obj.value(QStringLiteral("body")).toString(),
            obj.value(QStringLiteral("type")).toString(QStringLiteral("info")));
    } else if (cmd == QLatin1String("dialog")) {
        showDialog(
            obj.value(QStringLiteral("title")).toString(QStringLiteral("Aviso")),
            obj.value(QStringLiteral("body")).toString(),
            obj.value(QStringLiteral("confirm")).toString(QStringLiteral("Aceptar")),
            obj.value(QStringLiteral("cancel")).toString(QStringLiteral("Cancelar")));
    } else if (cmd == QLatin1String("open")) {
        openPage(obj.value(QStringLiteral("page")).toString(QStringLiteral("home")));
    } else if (cmd == QLatin1String("vehicle")) {
        if (m_vehicle)
            m_vehicle->pollNow();
        QJsonObject resp;
        resp.insert(QStringLiteral("ok"), true);
        resp.insert(QStringLiteral("data"), m_vehicle ? m_vehicle->snapshot() : QJsonObject());
        if (replyDev)
            replyDev->write(QJsonDocument(resp).toJson(QJsonDocument::Compact) + '\n');
        return;
    } else {
        if (replyDev)
            replyDev->write("{\"ok\":false,\"error\":\"unknown_cmd\"}\n");
        return;
    }

    if (replyDev)
        replyDev->write("{\"ok\":true}\n");
}

namespace {

struct OtaRepoInfo {
    const char *appId;
    const char *title;
    const char *defaultBinary;
};

const OtaRepoInfo kOtaRepos[] = {
    {"com.projectbavn.shell", "Shell", "ProjectBavnShell"},
    {"com.projectbavn.youtube", "YouTube", "YouTubeApp"},
    {"com.projectbavn.spotify", "Spotify", "SpotifyApp"},
    {"com.projectbavn.maps", "Mapas", "MapsApp"},
    {"com.projectbavn.network", "Red", "NetworkApp"},
    {"com.projectbavn.obd", "Vehículo", "OBDDashboard"},
};

QString readInstalledVersion(const QString &appId)
{
    if (appId == QLatin1String("com.projectbavn.shell")) {
        QFile f(QStringLiteral("/app/bin/com.projectbavn.shell/appinfo.json"));
        if (f.open(QIODevice::ReadOnly)) {
            const QString v = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("version")).toString().trimmed();
            if (!v.isEmpty())
                return v;
        }
        return QStringLiteral("0.4.1");
    }
    QFile f(QStringLiteral("/app/bin/%1/appinfo.json").arg(appId));
    if (f.open(QIODevice::ReadOnly)) {
        const QString v = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("version")).toString().trimmed();
        if (!v.isEmpty())
            return v;
    }
    return QStringLiteral("0.0.0");
}

bool isNewerVersion(const QString &latest, const QString &installed)
{
    const QString a = latest.startsWith(QLatin1Char('v')) ? latest.mid(1) : latest;
    const QString b = installed.startsWith(QLatin1Char('v')) ? installed.mid(1) : installed;
    const QStringList pa = a.split(QLatin1Char('.'));
    const QStringList pb = b.split(QLatin1Char('.'));
    const int n = qMax(pa.size(), pb.size());
    for (int i = 0; i < n; ++i) {
        const int va = (i < pa.size()) ? pa.at(i).toInt() : 0;
        const int vb = (i < pb.size()) ? pb.at(i).toInt() : 0;
        if (va != vb)
            return va > vb;
    }
    return false;
}

} // namespace

void ShellBackend::checkUpdates()
{
    if (m_otaBusy)
        return;
    ensureDnsConfigured();
    m_otaBusy = true;
    m_otaUpdates.clear();
    m_otaPendingChecks = sizeof(kOtaRepos) / sizeof(kOtaRepos[0]);
    m_otaSucceededChecks = 0;
    m_otaStatus = QStringLiteral("Buscando actualizaciones…");
    emit otaChanged();

    for (const OtaRepoInfo &repo : kOtaRepos) {
        const QString appId = QString::fromLatin1(repo.appId);
        const QString title = QString::fromUtf8(repo.title);
        const QString defBin = QString::fromLatin1(repo.defaultBinary);
        const QString installedVer = readInstalledVersion(appId);

        QNetworkRequest req = otaHttpsRequest(
            QUrl(QStringLiteral("https://github.com/ProjectBAVN/%1/releases/latest").arg(appId)));
        req.setAttribute(QNetworkRequest::FollowRedirectsAttribute, false);
        req.setRawHeader("User-Agent", "ProjectBAVN-OTA/1.0");
        QNetworkReply *reply = m_timeNet.head(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, appId, title, defBin, installedVer]() {
            reply->deleteLater();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            QString loc = reply->header(QNetworkRequest::LocationHeader).toUrl().toString();
            if (loc.isEmpty())
                loc = QString::fromUtf8(reply->rawHeader("Location"));
            const int tagIdx = loc.indexOf(QStringLiteral("/releases/tag/"));
            if (status >= 300 && status < 400 && tagIdx >= 0) {
                ++m_otaSucceededChecks;
                const QString tag = loc.mid(tagIdx + 14).section(QLatin1Char('?'), 0, 0).trimmed();
                QString latest = tag;
                if (latest.startsWith(QLatin1Char('v')) || latest.startsWith(QLatin1Char('V')))
                    latest = latest.mid(1);
                if (!latest.isEmpty()) {
                    const QString binUrl = QStringLiteral("https://github.com/ProjectBAVN/%1/releases/download/%2/%3")
                                               .arg(appId, tag, defBin);
                    const QString appinfoUrl = QStringLiteral("https://github.com/ProjectBAVN/%1/releases/download/%2/appinfo.json")
                                                   .arg(appId, tag);
                    const bool hasUpd = isNewerVersion(latest, installedVer);
                    QVariantMap entry;
                    entry.insert(QStringLiteral("appId"), appId);
                    entry.insert(QStringLiteral("title"), title);
                    entry.insert(QStringLiteral("installedVersion"), installedVer);
                    entry.insert(QStringLiteral("latestVersion"), latest);
                    entry.insert(QStringLiteral("downloadUrl"), binUrl);
                    entry.insert(QStringLiteral("appinfoUrl"), appinfoUrl);
                    entry.insert(QStringLiteral("binaryName"), defBin);
                    entry.insert(QStringLiteral("hasUpdate"), hasUpd);
                    if (hasUpd)
                        m_otaUpdates.append(entry);
                }
            } else if (status >= 200 && status < 300 && reply->error() == QNetworkReply::NoError) {
                ++m_otaSucceededChecks;
            }

            if (--m_otaPendingChecks <= 0) {
                m_otaBusy = false;
                if (m_otaSucceededChecks == 0) {
                    m_otaStatus = QStringLiteral("Sin conexión o error al buscar");
                } else if (m_otaUpdates.isEmpty()) {
                    m_otaStatus = QStringLiteral("Todo actualizado");
                } else {
                    m_otaStatus = QStringLiteral("%1 disponible(s)").arg(m_otaUpdates.size());
                    pushNotification(QStringLiteral("Actualizaciones"), m_otaStatus, QStringLiteral("info"));
                }
                emit otaChanged();
            }
        });
    }
}

void ShellBackend::installUpdate(const QString &appId)
{
    if (m_otaBusy)
        return;

    QVariantMap target;
    for (const QVariant &v : m_otaUpdates) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("appId")).toString() == appId) {
            target = m;
            break;
        }
    }
    if (target.isEmpty())
        return;

    const QString binUrl = target.value(QStringLiteral("downloadUrl")).toString();
    const QString infoUrl = target.value(QStringLiteral("appinfoUrl")).toString();
    const QString binName = target.value(QStringLiteral("binaryName")).toString();
    const QString title = target.value(QStringLiteral("title")).toString();
    const QString latestVer = target.value(QStringLiteral("latestVersion")).toString();

    m_otaBusy = true;
    m_otaStatus = QStringLiteral("Descargando %1 v%2…").arg(title, latestVer);
    emit otaChanged();

    const QString stageDir = QStringLiteral("/tmp/ota-%1").arg(appId);
    QDir().mkpath(stageDir);

    QNetworkRequest req = otaHttpsRequest(QUrl(binUrl));
    req.setRawHeader("User-Agent", "ProjectBAVN-OTA/1.0");
    QNetworkReply *reply = m_timeNet.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, appId, title, latestVer, binName, infoUrl, stageDir]() {
        reply->deleteLater();
        const QByteArray binData = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || binData.size() < 4 ||
            binData.at(0) != 0x7f || binData.at(1) != 'E' || binData.at(2) != 'L' || binData.at(3) != 'F') {
            m_otaBusy = false;
            m_otaStatus = QStringLiteral("Error descargando %1").arg(title);
            pushNotification(QStringLiteral("Actualización"), m_otaStatus, QStringLiteral("error"));
            emit otaChanged();
            return;
        }

        const QString binPath = stageDir + QLatin1Char('/') + binName;
        QFile bf(binPath);
        if (!bf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            m_otaBusy = false;
            m_otaStatus = QStringLiteral("No se pudo guardar binario");
            emit otaChanged();
            return;
        }
        bf.write(binData);
        bf.close();

        const auto finalizeInstall = [this, appId, title, latestVer, binPath, binName, stageDir](const QString &infoPath) {
            m_otaStatus = QStringLiteral("Instalando %1…").arg(title);
            emit otaChanged();

            QString cmd;
            if (appId == QLatin1String("com.projectbavn.shell")) {
                cmd = QStringLiteral(
                          "mount -o remount,rw /app 2>/dev/null; "
                          "rm -f /app/bin/com.lge.bavn.homescreen/HomeScreen /app/bin/com.lge.bavn.statusbar/StatusBar && "
                          "cp '%1' /app/bin/com.lge.bavn.homescreen/HomeScreen && "
                          "cp '%1' /app/bin/com.lge.bavn.statusbar/StatusBar && "
                          "chmod 0755 /app/bin/com.lge.bavn.homescreen/HomeScreen /app/bin/com.lge.bavn.statusbar/StatusBar && "
                          "mkdir -p /app/bin/com.projectbavn.shell")
                          .arg(binPath);
                if (!infoPath.isEmpty())
                    cmd += QStringLiteral(" && cp '%1' /app/bin/com.projectbavn.shell/appinfo.json && chmod 0644 /app/bin/com.projectbavn.shell/appinfo.json").arg(infoPath);
            } else {
                cmd = QStringLiteral(
                          "mount -o remount,rw /app 2>/dev/null; "
                          "mkdir -p /app/bin/%1 && "
                          "rm -f /app/bin/%1/%2 && "
                          "cp '%3' /app/bin/%1/%2 && "
                          "chmod 0755 /app/bin/%1/%2")
                          .arg(appId, binName, binPath);
                if (!infoPath.isEmpty())
                    cmd += QStringLiteral(" && cp '%1' /app/bin/%2/appinfo.json && chmod 0644 /app/bin/%2/appinfo.json").arg(infoPath, appId);
            }
            cmd = QStringLiteral("(") + cmd + QStringLiteral("); rc=$?; sync; mount -o remount,ro /app 2>/dev/null || true; exit $rc");

            QProcess proc;
            proc.start(QStringLiteral("sh"), QStringList() << QStringLiteral("-c") << cmd);
            proc.waitForFinished(15000);
            QDir(stageDir).removeRecursively();

            m_otaBusy = false;
            if (proc.exitCode() == 0) {
                m_otaStatus = QStringLiteral("%1 v%2 instalado").arg(title, latestVer);
                pushNotification(QStringLiteral("Actualizado"), m_otaStatus, QStringLiteral("ok"));
                QVariantList remaining;
                for (const QVariant &v : m_otaUpdates) {
                    if (v.toMap().value(QStringLiteral("appId")).toString() != appId)
                        remaining.append(v);
                }
                m_otaUpdates = remaining;
                refreshApps();
            } else {
                m_otaStatus = QStringLiteral("Falló instalación de %1").arg(title);
                pushNotification(QStringLiteral("Actualización"), m_otaStatus, QStringLiteral("error"));
            }
            emit otaChanged();
        };

        if (infoUrl.isEmpty()) {
            finalizeInstall(QString());
            return;
        }
        QNetworkRequest ireq = otaHttpsRequest(QUrl(infoUrl));
        ireq.setRawHeader("User-Agent", "ProjectBAVN-OTA/1.0");
        QNetworkReply *ireply = m_timeNet.get(ireq);
        connect(ireply, &QNetworkReply::finished, this, [ireply, stageDir, finalizeInstall]() {
            ireply->deleteLater();
            QString infoPath;
            if (ireply->error() == QNetworkReply::NoError) {
                const QByteArray d = ireply->readAll();
                if (!d.isEmpty()) {
                    infoPath = stageDir + QStringLiteral("/appinfo.json");
                    QFile f(infoPath);
                    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                        f.write(d);
                        f.close();
                    } else {
                        infoPath.clear();
                    }
                }
            }
            finalizeInstall(infoPath);
        });
    });
}
