# Actlotus root build: systemlib + rump kernel components + rc + kernel
#
# Environment knobs:
#   D        NetBSD src/tools checkout (default: the prebuilt opencode dir)

D ?= /data/data/com.termux/files/usr/tmp/opencode

# NetBSD rump component archives (librump, librumpvfs, rumpdev,
# rumpdev_disk, librumpfs_msdos).
RUMP_ARCHIVES ?= \
  $(D)/robj/sys/rump/librump/rumpvfs/librumpvfs.a \
  $(D)/robj/sys/rump/librump/rumpkern/librump.a \
  $(D)/robj/sys/rump/dev/lib/libdisk/librumpdev_disk.a \
  $(D)/robj/sys/rump/librump/rumpdev/librumpdev.a \
  $(D)/robj/sys/rump/fs/lib/libmsdos/librumpfs_msdos.a

# rc binaries (host + i386) from the prebuilt rcbuild tree
RC_HOST ?= $(D)/rcbuild/host/rc
RC_I386 ?= $(D)/rcbuild/i386/rc

.PHONY: all systemlib all-kernel copy-rc check-rump-archives clean

all: check-rump-archives systemlib all-kernel copy-rc

check-rump-archives:
	@for a in $(RUMP_ARCHIVES); do \
		if [ ! -f "$$a" ]; then \
			echo "missing rump archive: $$a"; \
			echo "build the NetBSD rump sources first (see actual/docs/RUMP.md)"; \
			exit 1; \
		fi; \
	done

systemlib:
	$(MAKE) -C systemlib all

all-kernel:
	$(MAKE) -C actual RUMP_LIBS="--whole-archive $(RUMP_ARCHIVES) --no-whole-archive"

copy-rc: all-kernel
	@mkdir -p build/rc/host build/rc/i386
	@if [ -f $(RC_HOST) ]; then cp $(RC_HOST) build/rc/host/rc; fi
	@if [ -f $(RC_I386) ]; then cp $(RC_I386) build/rc/i386/rc; fi

clean:
	$(MAKE) -C systemlib clean
	$(MAKE) -C actual clean
	rm -rf build/rc
