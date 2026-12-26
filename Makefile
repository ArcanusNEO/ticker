MAKEFLAGS += -r
.PHONY: all clean bootstrap
.SUFFIXES: .c .o .d
SRC := $(shell find . -path ./src -prune -o -type f -name "*.c" -print)
OBJ := $(patsubst %.c, %.o, $(SRC))
DEP := $(patsubst %.c, %.d, $(SRC))

EXT := $(shell sed -n 's#^\(\(extern\|include\|src\|lib\)/[^&:]\{1,\}\)&\{0,1\}:.*#\1#p' $(lastword $(MAKEFILE_LIST)))
WGET := wget -qc --show-progress -t 3 --waitretry=3

ifneq ($(findstring linux,$(shell $(CC) -dumpmachine)),)
LIBURING := include/liburing.h lib/liburing.a
EXT += $(LIBURING)
endif

CFLAGS ?= -O3 -fno-plt -pipe -flto=auto
CFLAGS += -fwrapv -fms-extensions -Wall -Wextra -Wvla -Wno-microsoft -I. -Iextern -Iinclude
LDFLAGS ?= -Wl,-O1
LDFLAGS += -Llib
LDLIBS += $(patsubst lib/%,-l:%,$(filter lib/%.a lib/%.so,$(EXT))) -lm

all: main

main: $(OBJ) | $(EXT)
	$(LINK.o) $^ $(LOADLIBES) $(LDLIBS) -o $@

%.o: %.c
	$(COMPILE.c) $< -o $@

clean:
	$(RM) -- $(OBJ) $(DEP) main

-include $(DEP)
%.d: %.c $(EXT)
	$(COMPILE.c) -MM $< -o $@

bootstrap: $(EXT)
$(EXT): | extern
extern:
	@install -vd -- extern

extern/cmacs.h:
	@$(WGET) -P extern https://raw.githubusercontent.com/ArcanusNEO/cmacs/master/cmacs.h || ($(RM) $@ && false)

.extern/yyjson.h extern/yyjson.c&:
	@$(WGET) -P extern https://raw.githubusercontent.com/ibireme/yyjson/master/src/yyjson.{h,c} || ($(RM) $@ && false)

.include/pcre2.h lib/libpcre2-8.a&:
	@[ -f pcre2*.tar.gz ] || $(WGET) -O pcre2.tar.gz https://codeload.github.com/PCRE2Project/pcre2/tar.gz/main
	install -d src/pcre2
	tar -xf pcre2*.tar.gz -C src/pcre2 --strip-components=1
	cd src/pcre2 && \
	./autogen.sh && \
	./configure \
		--prefix=$(CURDIR) \
		--disable-shared \
		--enable-static \
		--disable-dependency-tracking && \
	$(MAKE) && \
	$(MAKE) install

.include/llhttp.h lib/libllhttp.a&:
	@[ -f llhttp*.tar.gz ] || $(WGET) -O llhttp.tar.gz https://codeload.github.com/nodejs/llhttp/tar.gz/main
	install -d src/llhttp
	tar -xf llhttp*.tar.gz -C src/llhttp --strip-components=1
	cd src/llhttp && \
	npm i && \
	$(MAKE) && \
	$(MAKE) install PREFIX=$(CURDIR)

.include/r3/r3.h lib/libr3.a&:
	@[ -f r3*.tar.gz ] || $(WGET) -O r3.tar.gz https://codeload.github.com/c9s/r3/tar.gz/2.0
	install -d src/r3
	tar -xf r3*.tar.gz -C src/r3 --strip-components=1
	cd src/r3 && \
	./autogen.sh && \
	./configure \
		--prefix=$(CURDIR) \
		--disable-shared \
		--enable-static \
		--disable-dependency-tracking \
		--disable-graphviz \
		--disable-json \
		--disable-check \
		--disable-debug \
		--disable-gcov \
		--without-malloc && \
	$(MAKE) && \
	$(MAKE) install

ifdef LIBURING
$(LIBURING)&:
	@[ -f liburing*.tar.gz ] || $(WGET) -O liburing.tar.gz https://codeload.github.com/axboe/liburing/tar.gz/master
	install -d src/liburing
	tar -xf liburing*.tar.gz -C src/liburing --strip-components=1
	cd src/liburing && \
	./configure --prefix=$(CURDIR) && \
	$(MAKE) -C src ENABLE_SHARED=0 install
endif

.SECONDARY: $(OBJ)
