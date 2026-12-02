#!/bin/sh -e

if [ -z $DEV_USER ] || [ -z $DEV_GROUP ]; then
    echo "DEV_USER and DEV_GROUP environment variables must be set."
    exit 1
fi

# Recent ubuntu images have a user named 'ubuntu' with UID 1000, which might conflict with $DEV_USER.
# Use userdel (always present, from the base passwd package) rather than deluser - newer Ubuntu
# base images no longer pull in the adduser package that provides it.
userdel ubuntu 2> /dev/null || true

# Create a group with the specified GID if it doesn't already exist
if ! getent group $DEV_GROUP >/dev/null; then
    groupadd -g $DEV_GROUP devgrp
fi

# Create a user with the specified UID and GID if it doesn't already exist
if ! getent passwd $DEV_USER >/dev/null; then
    useradd -u $DEV_USER -g $DEV_GROUP -m dev
fi

# Let dev access the default SoftHSM token store (/var/lib/softhsm/tokens, group "softhsm")
# for USE_SOFTHSM=1 registration runs. Best-effort: harmless if "dev" wasn't created above
# (e.g. its UID was already taken by another user in the image).
if getent group softhsm >/dev/null; then
    usermod -aG softhsm dev 2>/dev/null || true
    # The token store is a host directory (see SOFTHSM_DIR); give it the package's ownership.
    chown root:softhsm /var/lib/softhsm/tokens && chmod 2770 /var/lib/softhsm/tokens
fi

# Change ownership of the home directory to the appuser
chown -R dev:devgrp /home/dev

chown dev:devgrp /var/run/docker/docker.sock

chown -R dev:devgrp /var/sota
chown -R dev:devgrp /usr/lib/sota/conf.d
chown -R dev:devgrp /etc/sota/conf.d
# dockerd shares this tree and constantly adds/removes overlay2 files (layer
# dirs, opaque-bug-check/qemu-check probes), so a recursive chown races with
# files disappearing. That is expected under -e, so don't let it fail the run.
chown -R dev:devgrp /var/lib/docker || true

# update-server models a non-LmP distro: use meta-foundries' OS name and leave pacman.os
# unset, so aklite derives it from the sysroot.
if [ "$E2E_BACKEND" = "update-server" ]; then
    os_name=nodistro
else
    os_name=lmp
fi

# Initialize ostree
if [ ! -d /sysroot/ostree/repo ]; then
    echo "Initializing sysroot ostree (OS name: $os_name)..."
    ostree admin init-fs /sysroot
    ostree admin os-init $os_name
    ostree config set core.mode bare-user
    ${PWD}/tests/make_sys_rootfs.sh initfs lmp intel-corei7-64 $os_name
    commit=$(ostree commit initfs --branch lmp)
    ostree admin deploy --os=$os_name $commit
    rm -rf initfs
    chown -R dev:devgrp /ostree
    ostree config set core.mode bare-user-only
fi
if [ ! -d /etc/ostree ]; then
    mkdir /etc/ostree
    chown -R dev:devgrp /etc/ostree
    chown -R dev:devgrp /boot
fi

ln -sfn ${PWD}/build/aktualizr/src/aktualizr_get/aktualizr-get /usr/local/bin/aktualizr-get

# Initialize default toml config
sysroot_cfg=/usr/lib/sota/conf.d/z-90-sysroot.toml
if [ ! -f $sysroot_cfg ]; then
    if [ "$os_name" = "lmp" ]; then
        echo "[pacman]\nbooted = 0\nos = \"lmp\"" > $sysroot_cfg
    else
        echo "[pacman]\nbooted = 0" > $sysroot_cfg
    fi
fi

bootloader_cfg=/usr/lib/sota/conf.d/z-91-bootloader.toml
if [ ! -f $bootloader_cfg ]; then
    echo "[bootloader]\nreboot_command = \"/usr/bin/true\"" > $bootloader_cfg
fi

# Set directory used for reboot indication, the `need_reboot` file is created under this dir
if [ ! -d /var/run/aktualizr-session ]; then
	mkdir -p /var/run/aktualizr-session
	chown dev:devgrp /var/run/aktualizr-session
	chmod 700 /var/run/aktualizr-session
fi

exec "$@"
