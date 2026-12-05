QT += core gui qml quick quickcontrols2 network

CONFIG += c++17 release
TARGET = clicker
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/clickloop.h \
    src/hotkey.h \
    src/settings.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/clickloop.cpp \
    src/hotkey.cpp \
    src/settings.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
