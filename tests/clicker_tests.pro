QT += core gui testlib

CONFIG += c++17 testcase
TARGET = clicker_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/clickloop.h \
    ../src/hotkey.h \
    ../src/settings.h

SOURCES += \
    clicker_tests.cpp \
    ../src/backend.cpp \
    ../src/clickloop.cpp \
    ../src/hotkey.cpp \
    ../src/settings.cpp
