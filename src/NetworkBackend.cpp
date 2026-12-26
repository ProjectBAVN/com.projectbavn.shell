#include "NetworkBackend.h"
#include "HomebrewStorage.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMessageAuthenticationCode>
#include <QNetworkInterface>
#include <QProcess>
#include <QRegularExpression>
#include <QVariantMap>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
const QString runtime = QStringLiteral("/run/medianav-network");
const QString dhcpPidFile = runtime + QStringLiteral("/dhcp.pid");
const QString controlDir = runtime + QStringLiteral("/wpa");
const QByteArray profileMarker = "\"medianav-network\"";

struct Radio {
    QString id;
    bool softBlocked = false;
    bool hardBlocked = false;
};

QString findTool(const QString &name, const QString &fallback)
{
    static const char *const prefixes[] = {"/usr/sbin/", "/sbin/", "/usr/bin/", "/bin/"};
    for (const char *prefix : prefixes) {
        const QString candidate = QString::fromLatin1(prefix) + name;
        if (QFileInfo::exists(candidate))
            return candidate;
    }
    return fallback;
}

QByteArray readAttribute(const QString &directory, const QString &name)
{
    QFile file(directory + '/' + name);
    return file.open(QIODevice::ReadOnly) ? file.read(80).trimmed() : QByteArray();
}

QString detectWifiInterface()
{
    const QDir net(QStringLiteral("/sys/class/net"));
    const auto isWifi = [&net](const QString &iface) {
        const QString base = net.filePath(iface);
        return QFileInfo::exists(base + QStringLiteral("/phy80211"))
            || QFileInfo::exists(base + QStringLiteral("/wireless"));
    };
    if (isWifi(QStringLiteral("wlan0")))
        return QStringLiteral("wlan0");
    for (const auto &entry : net.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (isWifi(entry))
            return entry;
    }
    return {};
}

Radio wifiRadio(const QString &iface)
{
    if (iface.isEmpty())
        return {};
    const QString phyPath = QFileInfo(QStringLiteral("/sys/class/net/%1/phy80211").arg(iface)).canonicalFilePath();
    const QByteArray phy = phyPath.isEmpty() ? QByteArray() : QFileInfo(phyPath).fileName().toLatin1();
    const QDir radios(QStringLiteral("/sys/class/rfkill"));
    const QRegularExpression namePattern(QStringLiteral("^rfkill([0-9]+)$"));
    Radio fallback;
    for (const auto &entry : radios.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto match = namePattern.match(entry);
        if (!match.hasMatch())
            continue;
        const QString path = radios.filePath(entry);
        if (readAttribute(path, QStringLiteral("type")) != "wlan")
            continue;
        Radio radio;
        radio.id = match.captured(1);
        radio.softBlocked = readAttribute(path, QStringLiteral("soft")) == "1";
        radio.hardBlocked = readAttribute(path, QStringLiteral("hard")) == "1";
        if (!phy.isEmpty() && readAttribute(path, QStringLiteral("name")) == phy)
            return radio;
        if (fallback.id.isEmpty())
            fallback = radio;
    }
    return fallback;
}

bool sysfsUnblockRadio(const QString &id)
{
    if (id.isEmpty())
        return false;
    const QString path = QStringLiteral("/sys/class/rfkill/rfkill%1").arg(id);
    QFile state(path + QStringLiteral("/state"));
    if (!state.open(QIODevice::WriteOnly))
        return false;
    state.write("1", 1);
    state.close();
    return readAttribute(path, QStringLiteral("soft")) == "0";
}

void setConnmanWifiPowered(bool powered)
{
    const QString dbusSend = findTool(QStringLiteral("dbus-send"), QStringLiteral("/usr/bin/dbus-send"));
    if (!QFileInfo::exists(dbusSend))
        return;
    QProcess::startDetached(dbusSend,
                            {QStringLiteral("--system"), QStringLiteral("--dest=net.connman"),
                             QStringLiteral("/net/connman/technology/wifi"),
                             QStringLiteral("net.connman.Technology.SetProperty"),
                             QStringLiteral("string:Powered"),
                             powered ? QStringLiteral("variant:boolean:true")
                                     : QStringLiteral("variant:boolean:false")});
}

bool ok(const QByteArray &reply)
{
    return reply.trimmed() == "OK";
}

