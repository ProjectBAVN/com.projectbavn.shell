#include <QByteArray>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QObject>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <syslog.h>

#include "HomeScreenDbusAdaptor.h"
#include "MapsBackend.h"
#include "NetworkBackend.h"
#include "ShellBackend.h"
#include "StatusBarBackend.h"
#include "leopard/LafCore.hpp"
#include "leopard/LafMessage.hpp"
#include "leopard/Window.hpp"

namespace {

constexpr unsigned int kDefaultSurfaceId = 1509000;
constexpr unsigned int kHomeScreenSurfaceId = 100000;
constexpr unsigned int kStatusBarSurfaceId = 800000;

leopard::Window *window = 0;
QQmlApplicationEngine *qmlEngine = 0;
unsigned long long lastRequestId = 0;

bool isRunningAsStatusBar()
{
    if (QCoreApplication::arguments().contains(QStringLiteral("--statusbar")))
        return true;
    const QString exePath = QCoreApplication::applicationFilePath();
    return exePath.endsWith(QStringLiteral("/StatusBar"))
        || exePath.contains(QStringLiteral("com.lge.bavn.statusbar"));
}

bool isRunningAsHomeScreen()
{
    if (isRunningAsStatusBar())
        return false;
    if (qEnvironmentVariableIsSet("PROJECTBAVN_AS_HOMESCREEN"))
        return true;
    const QString exePath = QCoreApplication::applicationFilePath();
    return exePath.endsWith(QStringLiteral("/HomeScreen"))
        || exePath.contains(QStringLiteral("com.lge.bavn.homescreen"));
}

unsigned int activeSurfaceId()
{
    if (isRunningAsStatusBar())
        return kStatusBarSurfaceId;
    return isRunningAsHomeScreen() ? kHomeScreenSurfaceId : kDefaultSurfaceId;
}

void setQuickWindowVisible(bool visible)
{
    if (!qmlEngine)
        return;
    for (QObject *obj : qmlEngine->rootObjects()) {
        if (QQuickWindow *qw = qobject_cast<QQuickWindow *>(obj)) {
            if (visible) {
                qw->show();
                qw->raise();
            } else {
                qw->hide();
            }
        }
    }
}

void hideSurface(unsigned long long requestId)
{
    setQuickWindowVisible(false);
    if (window)
        window->requestHide(requestId ? requestId : lastRequestId);
}

class MapsImageProvider : public QQuickImageProvider
{
public:
    explicit MapsImageProvider(MapsBackend *backend)
        : QQuickImageProvider(Image), m_backend(backend) {}

    QImage requestImage(const QString &, QSize *size, const QSize &) override
    {
        const QImage image = m_backend ? m_backend->mapImage() : QImage();
        if (size)
            *size = image.size();
        return image;
    }

private:
    QPointer<MapsBackend> m_backend;
};

ShellBackend *shell = 0;
StatusBarBackend *statusBar = 0;
MapsBackend *maps = 0;
NetworkBackend *net = 0;
HomeScreenDbusService *homeDbus = 0;
bool initialized = false;
bool qmlLoaded = false;

void initApp()
{
    if (initialized)
        return;
    initialized = true;
    qputenv("QT_IVI_SURFACE_ID", QByteArray::number(activeSurfaceId()));
    qmlEngine = new QQmlApplicationEngine;

    if (isRunningAsStatusBar()) {
        statusBar = new StatusBarBackend(qmlEngine);
        QObject::connect(statusBar, &StatusBarBackend::visibilityRequested, [](bool visible) {
            setQuickWindowVisible(visible);
            if (!window)
                return;
            if (visible)
                window->requestShow(lastRequestId ? lastRequestId : 1);
            else
                window->requestHide(lastRequestId ? lastRequestId : 1);
        });
        qmlEngine->rootContext()->setContextProperty(QStringLiteral("StatusBar"), statusBar);
        return;
    }

    shell = new ShellBackend(qmlEngine);
    maps = new MapsBackend(qmlEngine);
    net = new NetworkBackend(qmlEngine);

    if (isRunningAsHomeScreen()) {
        homeDbus = new HomeScreenDbusService(qmlEngine);
        homeDbus->registerOnBus();
        if (!homeDbus->registerWithAppManager()) {
            QTimer *regTimer = new QTimer(homeDbus);
            int *attempts = new int(0);
            QObject::connect(regTimer, &QTimer::timeout, [regTimer, attempts]() {
                if (++(*attempts) > 20 || (homeDbus && homeDbus->registerWithAppManager())) {
                    regTimer->stop();
                    regTimer->deleteLater();
                    delete attempts;
                }
            });
            regTimer->start(1000);
        }
    }

    QObject::connect(shell, &ShellBackend::hideRequested, []() {
        hideSurface(0);
    });
    QObject::connect(shell, &ShellBackend::activePageChanged, []() {
        QTimer::singleShot(50, []() {
            if (qmlEngine)
                qmlEngine->collectGarbage();
        });
    });

    qmlEngine->addImageProvider(QStringLiteral("maps-view"), new MapsImageProvider(maps));
    qmlEngine->rootContext()->setContextProperty(QStringLiteral("Shell"), shell);
    qmlEngine->rootContext()->setContextProperty(QStringLiteral("Maps"), maps);
    qmlEngine->rootContext()->setContextProperty(QStringLiteral("Net"), net);
}

void showSurface(unsigned long long requestId, unsigned int screenId)
{
    lastRequestId = requestId;
    if (!window) {
        window = new leopard::Window(activeSurfaceId());
        window->setType(isRunningAsStatusBar() ? "TOP_PANEL" : "NORMAL");
        window->setScreen(screenId);
        window->setState(leopard::Window::NORMAL);
    }
    if (!window->requestShow(requestId))
        return;
    if (!qmlLoaded) {
        qmlLoaded = true;
        qmlEngine->load(QUrl(isRunningAsStatusBar()
                                 ? QStringLiteral("qrc:/qml/StatusBarWindow.qml")
                                 : QStringLiteral("qrc:/qml/main.qml")));
    } else {
        setQuickWindowVisible(true);
    }
    if (shell) {
        shell->refreshApps();
        shell->notifySurfaceShown();
    }
}

bool onInitialize(const leopard::LafMessage &message)
{
    initApp();
    if (message.GetVisible())
        showSurface(message.GetRequestId(), message.GetScreenId());
    else
        hideSurface(message.GetRequestId());
    return true;
}

void onRelaunch(const leopard::LafMessage &message)
{
    initApp();
    if (message.GetVisible())
        showSurface(message.GetRequestId(), message.GetScreenId());
    else
        hideSurface(message.GetRequestId());
}

} // namespace

int main(int argc, char **argv)
{
    openlog("projectbavn-shell", LOG_PID, LOG_USER);
    QGuiApplication app(argc, argv, 0x050602);
    qRegisterMetaType<QQuickWindow *>("QQuickWindow*");

    leopard::LafCore *lafCore = new leopard::LafCore(argc, argv);
    lafCore->SetOnInitializeHandler(&onInitialize);
    lafCore->SetOnRelaunchHandler(&onRelaunch);

    QTimer::singleShot(2000, []() {
        if (!initialized) {
            initApp();
            showSurface(1, 0);
        }
    });

    return app.exec();
}
