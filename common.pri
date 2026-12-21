QT += gui widgets
include(core.pri)
HEADERS += $$PWD/mainwindow.h $$PWD/devicemonitorwidget.h $$PWD/dataanalysiswidget.h $$PWD/records.h \
           $$PWD/StationWidget.h $$PWD/tracequerywidget.h $$PWD/AlarmPanel.h
SOURCES += $$PWD/mainwindow.cpp $$PWD/devicemonitorwidget.cpp $$PWD/dataanalysiswidget.cpp $$PWD/records.cpp \
           $$PWD/StationWidget.cpp $$PWD/tracequerywidget.cpp $$PWD/AlarmPanel.cpp