QByteArray unescapeSsid(const QByteArray &input)
{
    QByteArray output;
    for (int i = 0; i < input.size(); ++i) {
        if (input[i] != '\\' || i + 1 == input.size()) {
            output.append(input[i]);
            continue;
        }
        const char next = input[++i];
        if (next == 'x' && i + 2 < input.size()) {
            bool valid = false;
            const int byte = input.mid(i + 1, 2).toInt(&valid, 16);
            if (valid) {
                output.append(static_cast<char>(byte));
                i += 2;
                continue;
            }
        }
        switch (next) {
        case 'n': output.append('\n'); break;
        case 'r': output.append('\r'); break;
        case 't': output.append('\t'); break;
        case 'e': output.append('\x1b'); break;
        default: output.append(next); break;
        }
    }
    return output;
}

QString displaySsid(const QByteArray &bytes)
{
    static const QRegularExpression controlCharacters(
        QStringLiteral("[\\x00-\\x1f\\x7f-\\x9f\\x{202a}-\\x{202e}\\x{2066}-\\x{2069}]"));
    return QString::fromUtf8(bytes).replace(controlCharacters, QChar(0xfffd));
}

QByteArray wpaKey(const QByteArray &password, const QByteArray &ssid)
{
    QByteArray key;
    // WPA-Personal uses PBKDF2-HMAC-SHA1 with 4096 iterations and the SSID as salt.
    for (char block = 1; block <= 2; ++block) {
        QByteArray message = ssid + QByteArray(3, '\0') + block;
        QByteArray digest = QMessageAuthenticationCode::hash(message, password, QCryptographicHash::Sha1);
        QByteArray sum = digest;
        for (int round = 1; round < 4096; ++round) {
            digest = QMessageAuthenticationCode::hash(digest, password, QCryptographicHash::Sha1);
            for (int i = 0; i < sum.size(); ++i)
                sum[i] = static_cast<char>(sum.at(i) ^ digest.at(i));
        }
        key.append(sum);
    }
    return key.left(32).toHex();
}

QString ipv4(const QString &iface)
{
    if (iface.isEmpty())
        return {};
    const auto entries = QNetworkInterface::interfaceFromName(iface).addressEntries();
    for (const auto &entry : entries) {
        if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
            return entry.ip().toString();
    }
    return {};
}

int dhcpPid(const QString &iface)
{
    if (iface.isEmpty())
        return 0;
    QFile pidFile(dhcpPidFile);
    if (!pidFile.open(QIODevice::ReadOnly))
        return 0;
    bool valid = false;
    const int pid = pidFile.readAll().trimmed().toInt(&valid);
    if (!valid || pid <= 1)
        return 0;
    QFile process(QStringLiteral("/proc/%1/cmdline").arg(pid));
    if (!process.open(QIODevice::ReadOnly))
        return 0;
    const auto args = process.readAll().split('\0');
    return args.contains(dhcpPidFile.toLocal8Bit()) && args.contains(iface.toLatin1()) ? pid : 0;
}
}

NetworkBackend::NetworkBackend(QObject *parent)
    : QObject(parent), m_status(tr("Scan for nearby Wi-Fi networks."))
{
    m_timer.setInterval(900);
    connect(&m_timer, &QTimer::timeout, this, &NetworkBackend::refresh);
    m_timer.start();

    m_setupDeadline.setSingleShot(true);
    m_setupDeadline.setInterval(25000);
    connect(&m_setupDeadline, &QTimer::timeout, this, [this]() {
        setupFailed(tr("The operation timed out."));
        m_setupProcess.kill();
    });
    connect(&m_setupProcess,
            static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, &NetworkBackend::setupFinished);
    connect(&m_setupProcess,
            static_cast<void (QProcess::*)(QProcess::ProcessError)>(&QProcess::error),
            this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            setupFailed(m_setupProcess.errorString());
    });
    loadSavedNetworks();
    refreshRadio();
    QTimer::singleShot(0, this, &NetworkBackend::refresh);
}

QByteArray NetworkBackend::controlPath() const
{
    const QString iface = m_interface.isEmpty() ? QStringLiteral("wlan0") : m_interface;
    return (controlDir + QStringLiteral("/") + iface).toLocal8Bit();
}

