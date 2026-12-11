#
# Build kernel
#

include Config.mk

OBJS		:=	src/config.o \
			src/golem/fxparams.o \
			src/golem/mt32mem.o \
			src/golem/oplbank.o \
			src/golem/opl3work.o \
			src/golem/params.o \
			src/control/control.o \
			src/control/mister.o \
			src/control/rotaryencoder.o \
			src/control/simplebuttons.o \
			src/control/simpleencoder.o \
			src/kernel.o \
			src/lcd/drivers/hd44780.o \
			src/lcd/drivers/hd44780fourbit.o \
			src/lcd/drivers/hd44780i2c.o \
			src/lcd/drivers/sh1106.o \
			src/lcd/drivers/ssd1306.o \
			src/lcd/ui.o \
			src/main.o \
			src/midimonitor.o \
			src/midiparser.o \
			src/mt32pi.o \
			src/mt32pi_params.o \
			src/nextaudioinput.o \
			src/net/applemidi.o \
			src/net/ftpdaemon.o \
			src/net/ftpworker.o \
			src/net/udpmidi.o \
			src/pisound.o \
			src/power.o \
			src/rommanager.o \
			src/soundfontmanager.o \
			src/minisynth/amplifier.o \
			src/minisynth/envelopegenerator.o \
			src/minisynth/filter.o \
			src/minisynth/mixer.o \
			src/minisynth/oscillator.o \
			src/minisynth/patch.o \
			src/minisynth/reverbmodule.o \
			src/minisynth/voice.o \
			src/synth/drumsynth.o \
			src/synth/dx7synth.o \
			src/synth/minisynthsynth.o \
			src/synth/mt32synth.o \
			src/synth/opl3synth.o \
			src/synth/soundfontsynth.o \
			src/zoneallocator.o

EXTRACLEAN	+=	src/*.d src/*.o \
			src/control/*.d src/control/*.o \
			src/golem/*.d src/golem/*.o \
			src/lcd/*.d src/lcd/*.o \
			src/lcd/drivers/*.d src/lcd/drivers/*.o \
			src/minisynth/*.d src/minisynth/*.o \
			src/net/*.d src/net/*.o \
			src/synth/*.d src/synth/*.o

#
# Synth_Dexed (DX7 engine). Its sources warn, so not with -Werror; include/dx7
# (its stand-in for CMSIS's arm_math.h) only for them and the engine.
#
SYNTHDEXEDHOME	=	external/synth_dexed/src
SYNTHDEXEDOBJS	:=	$(addprefix $(SYNTHDEXEDHOME)/, \
			EngineMkI.o EngineMsfa.o EngineOpl.o PluginFx.o dexed.o dx7note.o env.o exp2.o \
			fm_core.o fm_op_kernel.o freqlut.o lfo.o pitchenv.o porta.o sin.o)
OBJS		+=	$(SYNTHDEXEDOBJS)
EXTRACLEAN	+=	$(SYNTHDEXEDHOME)/*.d $(SYNTHDEXEDHOME)/*.o
# Also for their .d files, which Circle makes in a rule of their own. Its
# headers as system ones: the engine includes them under -Werror.
DX7OBJS		:=	$(SYNTHDEXEDOBJS) src/synth/dx7synth.o
$(SYNTHDEXEDOBJS) $(SYNTHDEXEDOBJS:.o=.d): CFLAGS += -w
$(DX7OBJS) $(DX7OBJS:.o=.d): INCLUDE += -I include/dx7 -isystem $(SYNTHDEXEDHOME)

#
# inih
#
OBJS		+=	$(INIHHOME)/ini.o
INCLUDE		+=	-I $(INIHHOME)
EXTRACLEAN	+=	$(INIHHOME)/ini.d \
			$(INIHHOME)/ini.o

include $(CIRCLEHOME)/Rules.mk

CFLAGS		+=	-Werror -Wextra -Wno-unused-parameter

CFLAGS		+=	-I "$(NEWLIBDIR)/include" \
			-I $(STDDEF_INCPATH) \
			-I $(CIRCLESTDLIBHOME)/include \
			-I include \
			-I .

LIBS 		:=	$(CIRCLE_STDLIB_LIBS) \
			$(CIRCLEHOME)/addon/fatfs/libfatfs.a \
			$(CIRCLEHOME)/addon/SDCard/libsdcard.a \
			$(CIRCLEHOME)/addon/wlan/hostap/wpa_supplicant/libwpa_supplicant.a \
			$(CIRCLEHOME)/addon/wlan/libwlan.a \
			$(CIRCLEHOME)/lib/fs/libfs.a \
			$(CIRCLEHOME)/lib/input/libinput.a \
			$(CIRCLEHOME)/lib/libcircle.a \
			$(CIRCLEHOME)/lib/net/libnet.a \
			$(CIRCLEHOME)/lib/sched/libsched.a \
			$(CIRCLEHOME)/lib/sound/libsound.a \
			$(CIRCLEHOME)/lib/usb/libusb.a

ifeq ($(HDMI_CONSOLE), 1)
DEFINE		+=	-D HDMI_CONSOLE
endif

-include $(DEPS)

INCLUDE		+=	-I $(MT32EMUBUILDDIR)/include
EXTRALIBS	+=	$(MT32EMULIB)

INCLUDE		+=	-I $(FLUIDSYNTHBUILDDIR)/include \
			-I $(FLUIDSYNTHHOME)/include
EXTRALIBS	+=	$(FLUIDSYNTHLIB)

INCLUDE		+=	-I $(ADLMIDIHOME)/include
# Its WOPL reader and writer (the Golem working bank)
INCLUDE		+=	-I $(ADLMIDIHOME)/src/wopl
EXTRALIBS	+=	$(ADLMIDILIB)

#
# Generate version string from git tag
#
VERSION=$(shell git describe --tags --dirty --always 2>/dev/null)
ifneq ($(VERSION),)
DEFINE		+=	-D MT32_PI_VERSION=\"$(VERSION)\"
endif
