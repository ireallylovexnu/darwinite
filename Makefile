.PHONY: all components dpac dpm init installer test install packages clean

PREFIX ?= /usr/local

all: components

components: dpac dpm init installer

dpac:
	cmake -S dpac -B dpac/build -DCMAKE_BUILD_TYPE=Release
	cmake --build dpac/build -j

init:
	cmake -S init -B init/build -DCMAKE_BUILD_TYPE=Release
	cmake --build init/build -j

installer:
	cmake -S installer -B installer/build -DCMAKE_BUILD_TYPE=Release
	cmake --build installer/build -j

dpm:
	cd dpm && dune build --profile release

test: components
	sh dpac/tests/run.sh dpac/build/dpac
	sh init/tests/run.sh init/build/darwinite-init
	cd dpm && dune runtest
	sh tests/e2e.sh dpac/build/dpac dpm/_build/default/bin/dpm.exe
	sh installer/tests/run.sh installer/build/darwinite-installer

install: components
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/sbin
	install -m 755 dpac/build/dpac $(DESTDIR)$(PREFIX)/bin/dpac
	install -m 755 dpm/_build/default/bin/dpm.exe $(DESTDIR)$(PREFIX)/bin/dpm
	ln -sf dpm $(DESTDIR)$(PREFIX)/bin/DPM
	install -m 755 init/build/darwinite-init $(DESTDIR)$(PREFIX)/sbin/darwinite-init
	install -m 755 installer/build/darwinite-installer $(DESTDIR)$(PREFIX)/bin/darwinite-installer

packages: components
	sh tools/package-components.sh

clean:
	rm -rf dpac/build init/build installer/build dpm/_build