QByteArray NetworkBackend::request(const QByteArray &command) const
{
    const QByteArray path = controlPath();
    if (path.size() >= static_cast<int>(sizeof(sockaddr_un::sun_path)))
        return {};
    // One abstract client address per request keeps timeouts from leaking into later replies.
    static unsigned int sequence = 0;
    const QByteArray name = "medianav-wifi-" + QByteArray::number(QCoreApplication::applicationPid())
                          + '-' + QByteArray::number(++sequence);
    sockaddr_un local = {};
    sockaddr_un remote = {};
    local.sun_family = remote.sun_family = AF_UNIX;
    std::memcpy(local.sun_path + 1, name.constData(), name.size());
    std::memcpy(remote.sun_path, path.constData(), path.size());
    const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return {};

    QByteArray reply;
    if (::bind(fd, reinterpret_cast<sockaddr *>(&local), offsetof(sockaddr_un, sun_path) + name.size() + 1) == 0
        && ::connect(fd, reinterpret_cast<sockaddr *>(&remote), sizeof(remote)) == 0
        && ::send(fd, command.constData(), command.size(), 0) == command.size()) {
        pollfd readable = {fd, POLLIN, 0};
        if (poll(&readable, 1, 800) > 0 && (readable.revents & POLLIN)) {
            char buffer[16384];
            const auto received = recv(fd, buffer, sizeof(buffer), 0);
            if (received > 0)
                reply = QByteArray(buffer, static_cast<int>(received));
        }
    }
    close(fd);
    return reply;
}

bool NetworkBackend::prepareSupplicant()
{
    if (m_interface.isEmpty() || !QFileInfo::exists(QStringLiteral("/sys/class/net/") + m_interface)) {
        setTask(Idle, tr("Waiting for USB Wi-Fi adapter…"));
        return false;
    }
    if (QFileInfo::exists(QStringLiteral("/run/wpa_supplicant/") + m_interface)
        || QFileInfo::exists(QStringLiteral("/var/run/wpa_supplicant/") + m_interface)) {
        setTask(Idle, tr("Another service is managing %1.").arg(m_interface));
        return false;
    }
    if (!QDir().mkpath(controlDir) || chmod(runtime.toLocal8Bit().constData(), 0700) != 0) {
        setTask(Idle, tr("Cannot prepare the Wi-Fi runtime directory."));
        return false;
    }
    const QString ownSocket = QString::fromLocal8Bit(controlPath());
    if (QFileInfo::exists(ownSocket))
        QFile::remove(ownSocket);
    return true;
}

void NetworkBackend::scan()
{
    if (busy() || m_setupProcess.state() != QProcess::NotRunning)
        return;
    if (m_userDisabled) {
        m_userDisabled = false;
        saveSavedNetworks();
    }
    m_autoUnblockCount = 0;
    if (m_interface.isEmpty())
        refreshRadio();
    if (m_interface.isEmpty()) {
        setTask(Idle, tr("Waiting for USB Wi-Fi adapter…"));
        return;
    }
    const auto radio = wifiRadio(m_interface);
    if (radio.hardBlocked) {
        refreshRadio();
        setTask(Idle, tr("Wi-Fi is disabled by a hardware switch."));
        return;
    }
    if (radio.softBlocked) {
        enableWifi();
        return;
    }
    if (request("PING").trimmed() == "PONG") {
        beginScan();
        return;
    }
    if (!prepareSupplicant())
        return;
    setConnmanWifiPowered(true);
    m_rfkillRetried = false;
    startSetup(StartingInterface, tr("Turning on Wi-Fi…"),
               findTool(QStringLiteral("ip"), QStringLiteral("/sbin/ip")),
               {QStringLiteral("link"), QStringLiteral("set"), QStringLiteral("dev"),
                m_interface, QStringLiteral("up")});
}

void NetworkBackend::enableWifi()
{
    if (busy() || m_setupProcess.state() != QProcess::NotRunning)
        return;
    if (m_userDisabled) {
        m_userDisabled = false;
        saveSavedNetworks();
    }
    m_autoReconnectSuspended = false;
    m_autoUnblockCount = 0;
    const QString iface = m_interface.isEmpty() ? detectWifiInterface() : m_interface;
    if (iface.isEmpty()) {
        refreshRadio();
        setTask(Idle, tr("Waiting for USB Wi-Fi adapter…"));
        return;
    }
    setConnmanWifiPowered(true);
    const auto radio = wifiRadio(iface);
    if (radio.hardBlocked || !radio.softBlocked) {
        scan();
        return;
    }
    if (!radio.id.isEmpty() && sysfsUnblockRadio(radio.id)) {
        refreshRadio();
        scan();
        return;
    }
    startSetup(UnblockingRadio, tr("Enabling the Wi-Fi radio…"),
               findTool(QStringLiteral("rfkill"), QStringLiteral("/usr/sbin/rfkill")),
               {QStringLiteral("unblock"), radio.id.isEmpty() ? QStringLiteral("wlan") : radio.id});
}

