// SPDX-FileCopyrightText: 2026 Yorre Saerens
// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone libFuzzer target: clang++ -fsanitize=fuzzer,address tests/fuzz_parsers.cpp ...
#include "qualityguard.h"
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const QByteArray buf(reinterpret_cast<const char *>(data), static_cast<int>(size));
    QualityGuard::fuzzAllParsers(buf);
    return 0;
}
