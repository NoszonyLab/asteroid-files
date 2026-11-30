HOMEPAGE = "https://github.com/NoszonyLab/asteroid-files"
LICENSE = "GPL-3.0-or-later"
LIC_FILES_CHKSUM = "file://COPYING;md5=1ebbd3e34237af26da5dc08a4e440464"

SRC_URI = "${FILEBROWSER_SRC_URI}"
SRCREV = "${AUTOREV}"
PV = "0.1.0+git"

require recipes-asteroid/asteroid-apps/asteroid-app.inc

# After the .inc, which sets its own.
SUMMARY = "File browser for AsteroidOS"

DEPENDS += "qtbase qtdeclarative zlib"
# What reads the pictures, and draws the mark at the rim
RDEPENDS:${PN} += "qtbase-plugins qtimageformats-plugins libqt6svg-plugins qtdeclarative-qmlplugins"

OECMAKE_SOURCEPATH = "${S}/app"

FILES:${PN} += "${libexecdir}"
