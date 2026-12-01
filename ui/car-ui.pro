QT += core gui widgets network

TEMPLATE = app
TARGET = car-ui

CONFIG += c++11 release
CONFIG -= app_bundle
CONFIG -= qtquick

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += src

SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/modbusclient.cpp \
    src/historychart.cpp \
    src/temperaturetrendchart.cpp

HEADERS += \
    src/mainwindow.h \
    src/modbusclient.h \
    src/historychart.h \
    src/temperaturetrendchart.h
