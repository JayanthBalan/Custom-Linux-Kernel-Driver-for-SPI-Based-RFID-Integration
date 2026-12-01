CORE_IMAGE_EXTRA_INSTALL += "authenticator"

# Ensure the PAM runtime and pam_exec module are included in the image.
IMAGE_INSTALL:append = " libpam pam-plugin-exec"

# Add RFID authentication to the existing login PAM policy.
# This is performed against the image root filesystem at build time.
configure_rc522_pam() {
    pam_login="${IMAGE_ROOTFS}${sysconfdir}/pam.d/login"

    if [ ! -f "$pam_login" ]; then
        bbfatal "PAM login configuration not found: $pam_login"
    fi

    rfid_rule="auth       requisite    pam_exec.so type=auth /usr/bin/rc522-poll"

    if grep -Fq "pam_exec.so type=auth /usr/bin/rc522-poll" "$pam_login"; then
        bbnote "RC522 PAM authentication rule already exists"
        return
    fi

    if ! grep -q "pam_nologin.so" "$pam_login"; then
        bbfatal "Could not find pam_nologin.so anchor in $pam_login"
    fi

    sed -i '/pam_nologin\.so/a\
auth       requisite    pam_exec.so type=auth /usr/bin/rc522-poll' "$pam_login"

    if ! grep -Fq "pam_exec.so type=auth /usr/bin/rc522-poll" "$pam_login"; then
        bbfatal "Could not add RC522 PAM authentication rule"
    fi

    bbnote "RC522 PAM authentication rule installed"
}

ROOTFS_POSTPROCESS_COMMAND:append = " configure_rc522_pam;"
