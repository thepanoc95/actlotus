#!/bin/sh
# Fetch the NetBSD rump kernel source subtrees needed to build rumpvfs,
# rumpfs_msdos, rumpfs_nfs and rumpnet for Actual.
#
# This only imports reference/source material; building the freestanding
# i386 rump archives still follows the NetBSD build steps described in
# docs/RUMP.md.  Nothing here is run automatically by the Makefile.
set -eu

cd "$(dirname "$0")/.."
dest="${1:-third_party/netbsd/rump/src}"
ref="${NETBSD_REF:-trunk}"
repo="${NETBSD_REPO:-https://github.com/NetBSD/src.git}"

if [ -e "$dest/.git" ]; then
	echo "import_netbsd_rump: $dest already exists; updating sparse checkout"
	git -C "$dest" fetch --depth 1 origin "$ref"
	git -C "$dest" checkout FETCH_HEAD
else
	mkdir -p "$(dirname "$dest")"
	git clone --filter=blob:none --no-checkout --depth 1 --branch "$ref" \
	    "$repo" "$dest"
	git -C "$dest" sparse-checkout init --cone
	git -C "$dest" sparse-checkout set \
	    sys/rump \
	    sys/fs/msdosfs \
	    sys/fs/nfs \
	    sys/nfs \
	    sys/sys \
	    sys/kern \
	    sys/lib/libkern
	git -C "$dest" checkout
fi

echo "NetBSD rump sources imported under $dest"
echo "See docs/RUMP.md for the cross-build and RUMP_LIBS link steps."