void NetworkBackend::disableWifi()
{
    if (busy() || m_setupProcess.state() != QProcess::NotRunning)
        return;
    m_userDisabled = true;
    saveSavedNetworks();
    stopDhcp();
    if (request("PING").trimmed() == "PONG") {
        request("DISCONNECT");
        if (!m_networkId.isEmpty())
            request("REMOVE_NETWORK " + m_networkId);
    }
    m_networkId.clear();
    updateLink({}, {});
    setConnmanWifiPowered(false);

    const auto radio = wifiRadio(m_interface);
    if (!radio.id.isEmpty()) {
        startSetup(BlockingRadio, tr("Turning off Wi-Fi…"),
                   findTool(QStringLiteral("rfkill"), QStringLiteral("/usr/sbin/rfkill")),
                   {QStringLiteral("block"), radio.id});
        return;
    }
    m_accessPoints.clear();
    m_networks.clear();
    emit networksChanged();
    refreshRadio();
    setTask(Idle, tr("Wi-Fi turned off."));
}

void NetworkBackend::renewIp()
{
    if (busy() || m_connectedSsid.isEmpty())
        return;
    m_dhcpRetries = 0;
    stopDhcp();
    if (dhcpPid(m_interface) == 0)
        QFile::remove(dhcpPidFile);
    setTask(Addressing, tr("Requesting IP address…"));
}

void NetworkBackend::refreshRadio()
{
    const QString iface = detectWifiInterface();
    const bool adapterPresent = !iface.isEmpty();
    if (iface != m_interface) {
        stopDhcp();
        m_networkId.clear();
        m_pendingSsid.clear();
        m_pendingPsk.clear();
        m_autoScanCooldown.invalidate();
        m_reassociationGrace.invalidate();
        m_autoStarted = false;
        m_rfkillRetried = false;
        m_autoUnblockCount = 0;
        m_missedStatusCount = 0;
        m_dhcpRetries = 0;
        updateLink({}, {});
        m_accessPoints.clear();
        m_networks.clear();
        emit networksChanged();
        if (busy())
            setTask(Idle, tr("Wi-Fi adapter changed."));
    }
    auto radio = adapterPresent ? wifiRadio(iface) : Radio{};
    if (adapterPresent && radio.softBlocked && !radio.hardBlocked
        && !m_userDisabled && m_autoUnblockCount < 2
        && !busy() && m_setupProcess.state() == QProcess::NotRunning) {
        ++m_autoUnblockCount;
        setConnmanWifiPowered(true);
        if (!radio.id.isEmpty())
            sysfsUnblockRadio(radio.id);
        radio = wifiRadio(iface);
    }
    const bool wifiOff = adapterPresent && radio.softBlocked && !radio.hardBlocked;
    const bool hardBlocked = adapterPresent && radio.hardBlocked;
    const bool changed = (iface != m_interface || adapterPresent != m_adapterPresent
                          || wifiOff != m_wifiOff || hardBlocked != m_hardBlocked);
    if (changed) {
        m_interface = iface;
        m_adapterPresent = adapterPresent;
        m_wifiOff = wifiOff;
        m_hardBlocked = hardBlocked;
        emit radioChanged();
        if (!busy()) {
            if (!adapterPresent)
                setTask(Idle, tr("Waiting for USB Wi-Fi adapter…"));
            else if (hardBlocked)
                setTask(Idle, tr("Wi-Fi is disabled by a hardware switch."));
            else if (wifiOff)
                setTask(Idle, tr("Wi-Fi is off. Tap Enable Wi-Fi."));
        }
    }
}

void NetworkBackend::maybeScanAutomatically()
{
    if (!m_adapterPresent || m_hardBlocked || m_userDisabled || m_autoReconnectSuspended || busy()
        || m_setupProcess.state() != QProcess::NotRunning)
        return;
    if ((m_autoStarted && m_savedPsks.isEmpty())
        || (m_autoScanCooldown.isValid() && m_autoScanCooldown.elapsed() < 10000))
        return;

    m_autoStarted = true;
    m_autoScanCooldown.start();
    scan();
}

