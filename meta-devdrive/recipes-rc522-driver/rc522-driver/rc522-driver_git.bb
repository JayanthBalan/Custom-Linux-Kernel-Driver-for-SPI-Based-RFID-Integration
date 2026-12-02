
SUMMARY = "RC522 SPI RFID kernel driver"
DESCRIPTION = "Out-of-tree Linux kernel driver for the MFRC522 RFID reader"

LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = " \
    git://github.com/JayanthBalan/Custom-Linux-Kernel-Driver-for-SPI-Based-RFID-Integration.git;protocol=https;branch=main \
    file://aeld-final-start-stop \
"

PV = "1.0+git${SRCPV}"
SRCREV = "c0c5bbe2ba1067d7dd1cf6e4a481de5b115e7200"

S = "${WORKDIR}/git/source-code"

inherit module update-rc.d

# Explicitly build the external module using the staged kernel.

# Install the driver helper scripts and init script in addition
# to the kernel module installed by the module class.
do_install:append() {
    install -d ${D}${bindir}
    install -m 0755 ${S}/aeld-cdev-load ${D}${bindir}/aeld-cdev-load
    install -m 0755 ${S}/aeld-cdev-unload ${D}${bindir}/aeld-cdev-unload

    install -d ${D}${sysconfdir}/init.d
    install -m 0755 ${WORKDIR}/aeld-final-start-stop \
        ${D}${sysconfdir}/init.d/aeld-final-start-stop
}

FILES:${PN} += " \
    ${bindir}/aeld-cdev-load \
    ${bindir}/aeld-cdev-unload \
    ${sysconfdir}/init.d/aeld-final-start-stop \
"

INITSCRIPT_PACKAGES = "${PN}"
INITSCRIPT_NAME:${PN} = "aeld-final-start-stop"
INITSCRIPT_PARAMS:${PN} = "defaults 95"
