################################################################################
#
# epa
#
################################################################################

EPA_VERSION = 0.1.0
EPA_SITE = $(BR2_EXTERNAL_EPA_PATH)/..
EPA_SITE_METHOD = local
# The source dir is the repo root: never copy the build output or Buildroot
# itself into the package build dir (build/ would be copied into itself).
EPA_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude /build --exclude /third_party
EPA_LICENSE = MIT
EPA_LICENSE_FILES = LICENSE
EPA_INSTALL_STAGING = NO
# An in-source build would put CMake's Makefile where the repo's own Makefile is
# synced to; whichever is newer wins, and the build can silently do nothing.
EPA_SUPPORTS_IN_SOURCE_BUILD = NO

define EPA_INSTALL_INIT_CMDS
	# EPA is its own init - no external init system is used.
	rm -f $(TARGET_DIR)/sbin/init
	ln -sf ../usr/bin/epa-init $(TARGET_DIR)/sbin/init
	# Entry point of the initramfs; also keeps Buildroot from adding its own
	# /init, a shell script that could not run here.
	ln -sf usr/bin/epa-init $(TARGET_DIR)/init
endef

define EPA_POST_INSTALL_TARGET
	$(EPA_INSTALL_INIT_CMDS)
endef

EPA_TARGET_FINALIZE_HOOKS += EPA_POST_INSTALL_TARGET

$(eval $(cmake-package))
