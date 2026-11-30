#
# PSXPi - emulatore PlayStation bare metal per Raspberry Pi 4
# Richiede: deps/circle-stdlib (configurato con -r 4) e il core PCSX-ReARMed
# compilato come libreria statica (vedi build.sh)
#

PSXPI_DEPS	?= $(CURDIR)/deps
CIRCLE_STDLIB	?= $(PSXPI_DEPS)/circle-stdlib
PCSX		?= $(PSXPI_DEPS)/pcsx_rearmed

include $(CIRCLE_STDLIB)/Config.mk

OBJS	= src/baremetal_stubs.o src/main.o src/kernel.o src/config.o src/video.o src/input.o \
	  src/frontend.o src/menu.o


include $(CIRCLEHOME)/Rules.mk

INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE) -I $(PCSX)/deps/libretro-common/include

LIBS := $(PCSX)/pcsx_rearmed_libretro_circle.a $(CIRCLE_STDLIB_LIBS) \
	$(CIRCLEHOME)/lib/sound/libsound.a

EXTRALIBS += $(shell $(CC) -print-file-name=libsupc++.a)

-include $(DEPS)
