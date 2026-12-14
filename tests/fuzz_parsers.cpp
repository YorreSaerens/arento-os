// SPDX-FileCopyrightText: 2026 Yorre Saerens
// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone libFuzzer target: clang++ -fsanitize=fuzzer,address tests/fuzz_parsers.cpp ...
#include "qualityguard.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (!data || size == 0)
        return 0;
    const qsizetype bounded = static_cast<qsizetype>(std::min<size_t>(size, 1024 * 1024));
    const QByteArray buf(reinterpret_cast<const char *>(data), bounded);
    QualityGuard::fuzzAllParsers(buf);
    return 0;
}
