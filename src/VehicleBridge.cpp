#include "VehicleBridge.h"

#include <dlfcn.h>
#include <stdint.h>

namespace {

typedef uint32_t dbus_bool_t;
typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;

typedef enum {
    DBUS_BUS_SESSION = 0,
    DBUS_BUS_SYSTEM = 1
} DBusBusType;

struct DBusError {
    const char *name;
    const char *message;
    unsigned int dummy1 : 1;
    unsigned int dummy2 : 1;
    unsigned int dummy3 : 1;
    unsigned int dummy4 : 1;
    unsigned int dummy5 : 1;
    void *padding1;
};

static constexpr int DBUS_TYPE_INT16 = 'n';
static constexpr int DBUS_TYPE_INT32 = 'i';
static constexpr int DBUS_TYPE_INVALID = '\0';

static const char *kVehicleService = "com.lge.car.vehicle";
static const char *kPathInfo = "/info";
static const char *kIfaceInfo = "com.lge.car.vehicle.info";
static const char *kPathSystem = "/system";
static const char *kIfaceSystem = "com.lge.car.vehicle.system";
static const char *kPathEco2 = "/drivingeco2";
static const char *kIfaceEco2 = "com.lge.car.vehicle.drivingeco2";
static const char *kPathHvac = "/hvac";
static const char *kIfaceHvac = "com.lge.car.vehicle.hvac";
static const char *kPathAdas = "/adas";
static const char *kIfaceAdas = "com.lge.car.vehicle.adas";

} // namespace

struct VehicleBridge::DbusApi {
    void (*error_init)(DBusError *);
    void (*error_free)(DBusError *);
    dbus_bool_t (*error_is_set)(const DBusError *);
    DBusConnection *(*bus_get)(DBusBusType, DBusError *);
    DBusMessage *(*message_new_method_call)(const char *, const char *, const char *, const char *);
    dbus_bool_t (*message_append_args)(DBusMessage *, int, ...);
    DBusMessage *(*connection_send_with_reply_and_block)(DBusConnection *, DBusMessage *, int, DBusError *);
    dbus_bool_t (*message_get_args)(DBusMessage *, DBusError *, int, ...);
    void (*message_unref)(DBusMessage *);
};

VehicleBridge::VehicleBridge(QObject *parent)
    : QObject(parent)
{
    m_snapshot.insert(QStringLiteral("connected"), false);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &VehicleBridge::pollNow);
    pollNow();
    m_timer.start();
}

VehicleBridge::~VehicleBridge()
{
    m_timer.stop();
    delete m_api;
    m_api = nullptr;
    if (m_lib) {
        dlclose(m_lib);
        m_lib = nullptr;
    }
}

bool VehicleBridge::ensureDbus()
{
    if (m_conn && m_api)
        return true;

    if (!m_lib) {
        m_lib = dlopen("libdbus-1.so.3", RTLD_LAZY);
        if (!m_lib)
            m_lib = dlopen("libdbus-1.so", RTLD_LAZY);
        if (!m_lib)
            return false;
    }

    if (!m_api) {
        m_api = new DbusApi;
        m_api->error_init = reinterpret_cast<void (*)(DBusError *)>(dlsym(m_lib, "dbus_error_init"));
        m_api->error_free = reinterpret_cast<void (*)(DBusError *)>(dlsym(m_lib, "dbus_error_free"));
        m_api->error_is_set = reinterpret_cast<dbus_bool_t (*)(const DBusError *)>(dlsym(m_lib, "dbus_error_is_set"));
        m_api->bus_get = reinterpret_cast<DBusConnection *(*)(DBusBusType, DBusError *)>(dlsym(m_lib, "dbus_bus_get"));
        m_api->message_new_method_call = reinterpret_cast<DBusMessage *(*)(const char *, const char *, const char *, const char *)>(
            dlsym(m_lib, "dbus_message_new_method_call"));
        m_api->message_append_args = reinterpret_cast<dbus_bool_t (*)(DBusMessage *, int, ...)>(
            dlsym(m_lib, "dbus_message_append_args"));
        m_api->connection_send_with_reply_and_block = reinterpret_cast<DBusMessage *(*)(DBusConnection *, DBusMessage *, int, DBusError *)>(
            dlsym(m_lib, "dbus_connection_send_with_reply_and_block"));
        m_api->message_get_args = reinterpret_cast<dbus_bool_t (*)(DBusMessage *, DBusError *, int, ...)>(
            dlsym(m_lib, "dbus_message_get_args"));
        m_api->message_unref = reinterpret_cast<void (*)(DBusMessage *)>(dlsym(m_lib, "dbus_message_unref"));

        if (!m_api->error_init || !m_api->error_free || !m_api->error_is_set ||
            !m_api->bus_get || !m_api->message_new_method_call ||
            !m_api->message_append_args || !m_api->connection_send_with_reply_and_block ||
            !m_api->message_get_args || !m_api->message_unref) {
            delete m_api;
            m_api = nullptr;
            return false;
        }
    }

    if (!m_conn) {
        DBusError err;
        m_api->error_init(&err);
        m_conn = m_api->bus_get(DBUS_BUS_SYSTEM, &err);
        if (m_api->error_is_set(&err)) {
            m_api->error_free(&err);
            m_conn = nullptr;
            return false;
        }
        m_api->error_free(&err);
    }

    return m_conn != nullptr;
}

