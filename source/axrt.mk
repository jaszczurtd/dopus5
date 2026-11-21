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

# Diagnostic build: SANITIZE=thread (or address) builds into separate
# directories with the sanitizer; see axrt/README.md for running it.
SANSUFFIX := $(if $(SANITIZE),-$(SANITIZE))
DESTDIR  := $(AXRT_TOP)/bin.$(ARCH)-axrt$(SANSUFFIX)
TARGET   := $(DESTDIR)/$(NAME)
OBJDIR   := .objects/$(ARCH)-axrt$(SANSUFFIX)
CC       := gcc
OPTIMIZE := -O2
OPTIONS  := -DDOPUS_AXRT -DCOMPDATE=$(NEWDATE) -DARCH=$(ARCH) $(AXRT_OPTIONS)
INCLUDES := $(AXRT_INCLUDES) -I$(AXRT_SDK)/include
# -Wno-cpp: the #warning lines in the upstream code are notes for its
# developers, not diagnostics; every other warning counts (zero warnings).
WARNINGS := -Wall -Wno-pointer-sign -Wno-cpp -fno-strict-aliasing -Werror-implicit-function-declaration
# -fPIC: programs are shared objects that start both from Linux and from AxRT
# (dual-run); libraries and modules are loaded with dlopen().
CFLAGS   := -specs=$(AXRT_SPECS) -fPIC $(OPTIONS) $(DEBUG) $(DEBUGSYM) $(OPTIMIZE) -MMD -MP
LDFLAGS  := -L$(AXRT_LIBDIR) -specs=$(AXRT_SPECS) -shared -Wl,-Map=$(TARGET).map
ifdef SANITIZE
# AddressSanitizer with -fsanitize-recover and halt_on_error=0 reports every
# error of a run, not only the first (ThreadSanitizer always goes on)
CFLAGS   += -fsanitize=$(SANITIZE) $(if $(filter address,$(SANITIZE)),-fsanitize-recover=address) -g -fno-omit-frame-pointer
LDFLAGS  += -fsanitize=$(SANITIZE)
endif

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

# axrt.ld goes into the object list for the section order AxRT expects, as
# in the AxRT build. ld notes for it that it "contains output sections" (one
# line per link). With -T and INSERT the note goes, but modules then pull the
# fallback __LIBS_LIST__ of libautoinit.a: the script defines its symbols only
# after the archives are scanned.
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
