# sudo snap install arduino-cli

ARDUINO_PATH=$(HOME)/.arduino15/packages/arduino
SIM_PATH=$(HOME)/Arduino/Simbuino4Web-patched/hex
SRC_PATH=top_cap

DEPS= \
	$(SRC_PATH)/top_cap.ino \
	$(SRC_PATH)/core.h \
	$(SRC_PATH)/core.cpp \
	$(SRC_PATH)/progmem.h

all: bin/TOP_CAP.HEX

clean:
	rm -rf bin/TOP_CAP.HEX build/*

build/top_cap.ino.hex: $(DEPS)
	clear
	mkdir -p build bin
	$(HOME)/.local/bin/arduino-cli compile \
		--fqbn arduino:avr:uno \
		--libraries "$(HOME)/Arduino/libraries" \
		--build-path build \
		$(SRC_PATH)

bin/TOP_CAP.HEX: build/top_cap.ino.hex
	cp build/top_cap.ino.hex bin/TOP_CAP.HEX
	cp build/top_cap.ino.hex $(SIM_PATH)/

sim: bin/TOP_CAP.HEX stop_sim
	cd $(HOME)/Arduino/Simbuino4Web-patched && bash start.sh &
	xdg-open http://localhost:8000/Index.html?hex=hex/top_cap.ino.hex &

stop_sim:
	fuser -k 8000/tcp || true

.PHONY: all clean sim stop_sim