int VehicleBridge::getInt16Prop(const char *path, const char *iface, qint16 propId, bool *ok)
{
    if (ok)
        *ok = false;
    if (!ensureDbus())
        return -1;

    DBusMessage *msg = m_api->message_new_method_call(kVehicleService, path, iface, "get");
    if (!msg)
        return -1;

    int16_t id = propId;
    if (!m_api->message_append_args(msg, DBUS_TYPE_INT16, &id, DBUS_TYPE_INVALID)) {
        m_api->message_unref(msg);
        return -1;
    }

    DBusError err;
    m_api->error_init(&err);
    DBusMessage *reply = m_api->connection_send_with_reply_and_block(
        static_cast<DBusConnection *>(m_conn), msg, 150, &err);
    m_api->message_unref(msg);

    if (m_api->error_is_set(&err) || !reply) {
        m_api->error_free(&err);
        if (reply)
            m_api->message_unref(reply);
        return -1;
    }
    m_api->error_free(&err);

    int32_t outVal = -1;
    DBusError rerr;
    m_api->error_init(&rerr);
    const dbus_bool_t parsed = m_api->message_get_args(reply, &rerr, DBUS_TYPE_INT32, &outVal, DBUS_TYPE_INVALID);
    m_api->error_free(&rerr);
    m_api->message_unref(reply);

    if (!parsed)
        return -1;
    if (ok)
        *ok = true;
    return static_cast<int>(outVal);
}

