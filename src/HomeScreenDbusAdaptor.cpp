#include "HomeScreenDbusAdaptor.h"

#include <QDebug>
#include <QThread>
#include <QTimer>
#include <dlfcn.h>
#include <stdint.h>
#include <unistd.h>

namespace {

typedef uint32_t dbus_bool_t;
typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;

typedef enum {
    DBUS_BUS_SESSION = 0,
    DBUS_BUS_SYSTEM = 1
} DBusBusType;

typedef enum {
    DBUS_HANDLER_RESULT_HANDLED = 0,
    DBUS_HANDLER_RESULT_NOT_YET_HANDLED = 1
} DBusHandlerResult;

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

static constexpr int DBUS_TYPE_BOOLEAN = 'b';
static constexpr int DBUS_TYPE_UINT32 = 'u';
static constexpr int DBUS_TYPE_STRING = 's';
static constexpr int DBUS_TYPE_INVALID = '\0';
static constexpr unsigned int DBUS_NAME_FLAG_REPLACE_EXISTING = 2;

static const char *kServiceName = "com.lge.bavn.homescreen";
static const char *kObjectPath = "/com/lge/bavn/homescreen";
static const char *kInterfaceName = "com.lge.bavn.homescreen";
static const char *kIntrospectInterface = "org.freedesktop.DBus.Introspectable";
static const char *kIntrospectXml =
    "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\"\n"
    " \"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
    "<node>\n"
    "  <interface name=\"com.lge.bavn.homescreen\">\n"
    "    <signal name=\"sendDarkMode\">\n"
    "      <arg direction=\"out\" type=\"b\" name=\"is_dark\"/>\n"
    "    </signal>\n"
    "    <signal name=\"notifyCurrentScreenChanged\">\n"
    "      <arg direction=\"out\" type=\"u\" name=\"screen_id\"/>\n"
    "    </signal>\n"
    "    <method name=\"SetAudioSource\">\n"
    "      <arg direction=\"out\" type=\"b\"/>\n"
    "      <arg direction=\"in\" type=\"b\" name=\"isEnable\"/>\n"
    "      <arg direction=\"in\" type=\"s\" name=\"source_audio\"/>\n"
    "      <arg direction=\"in\" type=\"s\" name=\"name_played\"/>\n"
    "    </method>\n"
    "    <method name=\"getDarkStatus\">\n"
    "      <arg direction=\"out\" type=\"b\"/>\n"
    "    </method>\n"
    "  </interface>\n"
    "  <interface name=\"org.freedesktop.DBus.Introspectable\">\n"
    "    <method name=\"Introspect\">\n"
    "      <arg name=\"data\" type=\"s\" direction=\"out\"/>\n"
    "    </method>\n"
    "  </interface>\n"
    "</node>\n";

struct LibDbus {
    void *handle = nullptr;
    void (*error_init)(DBusError *) = nullptr;
    dbus_bool_t (*error_is_set)(const DBusError *) = nullptr;
    void (*error_free)(DBusError *) = nullptr;
    DBusConnection *(*bus_get)(DBusBusType, DBusError *) = nullptr;
    int (*bus_request_name)(DBusConnection *, const char *, unsigned int, DBusError *) = nullptr;
    dbus_bool_t (*connection_add_filter)(DBusConnection *, DBusHandlerResult (*)(DBusConnection *, DBusMessage *, void *), void *, void (*)(void *)) = nullptr;
    dbus_bool_t (*connection_read_write_dispatch)(DBusConnection *, int) = nullptr;
    dbus_bool_t (*connection_send)(DBusConnection *, DBusMessage *, uint32_t *) = nullptr;
    void (*connection_flush)(DBusConnection *) = nullptr;
    dbus_bool_t (*message_is_method_call)(DBusMessage *, const char *, const char *) = nullptr;
    const char *(*message_get_path)(DBusMessage *) = nullptr;
    DBusMessage *(*message_new_method_call)(const char *, const char *, const char *, const char *) = nullptr;
    DBusMessage *(*message_new_method_return)(DBusMessage *) = nullptr;
    DBusMessage *(*message_new_signal)(const char *, const char *, const char *) = nullptr;
    DBusMessage *(*connection_send_with_reply_and_block)(DBusConnection *, DBusMessage *, int, DBusError *) = nullptr;
    dbus_bool_t (*message_append_args)(DBusMessage *, int, ...) = nullptr;
    dbus_bool_t (*message_get_args)(DBusMessage *, DBusError *, int, ...) = nullptr;
    void (*message_unref)(DBusMessage *) = nullptr;

    template <typename T>
    static bool loadSym(void *h, T &fn, const char *name)
    {
        fn = reinterpret_cast<T>(dlsym(h, name));
        if (!fn)
            qWarning() << "[HomeScreenDbus] missing symbol:" << name;
        return fn != nullptr;
    }

