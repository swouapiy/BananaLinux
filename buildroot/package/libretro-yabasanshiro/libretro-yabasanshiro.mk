################################################################################
#
# libretro-yabasanshiro
#
################################################################################

# Sega Saturn (#590): YabaSanshiro's libretro port, at the commit ROCKNIX builds for its RK3566 handhelds. Its own
# target for a Cortex-A53/A55 with GLES 3 (the RK3566's Mali-G52 through Panfrost): the AArch64 dynarec, the GPU
# renderer. It starts without a BIOS (its own HLE one); saturn_bios.bin in bios/ is used when there.
LIBRETRO_YABASANSHIRO_VERSION = 39535a6abcad5abf9f71c8b2a7975f005ee12ed6
LIBRETRO_YABASANSHIRO_SITE = $(call github,libretro,yabause,$(LIBRETRO_YABASANSHIRO_VERSION))
LIBRETRO_YABASANSHIRO_LICENSE = GPL-2.0+
LIBRETRO_YABASANSHIRO_LICENSE_FILES = yabause/COPYING
LIBRETRO_YABASANSHIRO_DEPENDENCIES = libegl libgles

define LIBRETRO_YABASANSHIRO_BUILD_CMDS
	# The flags go in the environment: on make's command line they'd replace the Makefile's own
	# "CFLAGS += $(INCFLAGS)" (its include paths, libchdr's among them) instead of being added to.
	$(TARGET_MAKE_ENV) CFLAGS="$(TARGET_CFLAGS) -Wno-implicit-function-declaration" \
		CXXFLAGS="$(TARGET_CXXFLAGS)" LDFLAGS="$(TARGET_LDFLAGS)" \
		$(MAKE) -C $(@D)/yabause/src/libretro platform=arm64_cortex_a53_gles3 \
		CC="$(TARGET_CC)" CXX="$(TARGET_CXX)" AS="$(TARGET_AS)" AR="$(TARGET_AR)"
endef

define LIBRETRO_YABASANSHIRO_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $(@D)/yabause/src/libretro/yabasanshiro_libretro.so $(TARGET_DIR)/usr/lib/libretro/yabasanshiro_libretro.so
endef

$(eval $(generic-package))
