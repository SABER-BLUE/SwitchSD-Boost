set -e
cd overlay
mkdir -p build
export DEVKITPRO=$HOME/ssb47/opt/devkitpro
prefix=$(mktemp -d)
cp $DEVKITPRO/devkitA64/libexec/gcc/*/*/cc1plus "$prefix/"
lib=$HOME/ssb47/base/usr/lib/x86_64-linux-gnu
$HOME/ssb47/patchtool/bin/patchelf --set-interpreter "$lib/ld-linux-x86-64.so.2" --set-rpath "$lib" "$prefix/cc1plus"
export COMPILER_PATH=$prefix
sed -e 's/elf-g++/elf-gcc -B"$COMPILER_PATH\/"/' -e 's/-lnx/-lstdc++ -lnx/' offline.sh >build/local.sh
sed -i '/^cd /d' build/local.sh
bash build/local.sh
