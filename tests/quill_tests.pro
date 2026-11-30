QT += core gui quick quickcontrols2 testlib dbus
CONFIG += c++17 testcase
TARGET = quill_tests
TEMPLATE = app
LIBS += -lz

INCLUDEPATH += ../src

HEADERS += ../src/document.h ../src/docx.h ../src/formats.h ../src/highlighter.h ../src/htmlwriter.h \
    ../src/markdownwriter.h ../src/odt.h ../src/richmodel.h ../src/theme.h ../src/translator.h ../src/ziparchive.h
SOURCES += quill_tests.cpp ../src/document.cpp ../src/docx.cpp ../src/formats.cpp ../src/highlighter.cpp \
    ../src/htmlwriter.cpp ../src/markdownwriter.cpp ../src/odt.cpp ../src/richmodel.cpp ../src/theme.cpp \
    ../src/translator.cpp ../src/ziparchive.cpp
