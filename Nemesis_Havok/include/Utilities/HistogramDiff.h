#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace nemesis
{
    enum class DiffOp
    {
        EQUAL,
        DELETE,
        INSERT
    };

    template <typename T>
    struct DiffEdit
    {
        DiffOp Op;
        size_t OrigIndex;
        size_t ModIndex;
        const T* Value;
    };

    template <typename T>
    struct DiffHunk
    {
        size_t OrigStart = 0;
        size_t OrigCount = 0;
        std::vector<T> ModItems;
    };

    // Histogram Diff (Patience-style lowest-frequency anchoring + LIS)
    // with Myers shortest-edit-script fallback for non-unique gaps.
    struct HistogramDiff
    {
    private:
        static constexpr size_t MAX_CHAIN_LENGTH = 64;

        template <typename T>
        static void MyersRange(const std::vector<T>& a,
                               size_t a0,
                               size_t a1,
                               const std::vector<T>& b,
                               size_t b0,
                               size_t b1,
                               std::vector<DiffEdit<T>>& out)
        {
            const size_t n = a1 - a0;
            const size_t m = b1 - b0;

            if (n == 0)
            {
                for (size_t j = 0; j < m; ++j)
                {
                    out.push_back({DiffOp::INSERT, a0, b0 + j, &b[b0 + j]});
                }
                return;
            }

            if (m == 0)
            {
                for (size_t i = 0; i < n; ++i)
                {
                    out.push_back({DiffOp::DELETE, a0 + i, b0, &a[a0 + i]});
                }
                return;
            }

            const int N      = static_cast<int>(n);
            const int M      = static_cast<int>(m);
            const int max_d  = N + M;
            const int offset = max_d;

            std::vector<int> v(2 * max_d + 1, 0);
            std::vector<std::vector<int>> trace;

            int final_d = 0;
            bool found  = false;

            for (int d = 0; d <= max_d && !found; ++d)
            {
                if (d == 0)
                {
                    trace.emplace_back();
                }
                else
                {
                    int radius = d - 1;
                    trace.emplace_back(v.begin() + (offset - radius), v.begin() + (offset + radius + 1));
                }

                for (int k = -d; k <= d; k += 2)
                {
                    int x;

                    if (k == -d || (k != d && v[k - 1 + offset] < v[k + 1 + offset]))
                    {
                        x = v[k + 1 + offset];
                    }
                    else
                    {
                        x = v[k - 1 + offset] + 1;
                    }

                    int y = x - k;

                    while (x < N && y < M && a[a0 + static_cast<size_t>(x)] == b[b0 + static_cast<size_t>(y)])
                    {
                        ++x;
                        ++y;
                    }

                    v[k + offset] = x;

                    if (x >= N && y >= M)
                    {
                        final_d = d;
                        found   = true;
                        break;
                    }
                }
            }

            std::vector<DiffEdit<T>> rev_edits;
            int x = N;
            int y = M;

            for (int d = final_d; d > 0; --d)
            {
                const auto& prev_v = trace[static_cast<size_t>(d)];
                int prev_offset    = d - 1;
                int k              = x - y;
                int prev_k;

                if (k == -d || (k != d && prev_v[k - 1 + prev_offset] < prev_v[k + 1 + prev_offset]))
                {
                    prev_k = k + 1;
                }
                else
                {
                    prev_k = k - 1;
                }

                int prev_x = prev_v[prev_k + prev_offset];
                int prev_y = prev_x - prev_k;

                while (x > prev_x && y > prev_y)
                {
                    --x;
                    --y;
                    rev_edits.push_back({DiffOp::EQUAL,
                                         a0 + static_cast<size_t>(x),
                                         b0 + static_cast<size_t>(y),
                                         &a[a0 + static_cast<size_t>(x)]});
                }

                if (x == prev_x)
                {
                    --y;
                    rev_edits.push_back({DiffOp::INSERT,
                                         a0 + static_cast<size_t>(x),
                                         b0 + static_cast<size_t>(y),
                                         &b[b0 + static_cast<size_t>(y)]});
                }
                else
                {
                    --x;
                    rev_edits.push_back({DiffOp::DELETE,
                                         a0 + static_cast<size_t>(x),
                                         b0 + static_cast<size_t>(y),
                                         &a[a0 + static_cast<size_t>(x)]});
                }
            }

            while (x > 0 && y > 0)
            {
                --x;
                --y;
                rev_edits.push_back({DiffOp::EQUAL,
                                     a0 + static_cast<size_t>(x),
                                     b0 + static_cast<size_t>(y),
                                     &a[a0 + static_cast<size_t>(x)]});
            }

            for (auto it = rev_edits.rbegin(); it != rev_edits.rend(); ++it)
            {
                out.push_back(*it);
            }
        }

        template <typename T>
        static void DiffRange(const std::vector<T>& a,
                              size_t a0,
                              size_t a1,
                              const std::vector<T>& b,
                              size_t b0,
                              size_t b1,
                              std::vector<DiffEdit<T>>& out)
        {
            // Strip common prefix
            while (a0 < a1 && b0 < b1 && a[a0] == b[b0])
            {
                out.push_back({DiffOp::EQUAL, a0, b0, &a[a0]});
                ++a0;
                ++b0;
            }

            // Strip common suffix (defer emitting until after middle)
            size_t suffix_len = 0;

            while (a0 < a1 && b0 < b1 && a[a1 - 1] == b[b1 - 1])
            {
                --a1;
                --b1;
                ++suffix_len;
            }

            if (a0 == a1)
            {
                for (size_t j = b0; j < b1; ++j)
                {
                    out.push_back({DiffOp::INSERT, a0, j, &b[j]});
                }
            }
            else if (b0 == b1)
            {
                for (size_t i = a0; i < a1; ++i)
                {
                    out.push_back({DiffOp::DELETE, i, b0, &a[i]});
                }
            }
            else
            {
                // Build frequency histogram of elements in A[a0..a1)
                std::unordered_map<T, std::vector<size_t>> a_positions;
                a_positions.reserve(a1 - a0);

                for (size_t i = a0; i < a1; ++i)
                {
                    auto& pos = a_positions[a[i]];

                    if (pos.size() <= MAX_CHAIN_LENGTH)
                    {
                        pos.push_back(i);
                    }
                }

                // Find the lowest-occurrence common region (Histogram diff)
                size_t best_a_start = 0;
                size_t best_b_start = 0;
                size_t best_len     = 0;
                size_t best_count   = std::numeric_limits<size_t>::max();
                bool has_anchor     = false;

                for (size_t j = b0; j < b1;)
                {
                    auto it = a_positions.find(b[j]);

                    if (it == a_positions.end() || it->second.size() > MAX_CHAIN_LENGTH)
                    {
                        ++j;
                        continue;
                    }

                    const auto& positions = it->second;
                    size_t next_j         = j + 1;

                    for (size_t a_pos : positions)
                    {
                        size_t cur_a = a_pos;
                        size_t cur_b = j;

                        // Extend backwards
                        while (cur_a > a0 && cur_b > b0 && a[cur_a - 1] == b[cur_b - 1])
                        {
                            --cur_a;
                            --cur_b;
                        }

                        // Extend forwards
                        size_t end_a = a_pos + 1;
                        size_t end_b = j + 1;

                        while (end_a < a1 && end_b < b1 && a[end_a] == b[end_b])
                        {
                            ++end_a;
                            ++end_b;
                        }

                        size_t run_len = end_a - cur_a;

                        // Compute minimum occurrence count within this matching region
                        size_t min_cnt = positions.size();

                        for (size_t k = cur_a; k < end_a; ++k)
                        {
                            auto kit = a_positions.find(a[k]);

                            if (kit != a_positions.end() && kit->second.size() < min_cnt)
                            {
                                min_cnt = kit->second.size();
                            }
                        }

                        if (!has_anchor || min_cnt < best_count
                            || (min_cnt == best_count && run_len > best_len))
                        {
                            has_anchor   = true;
                            best_a_start = cur_a;
                            best_b_start = cur_b;
                            best_len     = run_len;
                            best_count   = min_cnt;
                        }

                        if (end_b > next_j)
                        {
                            next_j = end_b;
                        }
                    }

                    j = next_j;
                }

                if (has_anchor && best_len > 0)
                {
                    DiffRange(a, a0, best_a_start, b, b0, best_b_start, out);

                    for (size_t k = 0; k < best_len; ++k)
                    {
                        out.push_back({DiffOp::EQUAL, best_a_start + k, best_b_start + k, &a[best_a_start + k]});
                    }

                    DiffRange(a, best_a_start + best_len, a1, b, best_b_start + best_len, b1, out);
                }
                else
                {
                    MyersRange(a, a0, a1, b, b0, b1, out);
                }
            }

            // Emit common suffix
            for (size_t k = 0; k < suffix_len; ++k)
            {
                out.push_back({DiffOp::EQUAL, a1 + k, b1 + k, &a[a1 + k]});
            }
        }

    public:
        template <typename T>
        static std::vector<DiffEdit<T>> ComputeEdits(const std::vector<T>& orig, const std::vector<T>& mod)
        {
            std::vector<DiffEdit<T>> edits;
            edits.reserve(std::max(orig.size(), mod.size()));
            DiffRange(orig, 0, orig.size(), mod, 0, mod.size(), edits);
            return edits;
        }

        template <typename T>
        static std::vector<DiffHunk<T>> ComputeHunks(const std::vector<T>& orig, const std::vector<T>& mod)
        {
            auto edits = ComputeEdits(orig, mod);
            std::vector<DiffHunk<T>> hunks;

            size_t i = 0;

            while (i < edits.size())
            {
                if (edits[i].Op == DiffOp::EQUAL)
                {
                    ++i;
                    continue;
                }

                DiffHunk<T> hunk;
                hunk.OrigStart = edits[i].OrigIndex;
                hunk.OrigCount = 0;

                while (i < edits.size() && edits[i].Op != DiffOp::EQUAL)
                {
                    if (edits[i].Op == DiffOp::DELETE)
                    {
                        ++hunk.OrigCount;
                    }
                    else if (edits[i].Op == DiffOp::INSERT)
                    {
                        hunk.ModItems.push_back(*edits[i].Value);
                    }

                    ++i;
                }

                hunks.push_back(std::move(hunk));
            }

            return hunks;
        }
    };
}
