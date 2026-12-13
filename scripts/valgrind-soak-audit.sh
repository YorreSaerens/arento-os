#!/bin/bash
# SPDX-FileCopyrightText: 2026 Yorre Saerens
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs Valgrind leak-check & soak audit on Arento OS test binary
set -euo pipefail
BIN="${1:-build/test_arento}"
QT_QPA_PLATFORM=offscreen valgrind \
  --leak-check=full \
  --show-leak-kinds=definite \
  --errors-for-leak-kinds=definite \
  --error-exitcode=1 \
  --track-origins=yes \
  "$BIN"
