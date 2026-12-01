
SUMMARY = "RC522 RFID Terminal Authentication"
DESCRIPTION = "RFID-based terminal authentication using the RC522 character device and PAM"

LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = " \
    git://github.com/JayanthBalan/Custom-Linux-Kernel-Driver-for-SPI-Based-RFID-Integration.git;protocol=https;branch=main \
    file://authorized_uids \
"

PV = "1.0+git${SRCPV}"
SRCREV = "e6fc05b56bd73b19242b08a3bf898d8557510738"

S = "${WORKDIR}/git/source-code"

# Runtime dependencies for PAM authentication.
RDEPENDS:${PN} += " \
    libpam \
    pam-plugin-exec \
"

do_compile() {
    ${CC} ${CPPFLAGS} ${CFLAGS} \
        -Wall -Wextra \
        -o ${B}/rc522-poll \
        ${S}/userspace-application/rc522-poll.c \
        ${LDFLAGS}
}

do_install() {
    install -d ${D}${bindir}
    install -m 0755 ${B}/rc522-poll ${D}${bindir}/rc522-poll

    install -d ${D}${sysconfdir}/rc522
    install -m 0600 ${WORKDIR}/authorized_uids \
        ${D}${sysconfdir}/rc522/authorized_uids
}

FILES:${PN} += " \
    ${bindir}/rc522-poll \
    ${sysconfdir}/rc522/authorized_uids \
"