void NetworkBackend::startSetup(Task task, const QString &status, const QString &program,
                                const QStringList &arguments)
{
    setTask(task, status);
    m_setupDeadline.start();
    m_setupProcess.start(program, arguments);
}

void NetworkBackend::setupFailed(const QString &detail)
{
    m_setupDeadline.stop();
    if (!starting())
        return;
    if (m_task == StartingInterface && !m_rfkillRetried
        && (detail.contains(QStringLiteral("rf-kill"), Qt::CaseInsensitive)
            || detail.contains(QStringLiteral("rfkill"), Qt::CaseInsensitive))) {
        m_rfkillRetried = true;
        startSetup(UnblockingRadio, tr("Unblocking Wi-Fi radio…"),
                   findTool(QStringLiteral("rfkill"), QStringLiteral("/usr/sbin/rfkill")),
                   {QStringLiteral("unblock"), QStringLiteral("wlan")});
        return;
    }
    const QString prefix = m_task == StartingSupplicant ? tr("Cannot start Wi-Fi")
                                                       : tr("Cannot turn on Wi-Fi");
    if (detail.contains(QStringLiteral("rf-kill"), Qt::CaseInsensitive)
        || detail.contains(QStringLiteral("rfkill"), Qt::CaseInsensitive)) {
        setTask(Idle, tr("Wi-Fi is blocked by the radio switch (rfkill)."));
        refreshRadio();
    } else {
        setTask(Idle, tr("%1. %2").arg(prefix, detail));
    }
}

void NetworkBackend::setupFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    m_setupDeadline.stop();
    const auto errors = QString::fromLocal8Bit(m_setupProcess.readAllStandardError()).simplified();
    const auto output = QString::fromLocal8Bit(m_setupProcess.readAllStandardOutput()).simplified();
    if (!starting())
        return;
    if (exitCode != 0 || exitStatus != QProcess::NormalExit) {
        const auto detail = errors.isEmpty() ? output : errors;
        setupFailed(detail.isEmpty() ? tr("Exit code %1.").arg(exitCode) : detail);
        return;
    }
    if (m_task == UnblockingRadio) {
        refreshRadio();
        setTask(Idle, tr("Wi-Fi radio enabled."));
        scan();
        return;
    }
    if (m_task == BlockingRadio) {
        refreshRadio();
        m_accessPoints.clear();
        m_networks.clear();
        emit networksChanged();
        setTask(Idle, tr("Wi-Fi turned off."));
        return;
    }
    if (m_task == StartingInterface) {
        startSetup(StartingSupplicant, tr("Starting Wi-Fi…"),
                   findTool(QStringLiteral("wpa_supplicant"), QStringLiteral("/usr/sbin/wpa_supplicant")),
                   {QStringLiteral("-B"), QStringLiteral("-D"), QStringLiteral("nl80211"),
                    QStringLiteral("-i"), m_interface, QStringLiteral("-C"), controlDir});
        return;
    }
    if (request("PING").trimmed() != "PONG") {
        setupFailed(tr("The control socket did not respond."));
        return;
    }
    beginScan();
}

void NetworkBackend::beginScan()
{
    const auto reply = request("SCAN").trimmed();
    if (reply != "OK" && reply != "FAIL-BUSY") {
        setTask(Idle, tr("The adapter could not start a scan. Try again."));
        return;
    }
    setTask(Scanning, tr("Searching for networks…"));
}

