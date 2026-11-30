#!/bin/bash
#
# PSXPi - compila tutto da zero e prepara la cartella sdcard/
# Testato su Ubuntu 24.04 (x86_64) con il cross compiler aarch64-linux-gnu.
#
#   sudo apt install git make gcc-aarch64-linux-gnu texinfo
#   ./build.sh
#
set -e
cd "$(dirname "$0")"
ROOT=$PWD
DEPS=$ROOT/deps
PREFIX=${PREFIX:-aarch64-linux-gnu-}
JOBS=${JOBS:-$(nproc)}

# revisioni con cui il progetto e' stato verificato
CIRCLE_STDLIB_REV=4fbab627a86f2bfba1697c1b4d3f310c48be27aa
CIRCLE_REV=7a81e1b480fe7d19fc1fc695b89bff0a0848f44b
PCSX_REV=69dbebafa1bd71e873a054c1751636907044f0fe
FIRMWARE_REV=master

mkdir -p "$DEPS"

# ---------------------------------------------------------------- sorgenti
if [ ! -d "$DEPS/circle-stdlib" ]; then
	git clone https://github.com/smuehlst/circle-stdlib "$DEPS/circle-stdlib"
	(cd "$DEPS/circle-stdlib" && git checkout -q $CIRCLE_STDLIB_REV && git submodule update --init --recursive)
	(cd "$DEPS/circle-stdlib/libs/circle" && git checkout -q $CIRCLE_REV)
	(cd "$DEPS/circle-stdlib/libs/circle" && git apply "$ROOT/patches/circle-jit.patch")
fi
if [ ! -d "$DEPS/pcsx_rearmed" ]; then
	git clone https://github.com/libretro/pcsx_rearmed "$DEPS/pcsx_rearmed"
	(cd "$DEPS/pcsx_rearmed" && git checkout -q $PCSX_REV && git submodule update --init)
	(cd "$DEPS/pcsx_rearmed" && git apply "$ROOT/patches/pcsx-circle.patch")
fi
if [ ! -d "$DEPS/fw" ]; then
	git clone --filter=blob:none --no-checkout --depth 1 -b $FIRMWARE_REV \
		https://github.com/raspberrypi/firmware "$DEPS/fw"
	(cd "$DEPS/fw" && git sparse-checkout set --no-cone /boot/start4.elf /boot/fixup4.dat \
		/boot/bcm2711-rpi-4-b.dtb /boot/bcm2711-rpi-400.dtb /boot/bcm2711-rpi-cm4.dtb \
		/boot/LICENCE.broadcom && git checkout -q)
fi

# ------------------------------------------------- circle + newlib (Pi 4, 64 bit)
CS=$DEPS/circle-stdlib
if [ ! -f "$CS/install/aarch64-none-circle/lib/libcirclenewlib.a" ]; then
	(cd "$CS" && ./configure -r 4 -p $PREFIX -n --kernel-max-size 32 \
		-o NO_SDHOST -o SAVE_VFP_REGS_ON_IRQ)
	# stack del kernel da 1 MB (il ricompilatore usa frame grandi)
	sed -i 's/-DKERNEL_MAX_SIZE=0x2000000$/-DKERNEL_MAX_SIZE=0x2000000 -DKERNEL_STACK_SIZE=0x100000/' \
		"$CS/libs/circle/Config.mk"
	# con la toolchain Linux non usiamo gli header della libstdc++ dell'host
	sed -i -E 's# -isystem "[^"]*include/c\+\+/[^"]*"##g' "$CS/Config.mk"
	(cd "$CS" && make -j$JOBS)
	# libgloss di newlib senza eccezioni C++ (niente unwinder in bare metal)
	LG=$CS/build/circle-newlib/aarch64-none-circle/libgloss
	F=$(grep '^CXXFLAGS = ' "$LG/Makefile" | cut -d= -f2-)
	rm -f "$LG"/circle/*.o
	make -C "$LG" CXXFLAGS="$F -fno-exceptions -fno-threadsafe-statics"
	make -C "$LG" install
fi

# ------------------------------------------------------ core PCSX-ReARMed statico
P=$DEPS/pcsx_rearmed
if [ ! -f "$P/pcsx_rearmed_libretro_circle.a" ]; then
	GCCINC=$(${PREFIX}gcc -print-file-name=include)
	CF="-nostdinc -isystem $ROOT/compat -isystem $CS/install/aarch64-none-circle/include"
	CF="$CF -isystem $CS/include -isystem $GCCINC -isystem $CS/libs/circle/addon -isystem $CS/libs/circle/include"
	CF="$CF -ffreestanding -D_GNU_SOURCE -D__circle__ -fsigned-char"
	make -C "$P" -f Makefile.libretro platform=circle -j$JOBS \
		CC=${PREFIX}gcc CXX=${PREFIX}g++ AR=${PREFIX}ar CIRCLE_CFLAGS="$CF"
fi

# ------------------------------------------------------------------ armstub
make -C "$CS/libs/circle/boot/armstub" armstub8-rpi4.bin PREFIX64=$PREFIX

# ------------------------------------------------------------------ PSXPi
make -C "$ROOT" PSXPI_DEPS="$DEPS" -j$JOBS

# ------------------------------------------------------------ cartella SD
OUT=$ROOT/sdcard
mkdir -p "$OUT/psx/bios" "$OUT/psx/games" "$OUT/psx/saves" "$OUT/psx/states"
cp "$DEPS"/fw/boot/{start4.elf,fixup4.dat,bcm2711-rpi-4-b.dtb,bcm2711-rpi-400.dtb,bcm2711-rpi-cm4.dtb,LICENCE.broadcom} "$OUT/"
cp "$CS/libs/circle/boot/armstub/armstub8-rpi4.bin" "$OUT/"
cp "$ROOT/kernel8-rpi4.img" "$OUT/"
cp "$ROOT"/boot/config.txt "$ROOT"/boot/cmdline.txt "$OUT/"
cp "$ROOT"/boot/LEGGIMI-bios.txt "$OUT/psx/bios/"
cp "$ROOT"/boot/LEGGIMI-giochi.txt "$OUT/psx/games/"
echo
echo "Fatto: copia il contenuto di $OUT nella prima partizione (FAT32) della scheda SD."
