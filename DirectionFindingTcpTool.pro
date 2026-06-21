QT += core gui widgets network

TARGET = DirectionFindingTcpTool
TEMPLATE = app

CONFIG += warn_on
CONFIG -= precompile_header
CONFIG -= batch
CONFIG += no_batch

SOURCES += \
    src/main.cpp \
    src/main_window.cpp \
    src/message_config.cpp \
    src/cx_protocol.cpp

HEADERS += \
    src/main_window.h \
    src/message_config.h \
    src/cx_protocol.h