void NetworkBackend::finishScan()
{
    const auto reply = request("SCAN_RESULTS");
    if (!reply.startsWith("bssid")) {
        setTask(Idle, tr("The scan results are unavailable. Try again."));
        return;
    }
    QHash<QByteArray, AccessPoint> bySsid;
    const auto rows = reply.split('\n');
    const QRegularExpression bssidPattern(QStringLiteral("^(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}$"));
    for (const auto &line : rows) {
        const auto fields = line.split('\t');
        if (fields.size() < 5)
            continue;
        const QString bssid = QString::fromLatin1(fields[0]);
        const auto flags = fields[3];
        const auto ssid = unescapeSsid(fields.mid(4).join('\t'));
        bool signalValid = false;
        const int signal = fields[2].toInt(&signalValid);
        const QString prettyName = displaySsid(ssid).trimmed();
        if (ssid.isEmpty() || ssid.size() > 32 || ssid.contains('\0') || prettyName.isEmpty()
            || !signalValid || !bssidPattern.match(bssid).hasMatch())
            continue;
        const bool secured = flags.contains("WPA") || flags.contains("WEP") || flags.contains("RSN")
                          || flags.contains("OWE") || flags.contains("SAE") || flags.contains("OSEN");
        const bool isWpa2 = flags.contains("[WPA2-PSK") || flags.contains("[RSN-PSK");
        const bool isWpa1 = flags.contains("[WPA-PSK");
        const bool supported = !secured || isWpa2 || isWpa1;
        const QString security = !secured ? QStringLiteral("Open")
                               : (isWpa2 ? QStringLiteral("WPA2")
                               : (isWpa1 ? QStringLiteral("WPA") : QStringLiteral("Unsupported")));
        const AccessPoint candidate{bssid, ssid, signal, secured, supported, security};
        auto existing = bySsid.find(ssid);
        if (existing == bySsid.end()) {
            bySsid.insert(ssid, candidate);
        } else if ((candidate.supported && !existing->supported)
                   || (candidate.supported == existing->supported && candidate.signal > existing->signal)) {
            *existing = candidate;
        }
    }
    QList<AccessPoint> found = bySsid.values();
    std::sort(found.begin(), found.end(), [](const AccessPoint &a, const AccessPoint &b) {
        return a.signal > b.signal;
    });
    m_accessPoints = found;
    m_networks.clear();
    for (const auto &ap : found) {
        QVariantMap row;
        row.insert(QStringLiteral("name"), displaySsid(ap.ssid));
        row.insert(QStringLiteral("bssid"), ap.bssid);
        row.insert(QStringLiteral("signal"), ap.signal);
        row.insert(QStringLiteral("secured"), ap.secured);
        row.insert(QStringLiteral("supported"), ap.supported);
        row.insert(QStringLiteral("security"), ap.security);
        m_networks.append(row);
    }
    emit networksChanged();
    setTask(Idle, found.isEmpty() ? tr("No networks found. Scan again.") : tr("Choose a Wi-Fi network."));
    if (m_connectedSsid.isEmpty() && m_networkId.isEmpty() && !m_userDisabled && !m_autoReconnectSuspended) {
        for (const auto &ap : found) {
            if (ap.supported && m_savedPsks.contains(ap.ssid)) {
                connectNetwork(ap.bssid, QString::fromLatin1(m_savedPsks.value(ap.ssid)));
                break;
            }
        }
    }
}

void NetworkBackend::connectNetwork(const QString &bssid, const QString &password)
{
    if (busy())
        return;
    const auto ap = std::find_if(m_accessPoints.cbegin(), m_accessPoints.cend(), [&bssid](const AccessPoint &item) {
        return item.bssid == bssid;
    });
    if (ap == m_accessPoints.cend() || !ap->supported)
        return;

    const auto phrase = password.toUtf8();
    const bool hexKey = QRegularExpression(QStringLiteral("^[0-9a-fA-F]{64}$")).match(password).hasMatch();
    const bool passphrase = QRegularExpression(QStringLiteral("^[ -~]{8,63}$")).match(password).hasMatch();
    if (ap->secured && !hexKey && !passphrase) {
        setTask(Idle, tr("Use 8–63 printable characters or a 64-digit hex key."));
        return;
    }
    if (m_userDisabled) {
        m_userDisabled = false;
        saveSavedNetworks();
    }
    m_autoReconnectSuspended = false;
    m_autoUnblockCount = 0;
    m_dhcpRetries = 0;
    const auto radio = wifiRadio(m_interface);
    if (radio.softBlocked && !radio.hardBlocked) {
        setConnmanWifiPowered(true);
        if (!radio.id.isEmpty())
            sysfsUnblockRadio(radio.id);
        refreshRadio();
    }
    if (request("PING").trimmed() != "PONG") {
        setTask(Idle, tr("Wi-Fi stopped. Scan again before connecting."));
        return;
    }
    const auto id = request("ADD_NETWORK").trimmed();
    bool validId = false;
    const int numericId = id.toInt(&validId);
    if (!validId || numericId < 0) {
        setTask(Idle, tr("Could not create a Wi-Fi profile. Try again."));
        return;
    }
    const auto set = [this, &id](const QByteArray &field, const QByteArray &value) {
        return ok(request("SET_NETWORK " + id + ' ' + field + ' ' + value));
    };
    const QByteArray pskValue = ap->secured ? (hexKey ? phrase : wpaKey(phrase, ap->ssid)) : QByteArray();
    const bool configured = set("ssid", ap->ssid.toHex()) && set("bssid", bssid.toLatin1())
                         && set("id_str", profileMarker)
                         && set("key_mgmt", ap->secured ? "WPA-PSK" : "NONE")
                         && (!ap->secured || (set("proto", "WPA RSN") && set("psk", pskValue)));
    if (!configured || !ok(request("SELECT_NETWORK " + id))) {
        request("REMOVE_NETWORK " + id);
        setTask(Idle, tr("Could not apply the Wi-Fi profile."));
        return;
    }
    m_pendingSsid = ap->ssid;
    m_pendingPsk = pskValue;
    stopDhcp();
    if (!m_networkId.isEmpty() && m_networkId != id)
        request("REMOVE_NETWORK " + m_networkId);
    m_networkId = id;
    setTask(Joining, tr("Connecting to %1…").arg(displaySsid(ap->ssid)));
}

