QT += core gui network testlib multimedia dbus

CONFIG += c++17 testcase
TARGET = clicker_tests
TEMPLATE = app

unix:packagesExist(x11) {
    DEFINES += HAVE_X11
    LIBS += -lX11
}

INCLUDEPATH += ../src

HEADERS += \
    ../src/autokeyloop.h \
    ../src/backend.h \
    ../src/clickloop.h \
    ../src/globalhotkeys.h \
    ../src/hotkey.h \
    ../src/hyprctl.h \
    ../src/localipc.h \
    ../src/sequenceloop.h \
    ../src/settings.h \
    ../src/soberfocus.h \
    ../src/uinputwrite.h

SOURCES += \
    clicker_tests.cpp \
    ../src/autokeyloop.cpp \
    ../src/backend.cpp \
    ../src/clickloop.cpp \
    ../src/globalhotkeys.cpp \
    ../src/hotkey.cpp \
    ../src/localipc.cpp \
    ../src/sequenceloop.cpp \
    ../src/settings.cpp \
    ../src/soberfocus.cpp \
    ../src/uinputwrite.cpp
