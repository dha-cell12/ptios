include $(THEOS)/makefiles/common.mk
TLINK_ROOTHIDE_RUNTIME ?= 0
TLINK_ROOTLESS_RUNTIME ?= 0
TOOL_NAME = tlinkauto-sdk-examples
tlinkauto-sdk-examples_FILES = main.mm
tlinkauto-sdk-examples_ARCHS = $(ARCHS)
tlinkauto-sdk-examples_CFLAGS = -fobjc-arc -fobjc-arc-exceptions -O2 -DTLINK_ROOTHIDE_RUNTIME=$(TLINK_ROOTHIDE_RUNTIME) -DTLINK_ROOTLESS_RUNTIME=$(TLINK_ROOTLESS_RUNTIME)
tlinkauto-sdk-examples_CCFLAGS = -std=c++14
tlinkauto-sdk-examples_FRAMEWORKS = Foundation
tlinkauto-sdk-examples_INSTALL_PATH = /usr/libexec
ifeq ($(TLINK_ROOTHIDE_RUNTIME),1)
tlinkauto-sdk-examples_CODESIGN_FLAGS = -S../layout/roothide-service-entitlements.plist
endif
include $(THEOS_MAKE_PATH)/tool.mk
