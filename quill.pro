QT += core gui qml quick quickcontrols2 dbus

CONFIG += c++17 release
TARGET = quill
TEMPLATE = app

# zlib reads and writes the zip containers of .docx and .odt files. Qt itself
# links it, so it is always present.
LIBS += -lz

DEFINES += QUILL_VERSION=\\\"0.1.0\\\"

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/document.h \
    src/docx.h \
    src/filepicker.h \
    src/formats.h \
    src/highlighter.h \
    src/htmlwriter.h \
    src/linenumbers.h \
    src/markdownwriter.h \
    src/odt.h \
    src/portalfilepicker.h \
    src/richmodel.h \
    src/theme.h \
    src/translator.h \
    src/ziparchive.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/document.cpp \
    src/docx.cpp \
    src/formats.cpp \
    src/highlighter.cpp \
    src/htmlwriter.cpp \
    src/linenumbers.cpp \
    src/markdownwriter.cpp \
    src/odt.cpp \
    src/portalfilepicker.cpp \
    src/richmodel.cpp \
    src/theme.cpp \
    src/translator.cpp \
    src/ziparchive.cpp

RESOURCES += src/resources.qrc
