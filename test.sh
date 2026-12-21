#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")"
unset PYTHONOPTIMIZE
export UBSAN_OPTIONS=halt_on_error=1
(cd prebuilt && sha256sum -c SHA256SUMS)
bash test-offline.sh --host
python3 pack.py --prebuilt
(cd release && sha256sum -c SHA256SUMS)
