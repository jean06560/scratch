QT += core gui widgets dbus network

CONFIG += c++17 release
TARGET = scratch
TEMPLATE = app

HEADERS += \
    src/editor.h \
    src/filepicker.h \
    src/mainwindow.h \
    src/portalfilepicker.h \
    src/store.h \
    src/tabbar.h \
    src/theme.h

SOURCES += \
    src/editor.cpp \
    src/main.cpp \
    src/mainwindow.cpp \
    src/portalfilepicker.cpp \
    src/store.cpp \
    src/tabbar.cpp \
    src/theme.cpp
