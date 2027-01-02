# ============================================================================
# Minimalist Makefile for ohPlayer
# ============================================================================

OSPLATFORM = raspbian
TARGET     = $(OSPLATFORM)/openhome-player
CXX        = clang++

# Architecture Target Definitions
TARG_ARCH  = aarch64-scarthgap-linux
BUILD_TYPE = Release
OBJ_DIR    = $(OSPLATFORM)/objs

# Core Compiler Optimization and Assembly Flags
CFLAGS = -c -Wall -std=c++17 -O0 -g -MMD -MP -DTARG_ARCH=$(TARG_ARCH) \
         -fstack-protector -fstack-check -DDEFINE_LITTLE_ENDIAN -fpermissive \
         $(shell pkg-config --cflags glib-2.0)

# Native Installation Path Configurations
PREFIX      = /usr
DESTDIR     = $(PREFIX)
BINDIR      = /bin
RESDIR      = /share/openhome-player
DOCDIR      = /share/doc/openhome-player
RESOURCEDIR = ConfigUI/res
DEPRESOURCEDIR = ../dependencies/$(TARG_ARCH)/ohMediaPlayer/res

LIBS = $(shell pkg-config --libs glib-2.0) \
       -lConfigUiTestUtils -lConfigUi -lSourcePlaylist -lSourceSongcast \
       -lSourceUpnpAv -lPodcast -lSourceRadio -lSourceScd -lohMediaPlayer \
       -lWebAppFramework $(DEPS_DIR)/ohNet/lib/libohNetCore.a \
       -lCodecAifc \
       -lCodecAlacApple -lCodecAlacAppleBase -lCodecPcm -lCodecAiff \
       -lCodecAiffBase -lCodecVorbis -llibOgg -lCodecFlac -lCodecWav \
       -lCodecDsdDsf -lCodecDsdDff -lCodecDsdRaw -lSourceRaop -lohPipeline \
       -lCodecAacFdkAdts -lCodecAacFdkBase -lCodecMp3 -lCodecAacFdkMp4 -lCodecAacFdk \
       -lpthread -lasound -ldl -lm -lOdp -lssl -lcrypto

# Static Search Path Directories
DEPS_DIR = ../dependencies/$(TARG_ARCH)
INCLUDES = -I. -Iradio \
           -I$(DEPS_DIR)/ohMediaPlayer/include \
           -I$(DEPS_DIR)/ohNetmon/include \
           -I$(DEPS_DIR)/ohNetGenerated-$(TARG_ARCH)-$(BUILD_TYPE)/include/ohnet/OpenHome/Net/Core \
           -I$(DEPS_DIR)/ohNet/include/ohnet \
           -I$(DEPS_DIR)

LDFLAGS  = -L$(DEPS_DIR)/ohMediaPlayer/lib \
           -L$(DEPS_DIR)/ohNetmon/lib \
           -L$(DEPS_DIR)/ohNet/lib \
           -L$(DEPS_DIR)/ohNetGenerated-$(TARG_ARCH)-$(BUILD_TYPE)/lib