void NetworkBackend::disconnectNetwork()
{
    m_autoReconnectSuspended = true;
    m_pendingSsid.clear();
    m_pendingPsk.clear();
    if (request("PING").trimmed() != "PONG")
        return;
    stopDhcp();
    request("DISCONNECT");
    if (!m_networkId.isEmpty())
        request("REMOVE_NETWORK " + m_networkId);
    m_networkId.clear();
    updateLink({}, {});
    setTask(Idle, tr("Disconnected. Choose a network to reconnect."));
}

void NetworkBackend::forgetNetwork(const QString &ssid)
{
    const QByteArray raw = ssid.toUtf8();
    if (m_savedPsks.remove(raw) > 0)
        saveSavedNetworks();
}

void NetworkBackend::loadSavedNetworks()
{
    m_savedPsks.clear();
    QJsonObject root = HomebrewStorage::loadJson(QStringLiteral("com.projectbavn.network"));
    if (root.isEmpty())
        root = HomebrewStorage::loadJson(QStringLiteral("com.homebrew.network"));
    m_userDisabled = root.value(QStringLiteral("wifiDisabled")).toBool(false);
    const QJsonObject nets = root.value(QStringLiteral("networks")).toObject();
    for (auto it = nets.constBegin(); it != nets.constEnd(); ++it) {
        const QByteArray ssidBytes = QByteArray::fromHex(it.key().toLatin1());
        const QByteArray pskHex = it.value().toString().toLatin1();
        if (!ssidBytes.isEmpty())
            m_savedPsks.insert(ssidBytes, pskHex);
    }
}

void NetworkBackend::saveSavedNetworks() const
{
    QJsonObject nets;
    for (auto it = m_savedPsks.constBegin(); it != m_savedPsks.constEnd(); ++it)
        nets.insert(QString::fromLatin1(it.key().toHex()), QString::fromLatin1(it.value()));
    QJsonObject root;
    root.insert(QStringLiteral("networks"), nets);
    root.insert(QStringLiteral("wifiDisabled"), m_userDisabled);
    HomebrewStorage::saveJson(QStringLiteral("com.projectbavn.network"), root, true);
}

bool NetworkBackend::startDhcp()
{
    if (m_interface.isEmpty())
        return false;
    if (dhcpPid(m_interface))
        return true;
    return QProcess::startDetached(findTool(QStringLiteral("udhcpc"), QStringLiteral("/sbin/udhcpc")),
                                   {QStringLiteral("-f"), QStringLiteral("-R"),
                                    QStringLiteral("-i"), m_interface, QStringLiteral("-p"), dhcpPidFile,
                                    QStringLiteral("-s"), QStringLiteral("/usr/share/udhcpc/default.script")});
}

void NetworkBackend::stopDhcp()
{
    const auto pid = dhcpPid(m_interface);
    m_retiringDhcpPid = pid > 0 && kill(pid, SIGTERM) == 0 ? pid : 0;
}

