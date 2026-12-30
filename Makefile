MODULE_NAME = terminal
C_CODE = main.c screen.c
ASM_CODE =
CLEAN =
ALL_TARGETS = launcher

LDOPTS = $(STAGING)/lib/libge.a $(STAGING)/lib/libdraw.a $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a
ALL_OBJS = $(STAGING)/lib/libge.a $(STAGING)/lib/libdraw.a $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a

include $(BUILD_HELPERS)/Makefile.user

launcher:
	$(Q)$(MAKE) -C launcher all

install: install-launcher
install-launcher: all
	@mkdir -p $(DESTDIR)/boot
	@cp launcher/launcher.bin $(DESTDIR)/boot/

.PHONY: launcher install-launcher