# Workspace Source Track Aggregations
# Sources at the top level and in subdirectories (e.g. radio/).
# The ContentDirectory / ConnectionManager device providers from the ohNetGenerated
# sources are compiled here because the prebuilt ohNetGenerated library only
# ships the device providers used by ohPipeline (no UPnP MediaServer support).
OHNG_PROVIDER_DIR = $(DEPS_DIR)/Generated
OHNG_PROVIDERS = DvUpnpOrgContentDirectory1 DvUpnpOrgConnectionManager1
SRCS     = $(wildcard *.cpp) $(wildcard radio/*.cpp) $(wildcard LinnAmp/*.cpp) $(wildcard ConfigUI/*.cpp) $(addsuffix .cpp,$(addprefix $(OHNG_PROVIDER_DIR)/,$(OHNG_PROVIDERS)))
OBJECTS  = $(patsubst %.cpp, $(OBJ_DIR)/%.o, $(notdir $(SRCS)))

DIAG_SOURCE_DIR = ohpipeline-diagnostic
DIAG_OBJ_DIR = $(OSPLATFORM)/diagnostic/objs
DIAG_LIB_DIR = $(OSPLATFORM)/diagnostic/lib
DIAG_TARGET = $(OSPLATFORM)/openhome-player-diagnostic
DIAG_ARCHIVE = $(DIAG_LIB_DIR)/libohPipeline.a
DIAG_ARCHIVE_SOURCE = $(DEPS_DIR)/ohMediaPlayer/lib/libohPipeline.a
DIAG_OBJECTS = $(DIAG_OBJ_DIR)/PhaseAdjuster.cpp.89.o \
               $(DIAG_OBJ_DIR)/VariableDelay.cpp.89.o
DIAG_DRIVER_OBJECT = $(DIAG_OBJ_DIR)/DriverAlsa.o
DIAG_LINK_OBJECTS = $(subst $(OBJ_DIR)/DriverAlsa.o,$(DIAG_DRIVER_OBJECT),$(OBJECTS))
DIAG_TEST_TARGET = $(DIAG_OBJ_DIR)/diagnostic-alsa-delay-cache-test
DIAG_SR_TEST_OBJ_DIR = $(DIAG_OBJ_DIR)/starvation-ramper
DIAG_SR_TEST_TARGET = $(OSPLATFORM)/diagnostic/test-starvation-ramper
DIAG_SR_TEST_RUNNER ?=
DIAG_SR_TEST_ARCHIVE = $(DIAG_LIB_DIR)/libohMediaPlayerTestUtils.a
DIAG_SR_TEST_ARCHIVE_SOURCE = $(DEPS_DIR)/ohMediaPlayer/lib/libohMediaPlayerTestUtils.a
DIAG_SR_TEST_OBJECT = $(DIAG_SR_TEST_OBJ_DIR)/TestStarvationRamper.cpp.123.o
DIAG_SR_TEST_MAIN_OBJECT = $(DIAG_SR_TEST_OBJ_DIR)/TestStarvationRamperMain.o
DIAG_SR_TEST_LIBS = $(DIAG_SR_TEST_ARCHIVE) \
                    $(DEPS_DIR)/ohNet/lib/libTestFramework.a \
                    -lohPipeline -lohMediaPlayer $(DEPS_DIR)/ohNet/lib/libohNetCore.a \
                    -lpthread -ldl -lm -lOdp -lssl -lcrypto
DIAG_LIBS = $(subst -lohPipeline,$(DIAG_ARCHIVE),$(LIBS))
DIAG_CFLAGS = -Wall -std=c++11 -O2 -g -MMD -MP -DTARG_ARCH=$(TARG_ARCH) \
              -DDEFINE_TRACE -DDEFINE_LITTLE_ENDIAN -fexceptions -fPIC -fvisibility=hidden \
              -fstack-protector-strong -fno-omit-frame-pointer \
              -fasynchronous-unwind-tables $(shell pkg-config --cflags glib-2.0)

# ============================================================================
# Compilation Build Automation Targets
# ============================================================================

.PHONY: default all clean clean-diagnostic diagnostic test-diagnostic test-starvation-ramper build install uninstall deb

default: version build $(TARGET)
all: default

# Only ConfigAppPlayerLinn.cpp includes VersionInfo.h; depend it on
# VersionInfo.h. Kept after the default target so it does not become
# make's default goal. VERSION_FILE must be defined before the rule:
# prerequisites are expanded when the rule is read.
VERSION_FILE = VersionInfo.h
VERSION_OBJ = $(OBJ_DIR)/ConfigAppPlayerLinn.o
$(VERSION_OBJ): $(VERSION_FILE)

# Generate VersionInfo.h with dependency versions and git commit
OHNET_VERSION = $(shell grep -oP 'DEPS\[ohNet\]="\K[0-9.]+' ../fetch_deps.sh)
OHPIPELINE_VERSION = $(shell grep -oP 'DEPS\[ohMediaPlayer\]="\K[0-9.]+' ../fetch_deps.sh)
GIT_COMMIT = $(shell git -C .. rev-parse --short HEAD 2>/dev/null || echo unknown)

# Generate VersionInfo.h only when its content would change, so its
# timestamp (and thus dependent rebuilds) is untouched for ordinary builds.
version:
	@printf '// Generated by make - do not edit\n#pragma once\n\nnamespace VersionInfo {\nstatic const char* const kOhNet = "%s";\nstatic const char* const kOhPipeline = "%s";\nstatic const char* const kOhPlayerCommit = "%s";\n}\n' \
		'$(OHNET_VERSION)' '$(OHPIPELINE_VERSION)' '$(GIT_COMMIT)' > $(VERSION_FILE).tmp
	@if [ ! -f $(VERSION_FILE) ] || ! cmp -s $(VERSION_FILE).tmp $(VERSION_FILE); then \
		 mv $(VERSION_FILE).tmp $(VERSION_FILE); \
		 echo 'Generated $(VERSION_FILE): ohNet=$(OHNET_VERSION) ohPipeline=$(OHPIPELINE_VERSION) commit=$(GIT_COMMIT)'; \
	else \
		 rm -f $(VERSION_FILE).tmp; \
	fi

.PHONY: version

# vpath lets the implicit rule find sources in subdirectories.
vpath %.cpp radio
vpath %.cpp LinnAmp
vpath %.cpp ConfigUI
vpath %.cpp $(OHNG_PROVIDER_DIR)

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CFLAGS) $(INCLUDES) -I$(OHNG_PROVIDER_DIR) -c $< -o $@

$(DIAG_DRIVER_OBJECT): DriverAlsa.cpp DriverAlsa.h $(DIAG_SOURCE_DIR)/DiagnosticAlsaDelayCache.h Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(CFLAGS) -DOHPLAYER_DIAG_ALSA_PREPARED_DELAY_CACHE $(INCLUDES) -I$(OHNG_PROVIDER_DIR) -c $< -o $@

# Per-object header dependencies generated by -MMD -MP.
-include $(OBJECTS:.o=.d)
-include $(DIAG_OBJECTS:.o=.d)
-include $(DIAG_DRIVER_OBJECT:.o=.d)
-include $(DIAG_SR_TEST_OBJECT:.o=.d)
-include $(DIAG_SR_TEST_MAIN_OBJECT:.o=.d)

.PRECIOUS: $(TARGET) $(OBJECTS)

$(TARGET): $(OBJECTS)
	$(CXX) -Wall $(LDFLAGS) -Wl,--start-group $(OBJECTS) $(LIBS) -Wl,--end-group -o $@

$(DIAG_OBJ_DIR)/%.cpp.89.o: $(DIAG_SOURCE_DIR)/%.cpp Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(DIAG_CFLAGS) $(INCLUDES) -c $< -o $@

$(DIAG_ARCHIVE): $(DIAG_ARCHIVE_SOURCE) $(DIAG_OBJECTS) Makefile
	@mkdir -p $(dir $@)
	cp $(DIAG_ARCHIVE_SOURCE) $@
	$(AR) d $@ PhaseAdjuster.cpp.89.o VariableDelay.cpp.89.o
	cd $(DIAG_OBJ_DIR) && $(AR) rcs $(abspath $@) PhaseAdjuster.cpp.89.o VariableDelay.cpp.89.o
	@test "$$($(AR) t $@ | grep -c '^PhaseAdjuster.cpp.89.o$$')" -eq 1
	@test "$$($(AR) t $@ | grep -c '^VariableDelay.cpp.89.o$$')" -eq 1
	@$(AR) t $(DIAG_ARCHIVE_SOURCE) | sort > $@.members.expected
	@$(AR) t $@ | sort > $@.members.actual
	@cmp $@.members.expected $@.members.actual
	@rm -f $@.members.expected $@.members.actual

$(DIAG_TARGET): $(DIAG_LINK_OBJECTS) $(DIAG_ARCHIVE)
	@mkdir -p $(dir $@)
	$(CXX) -Wall $(LDFLAGS) -Wl,--start-group $(DIAG_LINK_OBJECTS) $(DIAG_LIBS) -Wl,--end-group -o $@

diagnostic: version build $(DIAG_TARGET)

$(DIAG_SR_TEST_OBJECT): $(DIAG_SOURCE_DIR)/tests/TestStarvationRamper.cpp Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(DIAG_CFLAGS) $(INCLUDES) -c $< -o $@

$(DIAG_SR_TEST_MAIN_OBJECT): $(DIAG_SOURCE_DIR)/tests/TestStarvationRamperMain.cpp Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(DIAG_CFLAGS) $(INCLUDES) -c $< -o $@

$(DIAG_SR_TEST_ARCHIVE): $(DIAG_SR_TEST_ARCHIVE_SOURCE) $(DIAG_SR_TEST_OBJECT) Makefile
	@mkdir -p $(dir $@)
	cp $(DIAG_SR_TEST_ARCHIVE_SOURCE) $@
	$(AR) d $@ TestStarvationRamper.cpp.123.o
	cd $(DIAG_SR_TEST_OBJ_DIR) && $(AR) rcs $(abspath $@) TestStarvationRamper.cpp.123.o
	@test "$$($(AR) t $@ | grep -c '^TestStarvationRamper.cpp.123.o$$')" -eq 1
	@$(AR) t $(DIAG_SR_TEST_ARCHIVE_SOURCE) | sort > $@.members.expected
	@$(AR) t $@ | sort > $@.members.actual
	@cmp $@.members.expected $@.members.actual
	@rm -f $@.members.expected $@.members.actual

$(DIAG_SR_TEST_TARGET): $(DIAG_SR_TEST_MAIN_OBJECT) $(DIAG_SR_TEST_ARCHIVE)
	@mkdir -p $(dir $@)
	$(CXX) -Wall $(LDFLAGS) -Wl,--start-group $(DIAG_SR_TEST_MAIN_OBJECT) $(DIAG_SR_TEST_LIBS) -Wl,--end-group -o $@

test-starvation-ramper: $(DIAG_SR_TEST_TARGET)
	timeout 60s $(DIAG_SR_TEST_RUNNER) $<

$(DIAG_TEST_TARGET): $(DIAG_SOURCE_DIR)/tests/DiagnosticAlsaDelayCacheTest.cpp $(DIAG_SOURCE_DIR)/DiagnosticAlsaDelayCache.h
	@mkdir -p $(dir $@)
	$(CXX) -Wall -Wextra -std=c++11 -I$(DIAG_SOURCE_DIR) $< -o $@

test-diagnostic: $(DIAG_TEST_TARGET)
	 $<

build:
	@mkdir -p $(OBJ_DIR)

clean:
	rm -rf $(OSPLATFORM)/objs
	rm -f $(TARGET)

clean-diagnostic:
	rm -rf $(OSPLATFORM)/diagnostic
	rm -f $(DIAG_TARGET)

install:
	install -m 755 -d $(DESTDIR)$(BINDIR) $(DESTDIR)$(DOCDIR) $(DESTDIR)$(RESDIR)
	install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)
	install -m 644 OpenHome-48x48.png $(DESTDIR)$(RESDIR)
	install -m 644 copyright $(DESTDIR)$(DOCDIR)
	install -m 755 -d $(DESTDIR)$(RESDIR)/res
	cp -a $(RESOURCEDIR)/. $(DESTDIR)$(RESDIR)/res/
	install -m 644 $(DEPRESOURCEDIR)/webconfig.js $(DESTDIR)$(RESDIR)/res

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/openhome-player
	rm -rf $(DESTDIR)$(DOCDIR)
	rm -rf $(DESTDIR)$(RESDIR)

# Build an apt (.deb) package: builds the renderer, stages it and packs it
# with dpkg-deb. Options are forwarded to the script, e.g.:
#   make deb DEB_ARGS="--version 1.0.7 --output dist"
deb:
	./make-apt-package.sh $(DEB_ARGS)
