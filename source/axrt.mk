# Directory Opus 5 - shared rules for the AxRT platform
#
# AxRuntime (https://axrt.org) runs programs written for the Amiga API as
# native Linux ELF files, using AROS libraries loaded with dlopen(). DOpus
# compiles through its existing AROS code paths: axrt.specs defines __AROS__,
# _AMIGA and AMIGA. Code that has to differ from AROS checks DOPUS_AXRT.
#
# Each component's makefile.axrt sets the following and includes this file:
#   NAME           output file name (modules set it in makefile.objs)
#   COMMON_OBJS    object list (from makefile.objs)
#   AXRT_TOP       relative path to the source/ directory
#   AXRT_KIND      program  - executable started from a Linux shell or AxRT
#                  module   - Amiga library loaded by AxRT (dopus5.library,
#                             *.module)
#   AXRT_OPTIONS   extra preprocessor options (optional)
#   AXRT_INCLUDES  include directories, searched before the AxRT SDK
#   AXRT_LIBS      extra link libraries (optional)
#
# AXRT_SDK must point at the Development directory of an AxRT build
# (include/, lib/axrt.specs, lib/axrt.ld, lib/libaxrt-4.0.so).

# Cleaning works without the SDK; every other goal needs it.
ifneq ($(filter-out clean cleanall,$(or $(MAKECMDGOALS),all)),)
ifndef AXRT_SDK
$(error AXRT_SDK is not set: point it at the Development directory of an AxRT build)
endif
endif

SHELL    := sh
NEWDATE  := $(shell date +%d.%m.%Y)
ARCH     := x86_64

# Enter debug=no on "Make" command line to disable debug output.
ifeq ($(debug), no)
DEBUG    :=
DEBUGSYM :=
else
DEBUG    := -DDEBUG
DEBUGSYM := -g
endif

AXRT_LIBDIR := $(AXRT_SDK)/lib
AXRT_SPECS  := $(AXRT_LIBDIR)/axrt.specs
AXRT_LD     := $(AXRT_LIBDIR)/axrt.ld

DESTDIR  := $(AXRT_TOP)/bin.$(ARCH)-axrt
TARGET   := $(DESTDIR)/$(NAME)
OBJDIR   := .objects/$(ARCH)-axrt
CC       := gcc
OPTIMIZE := -O2
OPTIONS  := -DDOPUS_AXRT -DCOMPDATE=$(NEWDATE) -DARCH=$(ARCH) $(AXRT_OPTIONS)
INCLUDES := $(AXRT_INCLUDES) -I$(AXRT_SDK)/include
WARNINGS := -Wall -Wno-pointer-sign -fno-strict-aliasing -Werror-implicit-function-declaration
# -fPIC: programs are shared objects that start both from Linux and from AxRT
# (dual-run); libraries and modules are loaded with dlopen().
CFLAGS   := -specs=$(AXRT_SPECS) -fPIC $(OPTIONS) $(DEBUG) $(DEBUGSYM) $(OPTIMIZE) -MMD -MP
LDFLAGS  := -L$(AXRT_LIBDIR) -specs=$(AXRT_SPECS) -shared -Wl,-Map=$(TARGET).map

ifeq ($(AXRT_KIND), module)
# Same switches as the %(module) rule of the AxRT build system: no program
# entry point, libaxrt symbols are resolved from the loading process.
LDFLAGS  += -sharedmodule -nostartfiles
else ifneq ($(AXRT_KIND), program)
$(error AXRT_KIND must be "program" or "module")
endif

OBJS := $(addprefix $(OBJDIR)/,$(COMMON_OBJS))

.PHONY : all clean cleanall
all : $(TARGET)

# axrt.ld goes into the object list for the section order AxRT expects.
$(TARGET) : $(OBJS) $(AXRT_LD)
	@mkdir -p $(DESTDIR)
	$(CC) $(OBJS) $(AXRT_LD) $(LDFLAGS) $(AXRT_LIBS) -o $@

$(OBJDIR)/%.o : %.c
	@echo ">>>>>Compiling $<"
	@mkdir -p $(dir $@)
	@$(CC) -c $< $(CFLAGS) $(INCLUDES) $(WARNINGS) -o $@

clean :
	@rm -rf $(OBJDIR)

cleanall : clean
	@rm -f $(TARGET) $(TARGET).map

-include $(OBJS:.o=.d)
