QT += core gui qml quick quickcontrols2 network multimedia dbus

CONFIG += c++17 release
TARGET = clicker
TEMPLATE = app

unix:packagesExist(x11) {
    DEFINES += HAVE_X11
    LIBS += -lX11
}

HEADERS += \
    src/autokeyloop.h \
    src/backend.h \
    src/clickloop.h \
    src/globalhotkeys.h \
    src/hotkey.h \
    src/hyprctl.h \
    src/localipc.h \
    src/sequenceloop.h \
    src/settings.h \
    src/soberfocus.h \
    src/theme.h \
    src/translator.h \
    src/uinputwrite.h

SOURCES += \
    src/main.cpp \
    src/autokeyloop.cpp \
    src/backend.cpp \
    src/clickloop.cpp \
    src/globalhotkeys.cpp \
    src/hotkey.cpp \
    src/localipc.cpp \
    src/sequenceloop.cpp \
    src/settings.cpp \
    src/soberfocus.cpp \
    src/theme.cpp \
    src/translator.cpp \
    src/uinputwrite.cpp

RESOURCES += src/resources.qrc
