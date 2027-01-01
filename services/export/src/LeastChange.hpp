// Internal to the export service: the linear algebra behind "meet what was
// entered and move as little as possible" (SizeEdit.cpp, PositionEdit.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace platypus::exporter {

/// Solves a x = b for a symmetric positive matrix; empty when a condition
/// says nothing new: `least` is the smallest share of it, squared, that the
/// conditions before it may leave over.
inline std::vector<double> solveSymmetric(std::vector<std::vector<double>> a,
                                          std::vector<double> b,
                                          double least = 1e-12) {
    const std::size_t n = b.size();
    for (std::size_t i = 0; i < n; ++i) {
        const double whole = a[i][i];
        for (std::size_t k = 0; k < i; ++k)
            a[i][i] -= a[i][k] * a[i][k];
        if (!(a[i][i] > least * std::max(whole, 1e-6))) return {};
        a[i][i] = std::sqrt(a[i][i]);
        for (std::size_t j = i + 1; j < n; ++j) {
            for (std::size_t k = 0; k < i; ++k)
                a[j][i] -= a[j][k] * a[i][k];
            a[j][i] /= a[i][i];
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t k = 0; k < i; ++k)
            b[i] -= a[i][k] * b[k];
        b[i] /= a[i][i];
    }
    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t k = i + 1; k < n; ++k)
            b[i] -= a[k][i] * b[k];
        b[i] /= a[i][i];
    }
    return b;
}

}  // namespace platypus::exporter
