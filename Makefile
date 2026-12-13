.PHONY: all components dpac dpm init installer test clean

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
	installer/build/darwinite-installer --plan nvidia580 >/dev/null

clean:
	rm -rf dpac/build init/build installer/build dpm/_build
