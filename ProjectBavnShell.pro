QT += core gui qml quick network

TEMPLATE = app
TARGET = ProjectBavnShell

CONFIG += c++11
CONFIG -= app_bundle

INCLUDEPATH += \
    $$PWD/include \
    $$PWD/../../include \
    $$PWD/../com.projectbavn.maps/src \
    $$PWD/../com.projectbavn.network/src

LIBS += -llaf-core -llaf-window -ldl

SOURCES += \
    src/main.cpp \
    src/ShellBackend.cpp \
    src/StatusBarBackend.cpp \
    src/OtaTls.cpp \
    src/VehicleBridge.cpp \
    ../com.projectbavn.maps/src/MapsBackend.cpp \
    ../com.projectbavn.maps/src/MapsTls.cpp \
    ../com.projectbavn.network/src/NetworkBackend.cpp \
    src/HomeScreenDbusAdaptor.cpp

HEADERS += \
    src/ShellBackend.h \
    src/StatusBarBackend.h \
    src/OtaTls.h \
    src/VehicleBridge.h \
    ../com.projectbavn.maps/src/MapsBackend.h \
    ../com.projectbavn.maps/src/MapsTls.h \
    ../com.projectbavn.network/src/NetworkBackend.h \
    src/HomeScreenDbusAdaptor.h

RESOURCES += \
    qml.qrc
