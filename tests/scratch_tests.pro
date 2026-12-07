QT += core gui widgets dbus network testlib
CONFIG += c++17 testcase
TARGET = scratch_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/store.h ../src/theme.h
SOURCES += scratch_tests.cpp ../src/store.cpp ../src/theme.cpp