    bool load()
    {
        if (handle)
            return true;
        handle = dlopen("libdbus-1.so.3", RTLD_LAZY);
        if (!handle)
            handle = dlopen("libdbus-1.so", RTLD_LAZY);
        if (!handle) {
            qWarning() << "[HomeScreenDbus] dlopen libdbus-1 failed:" << dlerror();
            return false;
        }
        return loadSym(handle, error_init, "dbus_error_init")
            && loadSym(handle, error_is_set, "dbus_error_is_set")
            && loadSym(handle, error_free, "dbus_error_free")
            && loadSym(handle, bus_get, "dbus_bus_get")
            && loadSym(handle, bus_request_name, "dbus_bus_request_name")
            && loadSym(handle, connection_add_filter, "dbus_connection_add_filter")
            && loadSym(handle, connection_read_write_dispatch, "dbus_connection_read_write_dispatch")
            && loadSym(handle, connection_send, "dbus_connection_send")
            && loadSym(handle, connection_flush, "dbus_connection_flush")
            && loadSym(handle, message_is_method_call, "dbus_message_is_method_call")
            && loadSym(handle, message_get_path, "dbus_message_get_path")
            && sym_method_call_ready();
    }

    bool sym_method_call_ready()
    {
        return loadSym(handle, message_new_method_call, "dbus_message_new_method_call")
            && loadSym(handle, message_new_method_return, "dbus_message_new_method_return")
            && loadSym(handle, message_new_signal, "dbus_message_new_signal")
            && loadSym(handle, connection_send_with_reply_and_block, "dbus_connection_send_with_reply_and_block")
            && loadSym(handle, message_append_args, "dbus_message_append_args")
            && loadSym(handle, message_get_args, "dbus_message_get_args")
            && loadSym(handle, message_unref, "dbus_message_unref");
    }
};

} // namespace

class HomeScreenDbusThread : public QThread
{
public:
    explicit HomeScreenDbusThread(HomeScreenDbusService *service)
        : QThread(service)
        , m_service(service)
        , m_conn(nullptr)
        , m_stop(false)
    {
    }

    bool startAndRegister()
    {
        if (!m_dbus.load())
            return false;

        DBusError err;
        m_dbus.error_init(&err);
        m_conn = m_dbus.bus_get(DBUS_BUS_SESSION, &err);
        if (m_dbus.error_is_set(&err) || !m_conn) {
            qWarning() << "[HomeScreenDbus] dbus_bus_get failed:" << (err.message ? err.message : "unknown");
            m_dbus.error_free(&err);
            return false;
        }

        m_dbus.bus_request_name(m_conn, kServiceName, DBUS_NAME_FLAG_REPLACE_EXISTING, &err);
        if (m_dbus.error_is_set(&err)) {
            qWarning() << "[HomeScreenDbus] request_name warning:" << (err.message ? err.message : "unknown");
            m_dbus.error_free(&err);
        }

        m_dbus.connection_add_filter(m_conn, &HomeScreenDbusThread::messageFilter, this, nullptr);
        start();
        return true;
    }

    void requestStop()
    {
        m_stop = true;
    }

