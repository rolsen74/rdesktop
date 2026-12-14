# This distribution of the rdesktop Amiga port uses the GNU General
# Public License, version 3. See LICENSE.

LHA ?= lha
WITH_RDPSND ?= 0
CFLAGS ?= -W -Wall -Wno-unused -g -O2

PACKAGE_VERSION = 1.6.0-preview (2008-11-29)
AMISSL_SDK ?= $(wildcard obj/AmiSSL/Developer)
BUILD_RULES := $(lastword $(MAKEFILE_LIST))
AUDIO_STAMP = obj/.rdpsnd-$(WITH_RDPSND)

ifeq ($(origin CC),default)
CC = ppc-amigaos-gcc
endif
CC ?= ppc-amigaos-gcc

RDESKTOP_CPPFLAGS = -Isrc/amiga -Isrc/rdp -D__USE_INLINE__ -DB_ENDIAN \
                    '-DPACKAGE_STRING="RDesktop $(PACKAGE_VERSION)"'
ifneq ($(strip $(AMISSL_SDK)),)
RDESKTOP_CPPFLAGS += -isystem "$(AMISSL_SDK)/include"
endif

AMIGA_OBJECTS = amiga_rdesktop.o amiga.o amiga_clipboard.o amiga_cbar.o \
                amiga_support.o country_codes.o
RDP_OBJECTS = rdesktop.o tcp.o iso.o mcs.o secure.o licence.o rdp.o \
              orders.o bitmap.o cache.o rdp5.o channels.o rdpdr.o \
              printercache.o mppc.o pstcache.o cliprdr.o ssl.o \
              rdpsnd.o rdpsnd_dsp.o
OBJECTS = $(addprefix obj/amiga/,$(AMIGA_OBJECTS)) $(addprefix obj/rdp/,$(RDP_OBJECTS))

ifeq ($(WITH_RDPSND),1)
AMIGA_OBJECTS += rdpsnd_ahi.o
RDESKTOP_CPPFLAGS += -DWITH_RDPSND
endif

.PHONY: all clean lha
all: bin/RDesktop

bin/RDesktop: $(OBJECTS) $(BUILD_RULES)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -mcrt=newlib -o $@ $(OBJECTS) $(LDLIBS) -lauto

$(AUDIO_STAMP):
	mkdir -p obj
	$(RM) obj/.rdpsnd-0 obj/.rdpsnd-1
	touch $@

obj/%.o: src/%.c $(BUILD_RULES) $(AUDIO_STAMP)
	mkdir -p $(@D)
	$(CC) $(RDESKTOP_CPPFLAGS) $(CPPFLAGS) $(CFLAGS) -mcrt=newlib -MMD -MP -c $< -o $@

obj/RDesktop.readme: data/RDesktop.readme.in $(BUILD_RULES)
	mkdir -p $(@D)
	sed 's|@PACKAGE_VERSION@|$(PACKAGE_VERSION)|g' $< > $@

lha: bin/RDesktop obj/RDesktop.readme
	@set -e; \
		stage=$$(mktemp -d obj/package.XXXXXX); \
		trap 'rm -rf "$$stage"' EXIT; \
		cp bin/RDesktop obj/RDesktop.readme ChangeLog "$$stage"; \
		cp LICENSE "$$stage/COPYING"; \
		cp -R data/icons/. "$$stage"; \
		(cd "$$stage" && $(LHA) -co5 RDesktop.lha RDesktop RDesktop.readme COPYING ChangeLog *.info "PNG Icons"); \
		mv "$$stage/RDesktop.lha" RDesktop.lha

clean:
	$(RM) bin/RDesktop RDesktop.lha obj/RDesktop.readme $(OBJECTS) $(OBJECTS:.o=.d) obj/amiga/rdpsnd_ahi.o obj/amiga/rdpsnd_ahi.d obj/.rdpsnd-0 obj/.rdpsnd-1

-include $(OBJECTS:.o=.d)