void NetworkBackend::refresh()
{
    if (starting())
        return;
    refreshRadio();
    const auto reply = request("STATUS");
    if (reply.isEmpty()) {
        if (!m_autoStarted || ++m_missedStatusCount >= 3) {
            if (!m_connectedSsid.isEmpty())
                stopDhcp();
            m_networkId.clear();
            updateLink({}, {});
            if (busy())
                setTask(Idle, tr("Wi-Fi became unavailable."));
            maybeScanAutomatically();
        }
        return;
    }
    m_missedStatusCount = 0;
    QHash<QByteArray, QByteArray> fields;
    for (const auto &line : reply.split('\n')) {
        const int split = line.indexOf('=');
        if (split > 0)
            fields.insert(line.left(split), line.mid(split + 1));
    }
    const auto state = fields.value("wpa_state");
    if (m_networkId.isEmpty() && state == "COMPLETED" && fields.value("id_str") == "medianav-network")
        m_networkId = fields.value("id");
    const auto address = state == "COMPLETED" ? ipv4(m_interface) : QString();
    if (!address.isEmpty())
        m_dhcpRetries = 0;
    if (state == "COMPLETED") {
        m_reassociationGrace.invalidate();
    } else if (!m_connectedSsid.isEmpty()) {
        stopDhcp();
        m_dhcpRetries = 0;
        m_reassociationGrace.start();
    }
    updateLink(state == "COMPLETED" ? displaySsid(unescapeSsid(fields.value("ssid"))) : QString(),
               address);

    if (m_task == Idle && state == "COMPLETED") {
        if (!address.isEmpty()) {
            const QString connectedText = tr("Connected to %1.").arg(m_connectedSsid);
            if (m_status != connectedText)
                setTask(Idle, connectedText);
        } else if (!m_connectedSsid.isEmpty() && dhcpPid(m_interface) == 0 && m_dhcpRetries < 1) {
            ++m_dhcpRetries;
            stopDhcp();
            setTask(Addressing, tr("Requesting IP address…"));
            return;
        }
    }

    if (m_task == Idle && state != "COMPLETED") {
        if (!m_networkId.isEmpty() && m_reassociationGrace.isValid() && m_reassociationGrace.elapsed() >= 30000) {
            request("REMOVE_NETWORK " + m_networkId);
            m_networkId.clear();
            m_reassociationGrace.invalidate();
        }
        if (m_networkId.isEmpty())
            maybeScanAutomatically();
    }

    if (m_task == Scanning) {
        if ((m_elapsed.elapsed() >= 4200 && state != "SCANNING") || m_elapsed.elapsed() >= 10000)
            finishScan();
    } else if (m_task == Joining) {
        if (state == "COMPLETED" && fields.value("id") == m_networkId) {
            if (!m_pendingSsid.isEmpty()) {
                m_savedPsks.insert(m_pendingSsid, m_pendingPsk);
                saveSavedNetworks();
                m_pendingSsid.clear();
                m_pendingPsk.clear();
            }
            if (m_retiringDhcpPid > 0 && dhcpPid(m_interface) == m_retiringDhcpPid) {
                if (m_elapsed.elapsed() > 25000)
                    setTask(Idle, tr("Wi-Fi is connected, but the previous DHCP session is still closing."));
                return;
            }
            if (!startDhcp()) {
                setTask(Idle, tr("Wi-Fi is connected, but DHCP could not start."));
                return;
            }
            setTask(Addressing, tr("Connected. Getting an IP address…"));
        } else if (m_elapsed.elapsed() > 25000) {
            request("REMOVE_NETWORK " + m_networkId);
            m_networkId.clear();
            m_pendingSsid.clear();
            m_pendingPsk.clear();
            m_autoScanCooldown.start();
            setTask(Idle, tr("Could not join. Check the password or signal."));
        }
    } else if (m_task == Addressing) {
        if (!address.isEmpty()) {
            setTask(Idle, tr("Connected to %1.").arg(m_connectedSsid));
        } else {
            if (m_retiringDhcpPid > 0 && dhcpPid(m_interface) != m_retiringDhcpPid)
                m_retiringDhcpPid = 0;
            if (m_retiringDhcpPid == 0 && dhcpPid(m_interface) == 0) {
                QFile::remove(dhcpPidFile);
                if (!startDhcp()) {
                    setTask(Idle, tr("Wi-Fi is connected, but DHCP could not start."));
                    return;
                }
            }
            if (m_elapsed.elapsed() > 24000)
                setTask(Idle, tr("Wi-Fi is connected, but no IP address was assigned."));
        }
    }
}

void NetworkBackend::updateLink(const QString &ssid, const QString &address)
{
    if (m_connectedSsid == ssid && m_address == address)
        return;
    m_connectedSsid = ssid;
    m_address = address;
    emit linkChanged();
}

void NetworkBackend::setTask(Task task, const QString &status)
{
    m_task = task;
    m_status = status;
    m_elapsed.restart();
    emit statusChanged();
}
