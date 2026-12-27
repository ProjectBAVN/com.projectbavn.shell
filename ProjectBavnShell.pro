QT += core gui qml quick network

TEMPLATE = app
TARGET = ProjectBavnShell

CONFIG += c++11
CONFIG -= app_bundle

INCLUDEPATH += \
    $$PWD/include

LIBS += -llaf-core -llaf-window -ldl

SOURCES += \
    src/main.cpp \
    src/ShellBackend.cpp \
    src/StatusBarBackend.cpp \
    src/OtaTls.cpp \
    src/VehicleBridge.cpp \
    src/MapsBackend.cpp \
    src/MapsTls.cpp \
    src/NetworkBackend.cpp \
    src/HomeScreenDbusAdaptor.cpp

HEADERS += \
    src/ShellBackend.h \
    src/StatusBarBackend.h \
    src/OtaTls.h \
    src/VehicleBridge.h \
    src/MapsBackend.h \
    src/MapsTls.h \
    src/NetworkBackend.h \
    src/HomeScreenDbusAdaptor.h

RESOURCES += \
    qml.qrc
