QT += core gui widgets network

TEMPLATE = app
TARGET = ui_smoke_test
CONFIG += c++11 console
CONFIG -= app_bundle

INCLUDEPATH += ../src

SOURCES += \
    ui_smoke_test.cpp \
    ../src/mainwindow.cpp \
    ../src/modbusclient.cpp \
    ../src/historychart.cpp \
    ../src/temperaturetrendchart.cpp

HEADERS += \
    ../src/mainwindow.h \
    ../src/modbusclient.h \
    ../src/historychart.h \
    ../src/temperaturetrendchart.h
