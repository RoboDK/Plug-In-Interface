#--------------------------------
# This is a sample project that shows how to customize the robot kinematics in RoboDK by creating a custom library.
# To load your custom library (DLL): Double click on your robot, select Parameters, click on Options under Robot Kinematics, click on Select Library.
# This is supported since RoboDK 6.0 (the 4-function interface of this sample needs RoboDK 6.0.6 or later).
#
# More information here:
# https://robodk.com/doc/en/PlugIns/index.html#LinkKinematics
# https://github.com/RoboDK/Plug-In-Interface/tree/master/robotextensions/samplekinematics
#--------------------------------

CONFIG -= qt
QT -= core
QT -= gui

TEMPLATE = lib
CONFIG += c++17

# Uncomment to print a line on every call (stdout). Keep it off in a library you ship.
# DEFINES += SAMPLEKINEMATICS_DEBUG

# --------------------------
# Default rules for deployment and debugging
# The library is placed directly in RoboDK's robotextensions folder. RoboDK must be closed for the
# copy to succeed and restarted to load the new library. To build somewhere else:
#   qmake samplekinematics.pro "DESTDIR_ROBOTEXTENSIONS=/path/of/your/choice"
isEmpty(DESTDIR_ROBOTEXTENSIONS) {
    win32 {
        CONFIG(release, debug|release) {
            DESTDIR_ROBOTEXTENSIONS = "C:/RoboDK/bin/robotextensions"
        } else {
            DESTDIR_ROBOTEXTENSIONS = "C:/RoboDK/bind/robotextensions"
        }
    }
    macx {
        DESTDIR_ROBOTEXTENSIONS = "$$(HOME)/RoboDK/RoboDK.app/Contents/MacOS/robotextensions"
    }
    linux {
        DESTDIR_ROBOTEXTENSIONS = "$$(HOME)/RoboDK/bin/robotextensions"
    }
}
macx {
    CONFIG -= app_bundle
}

message("Placing kinematics library in the folder:")
message($$DESTDIR_ROBOTEXTENSIONS)

# target.path = /usr/lib
# INSTALLS += target
DESTDIR = $$DESTDIR_ROBOTEXTENSIONS
# --------------------------


# -----------------------------------
# Required files:
SOURCES += \
    samplekinematics.cpp

HEADERS += \
    samplekinematics.h
