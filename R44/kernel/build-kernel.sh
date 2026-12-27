#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")"
echo "aa173095f970a1b2bd645f0683394201294f9d6206a6a2c4495017ff82be4dce  ams.tar.gz" | sha256sum -c -
d=$(mktemp -d)
echo "Build directory: $d"
tar -xzf ams.tar.gz --strip-components=1 -C "$d"
patch -d "$d" -p1 --batch <SleepTrace.patch
make -C "$d/mesosphere" -j6 nx_release ATMOSPHERE_GIT_BRANCH=master ATMOSPHERE_GIT_REVISION=master-4e3f37038-sleeptrace ATMOSPHERE_GIT_HASH=4e3f37038d9e82dd
cp "$d"/mesosphere/out/*/release/mesosphere.bin mesosphere.bin
sha256sum mesosphere.bin
