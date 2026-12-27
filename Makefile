include $(PJDIR)/build.mak
build-probe:
	$(APP_CC) $(APP_CFLAGS) src/phone.c src/probe.c -o probe$(SUFFIX) $(APP_LDFLAGS) $(APP_LDLIBS) $(EXTRA)
build-gui:
	$(APP_CC) $(APP_CFLAGS) src/phone.c src/window.c -mwindows -o VoipLab.exe $(APP_LDFLAGS) $(APP_LDLIBS) $(EXTRA) -liphlpapi -lcomdlg32
