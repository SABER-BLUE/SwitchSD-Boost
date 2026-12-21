#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")"
unset PYTHONOPTIMIZE
(cd prebuilt && sha256sum -c SHA256SUMS)
python3 tools/test_idle166_tuning.py
python3 tools/verify_idle166.py --host
(cd prebuilt/Direct-R9 && sha256sum -c SHA256SUMS)
python3 tools/verify_direct_r9.py
