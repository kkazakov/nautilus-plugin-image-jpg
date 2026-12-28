CC ?= cc
PKG_CONFIG ?= pkg-config

BUILD_DIR := build
MODULE := $(BUILD_DIR)/libnautilus-image-jpg.so
TEST_CONVERT := $(BUILD_DIR)/test-jpg
TEST_EXTENSION := $(BUILD_DIR)/test-extension

CFLAGS ?= -O2 -g
WARNINGS := -Wall -Wextra -Wpedantic -Wno-unused-parameter

CORE_PKGS := gdk-pixbuf-2.0 gio-2.0
EXTENSION_PKGS := libnautilus-extension-4 $(CORE_PKGS)
CORE_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(CORE_PKGS))
CORE_LIBS := $(shell $(PKG_CONFIG) --libs $(CORE_PKGS))
EXTENSION_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(EXTENSION_PKGS))
EXTENSION_LIBS := $(shell $(PKG_CONFIG) --libs $(EXTENSION_PKGS))
TEST_EXTENSION_LIBS := $(EXTENSION_LIBS) $(shell $(PKG_CONFIG) --libs gmodule-2.0)
EXTENSION_DIR := $(shell $(PKG_CONFIG) --variable=extensiondir libnautilus-extension-4)

DESTDIR ?=
MODULE_DEST := $(DESTDIR)$(EXTENSION_DIR)/$(notdir $(MODULE))

.PHONY: all test check install uninstall clean

all: $(MODULE)

$(BUILD_DIR):
	mkdir -p $@

$(MODULE): src/jpg.c src/jpg.h src/jpg-extension.c | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) $(LDFLAGS) -fPIC -shared \
		$(EXTENSION_CFLAGS) -o $@ \
		src/jpg.c src/jpg-extension.c \
		$(EXTENSION_LIBS) -Wl,--no-undefined

$(TEST_CONVERT): tests/test-jpg.c src/jpg.c src/jpg.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) $(LDFLAGS) -Isrc \
		$(CORE_CFLAGS) -o $@ \
		tests/test-jpg.c src/jpg.c \
		$(CORE_LIBS)

$(TEST_EXTENSION): tests/test-extension.c $(MODULE) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) $(LDFLAGS) \
		$(EXTENSION_CFLAGS) \
		-DIMAGE_JPG_MODULE_PATH='"$(abspath $(MODULE))"' \
		-o $@ tests/test-extension.c \
		$(TEST_EXTENSION_LIBS)

test check: $(TEST_CONVERT) $(TEST_EXTENSION)
	$(TEST_CONVERT)
	$(TEST_EXTENSION)

install: $(MODULE)
	install -Dm755 $(MODULE) $(MODULE_DEST)

uninstall:
	rm -f $(MODULE_DEST)

clean:
	rm -rf $(BUILD_DIR)
