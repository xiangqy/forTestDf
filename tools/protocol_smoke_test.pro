QT += core network
QT -= gui

TARGET = ProtocolSmokeTest
TEMPLATE = app
CONFIG += console warn_on no_batch
CONFIG -= app_bundle precompile_header batch

INCLUDEPATH += ../src
SOURCES += \
    protocol_smoke_test.cpp \
    ../src/cx_protocol.cpp
HEADERS += \
    ../src/cx_protocol.h