void VehicleBridge::pollNow()
{
    ++m_ticks;
    // If the vehicle bus is not available (e.g. QEMU without MICOM), retry every 5s.
    if (!m_busReady && (m_ticks > 1) && ((m_ticks % 5) != 0))
        return;

    bool anyOk = false;
    bool ok = false;
    QJsonObject next;

    // /info
    const int speedRaw = getInt16Prop(kPathInfo, kIfaceInfo, 1, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("speedKmh"), (ok && speedRaw >= 0) ? (speedRaw / 100.0) : -1.0);

    const int safetyRaw = getInt16Prop(kPathInfo, kIfaceInfo, 2, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("drivingRestricted"), ok && safetyRaw == 1);

    // /system
    const int powerRaw = getInt16Prop(kPathSystem, kIfaceSystem, 1, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("powerState"), ok ? powerRaw : -1);

    const int illumRaw = getInt16Prop(kPathSystem, kIfaceSystem, 7, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("illumination"), ok && illumRaw == 1);

    const int ignRaw = getInt16Prop(kPathSystem, kIfaceSystem, 8, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("ignition"), ok && ignRaw == 1);

    const int rearRaw = getInt16Prop(kPathSystem, kIfaceSystem, 9, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("reargear"), ok && rearRaw == 1);

    const int auxRaw = getInt16Prop(kPathSystem, kIfaceSystem, 10, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("auxConnected"), ok && auxRaw == 1);

    const int tempWarnRaw = getInt16Prop(kPathSystem, kIfaceSystem, 11, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("tempWarning"), ok ? tempWarnRaw : 0);

    const int voltWarnRaw = getInt16Prop(kPathSystem, kIfaceSystem, 12, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("voltageWarning"), ok ? voltWarnRaw : 0);

    const int micomRaw = getInt16Prop(kPathSystem, kIfaceSystem, 16, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("micomReady"), ok && micomRaw == 1);

    const int dispModeRaw = getInt16Prop(kPathSystem, kIfaceSystem, 19, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("displayMode"), ok ? dispModeRaw : 0);

    const int brightRaw = getInt16Prop(kPathSystem, kIfaceSystem, 20, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("lcdBrightness"), ok ? brightRaw : 1);

    const int mapDispRaw = getInt16Prop(kPathSystem, kIfaceSystem, 21, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("nightMode"), ok && mapDispRaw == 1);

    // /drivingeco2
    const int ecoStateRaw = getInt16Prop(kPathEco2, kIfaceEco2, 1, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("ecoState"), ok ? ecoStateRaw : 0);

    const int unitConsRaw = getInt16Prop(kPathEco2, kIfaceEco2, 4, &ok);
    anyOk |= ok;
    const int unitCons = ok ? unitConsRaw : 0;
    next.insert(QStringLiteral("unitConsumption"), unitCons);

    const int unitDistRaw = getInt16Prop(kPathEco2, kIfaceEco2, 5, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("unitDistance"), ok ? unitDistRaw : 0);

    const int avgConsRaw = getInt16Prop(kPathEco2, kIfaceEco2, 6, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("avgConsumption"), (ok && avgConsRaw >= 0 && avgConsRaw < 0x3FF) ? (avgConsRaw / 10.0) : -1.0);

    const int tripDistRaw = getInt16Prop(kPathEco2, kIfaceEco2, 7, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("tripDistance"), (ok && tripDistRaw >= 0 && tripDistRaw < 0x1FFFF) ? (tripDistRaw / 10.0) : -1.0);

    const int tripConsRaw = getInt16Prop(kPathEco2, kIfaceEco2, 8, &ok);
    anyOk |= ok;
    double tripCons = -1.0;
    if (ok && tripConsRaw >= 0 && tripConsRaw < 0x7FFF)
        tripCons = (unitCons >= 4) ? static_cast<double>(tripConsRaw) : (tripConsRaw / 10.0);
    next.insert(QStringLiteral("tripConsumption"), tripCons);

    const int avgSpeedRaw = getInt16Prop(kPathEco2, kIfaceEco2, 9, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("avgSpeed"), (ok && avgSpeedRaw >= 0 && avgSpeedRaw < 0xFFF) ? (avgSpeedRaw / 10.0) : -1.0);

    const int tripTimeRaw = getInt16Prop(kPathEco2, kIfaceEco2, 10, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("tripTimeSec"), (ok && tripTimeRaw >= 0) ? tripTimeRaw : -1);

    const int ecoDistRaw = getInt16Prop(kPathEco2, kIfaceEco2, 11, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("ecoDistanceKm"), (ok && ecoDistRaw >= 0) ? (ecoDistRaw / 10.0) : -1.0);

    const int gsiRaw = getInt16Prop(kPathEco2, kIfaceEco2, 12, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("gsiScore"), (ok && gsiRaw >= 0 && gsiRaw <= 100) ? gsiRaw : -1);

    const int accelRaw = getInt16Prop(kPathEco2, kIfaceEco2, 13, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("accelScore"), (ok && accelRaw >= 0 && accelRaw <= 100) ? accelRaw : -1);

    const int anticRaw = getInt16Prop(kPathEco2, kIfaceEco2, 14, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("anticipationScore"), (ok && anticRaw >= 0 && anticRaw <= 100) ? anticRaw : -1);

    const int globalRaw = getInt16Prop(kPathEco2, kIfaceEco2, 15, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("globalScore"), (ok && globalRaw >= 0 && globalRaw <= 100) ? globalRaw : -1);

    // /hvac
    const int extTempRaw = getInt16Prop(kPathHvac, kIfaceHvac, 1, &ok);
    anyOk |= ok;
    const bool extValid = ok && extTempRaw >= 0 && extTempRaw < 0xFF;
    next.insert(QStringLiteral("extTempValid"), extValid);
    next.insert(QStringLiteral("extTempC"), extValid ? (extTempRaw - 40) : 0);

    const int defrostRaw = getInt16Prop(kPathHvac, kIfaceHvac, 3, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("hvacRearDefrost"), ok ? defrostRaw : 0);

    const int hvacModeRaw = getInt16Prop(kPathHvac, kIfaceHvac, 4, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("hvacMode"), ok ? hvacModeRaw : 0);

    const int hvacEcoRaw = getInt16Prop(kPathHvac, kIfaceHvac, 8, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("hvacEco"), ok ? hvacEcoRaw : 0);

    const int hvacBlowerRaw = getInt16Prop(kPathHvac, kIfaceHvac, 9, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("hvacBlower"), ok ? hvacBlowerRaw : 0);

    // /adas
    const int rvcStateRaw = getInt16Prop(kPathAdas, kIfaceAdas, 1, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("rvcActive"), ok && rvcStateRaw == 1);

    const int rvcActRaw = getInt16Prop(kPathAdas, kIfaceAdas, 3, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("rvcEnabled"), ok && rvcActRaw == 1);

    const int tailgateRaw = getInt16Prop(kPathAdas, kIfaceAdas, 7, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("tailgate"), ok ? tailgateRaw : 0);

    const int upaStateRaw = getInt16Prop(kPathAdas, kIfaceAdas, 10, &ok);
    anyOk |= ok;
    next.insert(QStringLiteral("upaActive"), ok && upaStateRaw == 1);

    m_busReady = anyOk;
    next.insert(QStringLiteral("connected"), m_busReady);
    m_snapshot = next;
}