    void emitSendDarkMode(bool isDark)
    {
        if (!m_conn || !m_dbus.handle)
            return;
        DBusMessage *sig = m_dbus.message_new_signal(kObjectPath, kInterfaceName, "sendDarkMode");
        if (!sig)
            return;
        dbus_bool_t val = isDark ? 1 : 0;
        m_dbus.message_append_args(sig, DBUS_TYPE_BOOLEAN, &val, DBUS_TYPE_INVALID);
        m_dbus.connection_send(m_conn, sig, nullptr);
        m_dbus.connection_flush(m_conn);
        m_dbus.message_unref(sig);
    }

protected:
    void run() override
    {
        while (!m_stop && m_conn) {
            if (!m_dbus.connection_read_write_dispatch(m_conn, 100))
                break;
        }
    }

private:
    static DBusHandlerResult messageFilter(DBusConnection *conn, DBusMessage *msg, void *userData)
    {
        HomeScreenDbusThread *self = static_cast<HomeScreenDbusThread *>(userData);
        if (!self || !msg)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;

        const char *path = self->m_dbus.message_get_path(msg);
        if (!path || strcmp(path, kObjectPath) != 0)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;

        if (self->m_dbus.message_is_method_call(msg, kInterfaceName, "getDarkStatus")) {
            DBusMessage *reply = self->m_dbus.message_new_method_return(msg);
            if (reply) {
                dbus_bool_t val = self->m_service->darkMode() ? 1 : 0;
                self->m_dbus.message_append_args(reply, DBUS_TYPE_BOOLEAN, &val, DBUS_TYPE_INVALID);
                self->m_dbus.connection_send(conn, reply, nullptr);
                self->m_dbus.connection_flush(conn);
                self->m_dbus.message_unref(reply);
            }
            return DBUS_HANDLER_RESULT_HANDLED;
        }

        if (self->m_dbus.message_is_method_call(msg, kInterfaceName, "SetAudioSource")) {
            dbus_bool_t enabled = 0;
            const char *source = "";
            const char *name = "";
            DBusError err;
            self->m_dbus.error_init(&err);
            if (self->m_dbus.message_get_args(msg, &err,
                                              DBUS_TYPE_BOOLEAN, &enabled,
                                              DBUS_TYPE_STRING, &source,
                                              DBUS_TYPE_STRING, &name,
                                              DBUS_TYPE_INVALID)) {
                self->m_service->handleAudioSourceFromBus(
                    enabled != 0,
                    QString::fromUtf8(source ? source : ""),
                    QString::fromUtf8(name ? name : ""));
            } else {
                self->m_dbus.error_free(&err);
            }
            DBusMessage *reply = self->m_dbus.message_new_method_return(msg);
            if (reply) {
                dbus_bool_t ok = 1;
                self->m_dbus.message_append_args(reply, DBUS_TYPE_BOOLEAN, &ok, DBUS_TYPE_INVALID);
                self->m_dbus.connection_send(conn, reply, nullptr);
                self->m_dbus.connection_flush(conn);
                self->m_dbus.message_unref(reply);
            }
            return DBUS_HANDLER_RESULT_HANDLED;
        }

        if (self->m_dbus.message_is_method_call(msg, kIntrospectInterface, "Introspect")) {
            DBusMessage *reply = self->m_dbus.message_new_method_return(msg);
            if (reply) {
                const char *xml = kIntrospectXml;
                self->m_dbus.message_append_args(reply, DBUS_TYPE_STRING, &xml, DBUS_TYPE_INVALID);
                self->m_dbus.connection_send(conn, reply, nullptr);
                self->m_dbus.connection_flush(conn);
                self->m_dbus.message_unref(reply);
            }
            return DBUS_HANDLER_RESULT_HANDLED;
        }

        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    HomeScreenDbusService *m_service;
    LibDbus m_dbus;
    DBusConnection *m_conn;
    volatile bool m_stop;
};

HomeScreenDbusService::HomeScreenDbusService(QObject *parent)
    : QObject(parent)
    , m_darkMode(false)
    , m_audioEnabled(false)
    , m_registered(false)
    , m_thread(nullptr)
{
}

HomeScreenDbusService::~HomeScreenDbusService()
{
    if (m_thread) {
        m_thread->requestStop();
        m_thread->wait(500);
    }
}

bool HomeScreenDbusService::registerOnBus()
{
    if (m_registered)
        return true;

    m_thread = new HomeScreenDbusThread(this);
    if (!m_thread->startAndRegister())
        return false;

    m_registered = true;
    qDebug() << "[HomeScreenDbus] Registered com.lge.bavn.homescreen on session bus";
    return true;
}

bool HomeScreenDbusService::registerWithAppManager()
{
    LibDbus dbus;
    if (!dbus.load())
        return false;

    DBusError err;
    dbus.error_init(&err);
    DBusConnection *sys = dbus.bus_get(DBUS_BUS_SYSTEM, &err);
    if (dbus.error_is_set(&err) || !sys) {
        dbus.error_free(&err);
        return false;
    }

    DBusMessage *msg = dbus.message_new_method_call(
        "com.lge.AppManager",
        "/com/lge/AppManager",
        "com.lge.AppManager",
        "registerAppProcess");
    if (!msg)
        return false;

    const char *appId = kServiceName;
    uint32_t pid = static_cast<uint32_t>(getpid());
    dbus.message_append_args(msg,
                             DBUS_TYPE_STRING, &appId,
                             DBUS_TYPE_UINT32, &pid,
                             DBUS_TYPE_INVALID);
    dbus.error_init(&err);
    DBusMessage *reply = dbus.connection_send_with_reply_and_block(sys, msg, 1500, &err);
    dbus.message_unref(msg);
    if (dbus.error_is_set(&err) || !reply) {
        if (dbus.error_is_set(&err)) {
            qDebug() << "[HomeScreenDbus] registerAppProcess waiting for AppManager:" << (err.message ? err.message : "");
            dbus.error_free(&err);
        }
        return false;
    }
    dbus.message_unref(reply);
    qDebug() << "[HomeScreenDbus] Registered pid" << pid << "with AppManager as" << appId;
    return true;
}

bool HomeScreenDbusService::darkMode() const
{
    QMutexLocker locker(&m_mutex);
    return m_darkMode;
}

void HomeScreenDbusService::setDarkMode(bool darkMode)
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_darkMode == darkMode)
            return;
        m_darkMode = darkMode;
    }
    if (m_thread)
        m_thread->emitSendDarkMode(darkMode);
    emit sendDarkMode(darkMode);
}

bool HomeScreenDbusService::audioEnabled() const
{
    QMutexLocker locker(&m_mutex);
    return m_audioEnabled;
}

QString HomeScreenDbusService::audioSource() const
{
    QMutexLocker locker(&m_mutex);
    return m_audioSource;
}

QString HomeScreenDbusService::audioName() const
{
    QMutexLocker locker(&m_mutex);
    return m_audioName;
}

void HomeScreenDbusService::handleAudioSourceFromBus(bool isEnable, const QString &source, const QString &name)
{
    {
        QMutexLocker locker(&m_mutex);
        m_audioEnabled = isEnable;
        m_audioSource = source;
        m_audioName = name;
    }
    emit audioSourceChanged(isEnable, source, name);
}
