QT += core network
QT -= gui

TEMPLATE = app
TARGET = modbusclient_test
CONFIG += c++11 console
CONFIG -= app_bundle

INCLUDEPATH += ../src

SOURCES += \
    modbusclient_test.cpp \
    ../src/modbusclient.cpp

HEADERS += \
    ../src/modbusclient.h

