# Builds deskstrate-host for macOS (Apple Silicon or Intel: whatever this Mac is).
#   make            build build/deskstrate-host
#   make install    build, copy to ~/Library/Application Support/Deskstrate and (re)start the LaunchAgent.
#                   It uses any HID bridge (current bridge firmware); an older serial bridge is
#                   pinned by serial number (bridge-serial.sh: BRIDGE_SERIAL=..., else the one
#                   installed before, else the only one plugged in, else none)
#   make uninstall  stop and remove the LaunchAgent
#   make cert       once: a self-signed signing certificate, so rebuilds keep Accessibility

ROOT := ../..
BIN := build/deskstrate-host
APP_DIR := $(HOME)/Library/Application Support/Deskstrate
AGENT := $(HOME)/Library/LaunchAgents/com.deskstrate.host.plist
LABEL := gui/$(shell id -u)/com.deskstrate.host
SIGN_ID := Deskstrate Host Signing

$(BIN): main.swift Bridging.h Info.plist ../common/host_policy.h ../common/level_report.h $(ROOT)/components/kvm_proto/include/kvm_proto.h \
		$(ROOT)/components/ds_hid/include/ds_hid.h $(ROOT)/components/usb_ids/include/usb_ids.h
	mkdir -p build
	swiftc -O -cxx-interoperability-mode=default -import-objc-header Bridging.h \
		-Xcc -I../common -Xcc -I$(ROOT)/components/kvm_proto/include \
		-Xcc -I$(ROOT)/components/ds_hid/include -Xcc -I$(ROOT)/components/usb_ids/include \
		-Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist -Xlinker Info.plist \
		main.swift -o $@
	@# Signed with the same certificate every time (make cert), macOS keeps the Accessibility
	@# permission across rebuilds. Without it (CI, or before make cert), ad-hoc sign.
	@if security find-identity -v -p codesigning 2>/dev/null | grep -q '"$(SIGN_ID)"'; then \
		codesign -f -s "$(SIGN_ID)" -i com.deskstrate.host $@; \
	else \
		echo "note: no \"$(SIGN_ID)\" certificate (make cert), so Accessibility must be re-granted after each rebuild"; \
		codesign -f -s - -i com.deskstrate.host $@; \
	fi

install: $(BIN)
	./bridge-serial.sh $(BIN) "$(AGENT)" > build/bridge-serial
	-launchctl bootout $(LABEL) 2>/dev/null && sleep 1
	mkdir -p "$(APP_DIR)" "$(HOME)/Library/Logs/Deskstrate" "$(HOME)/Library/LaunchAgents"
	rm -f "$(APP_DIR)/deskstrate-host"  # a new file: overwriting a signed binary in place can get it killed at launch
	cp $(BIN) "$(APP_DIR)/deskstrate-host"
	sed -e "s|@HOME@|$(HOME)|g" -e "s|@BRIDGE_SERIAL@|$$(cat build/bridge-serial)|g" com.deskstrate.host.plist > "$(AGENT)"
	launchctl bootstrap gui/$(shell id -u) "$(AGENT)"
	@echo "Running (HID bridge, or serial bridge $$(cat build/bridge-serial)). Log: ~/Library/Logs/Deskstrate/host.log"

uninstall:
	-launchctl bootout $(LABEL)
	rm -f "$(AGENT)"

cert:
	./signing-cert.sh
	rm -f $(BIN)  # so the next make signs with it

clean:
	rm -rf build

.PHONY: install uninstall cert clean
