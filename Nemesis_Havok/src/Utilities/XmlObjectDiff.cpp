#include "Utilities/XmlObjectDiff.h"

#include <algorithm>
#include <string_view>

namespace
{
    std::string_view TrimLeftWs(std::string_view sv) noexcept
    {
        size_t pos = sv.find_first_not_of(" \t");
        return (pos == NOT_FOUND) ? std::string_view{} : sv.substr(pos);
    }

    bool IsHkObjectOpenLine(std::string_view line) noexcept
    {
        auto t = TrimLeftWs(line);
        return t.starts_with("<hkobject>") || t.starts_with("<hkobject ");
    }

    bool IsHkObjectCloseLine(std::string_view line) noexcept
    {
        return TrimLeftWs(line).starts_with("</hkobject>");
    }

    bool IsHkParamOpenLine(std::string_view line, std::string& out_name, bool& out_single_line)
    {
        auto t = TrimLeftWs(line);

        if (!t.starts_with("<hkparam ")) return false;

        constexpr std::string_view name_attr = "name=\"";
        size_t p                             = t.find(name_attr);

        if (p == NOT_FOUND) return false;

        size_t val_start = p + name_attr.size();
        size_t val_end   = t.find('"', val_start);

        if (val_end == NOT_FOUND) return false;

        out_name        = std::string(t.substr(val_start, val_end - val_start));
        out_single_line = (t.find("</hkparam>") != NOT_FOUND)
                          || (t.find("/>") != NOT_FOUND);
        return true;
    }

    bool IsHkParamCloseLine(std::string_view line) noexcept
    {
        return TrimLeftWs(line).starts_with("</hkparam>");
    }

    struct StructuredBlock
    {
        size_t Start = 0;
        size_t Count = 0;
        std::string Name;
        std::string FullText;
    };

    bool TryParseParamBlocks(const VecStr& lines,
                             size_t begin,
                             size_t end,
                             Vec<StructuredBlock>& out_params)
    {
        out_params.clear();
        size_t i = begin;

        while (i < end)
        {
            std::string name;
            bool single_line = false;

            if (!IsHkParamOpenLine(lines[i], name, single_line)) return false;

            if (single_line)
            {
                out_params.push_back(StructuredBlock{i, 1, std::move(name), {}});
                ++i;
                continue;
            }

            size_t start = i;
            int depth    = 1;
            ++i;

            while (i < end && depth > 0)
            {
                std::string nested_name;
                bool nested_single = false;

                if (IsHkParamOpenLine(lines[i], nested_name, nested_single))
                {
                    if (!nested_single) ++depth;
                }
                else if (IsHkParamCloseLine(lines[i]))
                {
                    --depth;
                }

                ++i;
            }

            if (depth != 0) return false;

            out_params.push_back(StructuredBlock{start, i - start, std::move(name), {}});
        }

        return true;
    }

    bool TryParseObjectArray(const VecStr& lines,
                             size_t begin,
                             size_t end,
                             Vec<StructuredBlock>& out_objs)
    {
        out_objs.clear();

        if (begin >= end) return false;

        size_t i = begin;

        while (i < end)
        {
            if (!IsHkObjectOpenLine(lines[i])) return false;

            size_t start = i;
            bool single  = lines[i].find("</hkobject>") != NOT_FOUND;

            if (single)
            {
                out_objs.push_back(StructuredBlock{start, 1, {}, lines[i]});
                ++i;
                continue;
            }

            int depth = 1;
            ++i;

            while (i < end && depth > 0)
            {
                if (IsHkObjectOpenLine(lines[i]))
                {
                    if (lines[i].find("</hkobject>") == NOT_FOUND) ++depth;
                }
                else if (IsHkObjectCloseLine(lines[i]))
                {
                    --depth;
                }

                ++i;
            }

            if (depth != 0) return false;

            std::string full;
            size_t total_len = 0;

            for (size_t k = start; k < i; ++k)
            {
                total_len += lines[k].size() + 1;
            }

            full.reserve(total_len);

            for (size_t k = start; k < i; ++k)
            {
                full.append(lines[k]);
                full.push_back('\n');
            }

            out_objs.push_back(StructuredBlock{start, i - start, {}, std::move(full)});
        }

        return !out_objs.empty();
    }

    void AppendRangeHistogramHunks(const VecStr& orig_lines,
                                   size_t orig_begin,
                                   size_t orig_end,
                                   const VecStr& mod_lines,
                                   size_t mod_begin,
                                   size_t mod_end,
                                   Vec<nemesis::DiffHunk<std::string>>& out_hunks)
    {
        VecStr o_slice(orig_lines.begin() + orig_begin, orig_lines.begin() + orig_end);
        VecStr m_slice(mod_lines.begin() + mod_begin, mod_lines.begin() + mod_end);
        auto sub = nemesis::HistogramDiff::ComputeHunks(o_slice, m_slice);

        for (auto& h : sub)
        {
            h.OrigStart += orig_begin;
            out_hunks.emplace_back(std::move(h));
        }
    }

    int ComputeObjectSimilarity(const VecStr& orig_lines,
                                const StructuredBlock& orig_obj,
                                const VecStr& mod_lines,
                                const StructuredBlock& mod_obj)
    {
        if (orig_obj.Count != mod_obj.Count)
        {
            int matches = 0;

            for (size_t i = 0; i < orig_obj.Count; ++i)
            {
                auto t = TrimLeftWs(orig_lines[orig_obj.Start + i]);

                if (t == "<hkobject>" || t == "</hkobject>" || t == "</hkparam>"
                    || t.find("</hkparam>") == NOT_FOUND)
                {
                    continue;
                }

                for (size_t j = 0; j < mod_obj.Count; ++j)
                {
                    if (orig_lines[orig_obj.Start + i] != mod_lines[mod_obj.Start + j]) continue;

                    ++matches;
                    break;
                }
            }

            return matches;
        }

        int matches = 0;

        for (size_t i = 0; i < orig_obj.Count; ++i)
        {
            auto t = TrimLeftWs(orig_lines[orig_obj.Start + i]);

            if (t == "<hkobject>" || t == "</hkobject>" || t == "</hkparam>"
                || t.find("</hkparam>") == NOT_FOUND)
            {
                continue;
            }

            if (orig_lines[orig_obj.Start + i] != mod_lines[mod_obj.Start + i]) continue;

            ++matches;
        }

        return matches;
    }

    void DiffSingleObject(const VecStr& orig_lines,
                          size_t orig_start,
                          size_t orig_count,
                          const VecStr& mod_lines,
                          size_t mod_start,
                          size_t mod_count,
                          Vec<nemesis::DiffHunk<std::string>>& out_hunks);

    void DiffObjectArrayGap(const VecStr& orig_lines,
                            const Vec<StructuredBlock>& orig_objs,
                            size_t o_begin,
                            size_t o_end,
                            const VecStr& mod_lines,
                            const Vec<StructuredBlock>& mod_objs,
                            size_t m_begin,
                            size_t m_end,
                            size_t orig_end_line,
                            Vec<nemesis::DiffHunk<std::string>>& out_hunks)
    {
        const size_t M = o_end - o_begin;
        const size_t N = m_end - m_begin;

        if (M == 0 && N == 0) return;

        if (M == 0)
        {
            size_t insert_line = (o_begin < orig_objs.size()) ? orig_objs[o_begin].Start : orig_end_line;
            VecStr added;

            for (size_t j = m_begin; j < m_end; ++j)
            {
                const auto& mo = mod_objs[j];
                added.insert(added.end(),
                             mod_lines.begin() + mo.Start,
                             mod_lines.begin() + mo.Start + mo.Count);
            }

            out_hunks.push_back(nemesis::DiffHunk<std::string>{insert_line, 0, std::move(added)});
            return;
        }

        if (N == 0)
        {
            size_t del_start = orig_objs[o_begin].Start;
            const auto& last = orig_objs[o_end - 1];
            size_t del_count = (last.Start + last.Count) - del_start;
            out_hunks.push_back(nemesis::DiffHunk<std::string>{del_start, del_count, {}});
            return;
        }

        if (M == N)
        {
            for (size_t k = 0; k < M; ++k)
            {
                const auto& oo = orig_objs[o_begin + k];
                const auto& mo = mod_objs[m_begin + k];

                if (oo.FullText == mo.FullText) continue;

                DiffSingleObject(orig_lines, oo.Start, oo.Count, mod_lines, mo.Start, mo.Count, out_hunks);
            }

            return;
        }

        if (M * N <= 40000)
        {
            Vec<Vec<int>> sim(M, Vec<int>(N, 0));
            Vec<Vec<int>> dp(M + 1, Vec<int>(N + 1, 0));

            for (size_t i = 0; i < M; ++i)
            {
                const auto& oo = orig_objs[o_begin + i];

                for (size_t j = 0; j < N; ++j)
                {
                    const auto& mo = mod_objs[m_begin + j];
                    sim[i][j]      = (oo.FullText == mo.FullText)
                                         ? 10000
                                         : ComputeObjectSimilarity(orig_lines, oo, mod_lines, mo);
                }
            }

            for (size_t i = M; i-- > 0;)
            {
                for (size_t j = N; j-- > 0;)
                {
                    int best = std::max(dp[i + 1][j], dp[i][j + 1]);

                    if (sim[i][j] > 0)
                    {
                        best = std::max(best, sim[i][j] + dp[i + 1][j + 1]);
                    }

                    dp[i][j] = best;
                }
            }

            size_t i = 0;
            size_t j = 0;

            while (i < M || j < N)
            {
                if (i < M && j < N && sim[i][j] > 0 && dp[i][j] == sim[i][j] + dp[i + 1][j + 1])
                {
                    const auto& oo = orig_objs[o_begin + i];
                    const auto& mo = mod_objs[m_begin + j];

                    if (oo.FullText != mo.FullText)
                    {
                        DiffSingleObject(orig_lines, oo.Start, oo.Count, mod_lines, mo.Start, mo.Count, out_hunks);
                    }

                    ++i;
                    ++j;
                    continue;
                }

                if (i < M && (j == N || dp[i][j] == dp[i + 1][j]))
                {
                    const auto& oo = orig_objs[o_begin + i];
                    out_hunks.push_back(nemesis::DiffHunk<std::string>{oo.Start, oo.Count, {}});
                    ++i;
                    continue;
                }

                size_t insert_line
                    = (o_begin + i < orig_objs.size()) ? orig_objs[o_begin + i].Start : orig_end_line;
                const auto& mo = mod_objs[m_begin + j];
                VecStr added(mod_lines.begin() + mo.Start, mod_lines.begin() + mo.Start + mo.Count);
                out_hunks.push_back(nemesis::DiffHunk<std::string>{insert_line, 0, std::move(added)});
                ++j;
            }

            return;
        }

        VecStr orig_keys;
        orig_keys.reserve(M);

        for (size_t i = o_begin; i < o_end; ++i)
        {
            orig_keys.push_back(orig_objs[i].FullText);
        }

        VecStr mod_keys;
        mod_keys.reserve(N);

        for (size_t j = m_begin; j < m_end; ++j)
        {
            mod_keys.push_back(mod_objs[j].FullText);
        }

        auto obj_hunks       = nemesis::HistogramDiff::ComputeHunks(orig_keys, mod_keys);
        size_t prev_orig_end = 0;
        size_t prev_mod_end  = 0;

        for (const auto& oh : obj_hunks)
        {
            const size_t skipped   = oh.OrigStart - prev_orig_end;
            const size_t mod_start = prev_mod_end + skipped;
            const size_t mod_count = oh.ModItems.size();
            prev_orig_end          = oh.OrigStart + oh.OrigCount;
            prev_mod_end           = mod_start + mod_count;

            DiffObjectArrayGap(orig_lines,
                               orig_objs,
                               o_begin + oh.OrigStart,
                               o_begin + oh.OrigStart + oh.OrigCount,
                               mod_lines,
                               mod_objs,
                               m_begin + mod_start,
                               m_begin + mod_start + mod_count,
                               orig_end_line,
                               out_hunks);
        }
    }

    void DiffObjectArray(const VecStr& orig_lines,
                         const Vec<StructuredBlock>& orig_objs,
                         const VecStr& mod_lines,
                         const Vec<StructuredBlock>& mod_objs,
                         size_t orig_end_line,
                         Vec<nemesis::DiffHunk<std::string>>& out_hunks)
    {
        size_t o_lo = 0;
        size_t o_hi = orig_objs.size();
        size_t m_lo = 0;
        size_t m_hi = mod_objs.size();

        while (o_lo < o_hi && m_lo < m_hi && orig_objs[o_lo].FullText == mod_objs[m_lo].FullText)
        {
            ++o_lo;
            ++m_lo;
        }

        while (o_hi > o_lo && m_hi > m_lo && orig_objs[o_hi - 1].FullText == mod_objs[m_hi - 1].FullText)
        {
            --o_hi;
            --m_hi;
        }

        if (o_lo == o_hi && m_lo == m_hi) return;

        UMap<std::string_view, Pair<size_t, size_t>> orig_counts;
        UMap<std::string_view, Pair<size_t, size_t>> mod_counts;

        for (size_t i = o_lo; i < o_hi; ++i)
        {
            auto& c = orig_counts[orig_objs[i].FullText];
            ++c.first;
            c.second = i;
        }

        for (size_t j = m_lo; j < m_hi; ++j)
        {
            auto& c = mod_counts[mod_objs[j].FullText];
            ++c.first;
            c.second = j;
        }

        Vec<Pair<size_t, size_t>> unique_pairs;

        for (size_t i = o_lo; i < o_hi; ++i)
        {
            auto it_o = orig_counts.find(orig_objs[i].FullText);

            if (it_o == orig_counts.end() || it_o->second.first != 1) continue;

            auto it_m = mod_counts.find(orig_objs[i].FullText);

            if (it_m == mod_counts.end() || it_m->second.first != 1) continue;

            unique_pairs.emplace_back(i, it_m->second.second);
        }

        Vec<Pair<size_t, size_t>> anchors;

        if (!unique_pairs.empty())
        {
            Vec<size_t> tails;
            Vec<size_t> tail_idx;
            Vec<size_t> prev(unique_pairs.size(), NOT_FOUND);

            for (size_t k = 0; k < unique_pairs.size(); ++k)
            {
                size_t mj = unique_pairs[k].second;
                auto it   = std::lower_bound(tails.begin(), tails.end(), mj);
                size_t p  = static_cast<size_t>(it - tails.begin());

                if (p > 0) prev[k] = tail_idx[p - 1];

                if (it == tails.end())
                {
                    tails.push_back(mj);
                    tail_idx.push_back(k);
                    continue;
                }

                *it         = mj;
                tail_idx[p] = k;
            }

            for (size_t cur = tail_idx.back(); cur != NOT_FOUND; cur = prev[cur])
            {
                anchors.push_back(unique_pairs[cur]);
            }

            std::reverse(anchors.begin(), anchors.end());
        }

        size_t cur_o = o_lo;
        size_t cur_m = m_lo;

        for (const auto& [ao, am] : anchors)
        {
            DiffObjectArrayGap(
                orig_lines, orig_objs, cur_o, ao, mod_lines, mod_objs, cur_m, am, orig_end_line, out_hunks);
            cur_o = ao + 1;
            cur_m = am + 1;
        }

        DiffObjectArrayGap(
            orig_lines, orig_objs, cur_o, o_hi, mod_lines, mod_objs, cur_m, m_hi, orig_end_line, out_hunks);
    }

    void DiffSingleObject(const VecStr& orig_lines,
                          size_t orig_start,
                          size_t orig_count,
                          const VecStr& mod_lines,
                          size_t mod_start,
                          size_t mod_count,
                          Vec<nemesis::DiffHunk<std::string>>& out_hunks)
    {
        if (orig_count < 2 || mod_count < 2 || !IsHkObjectOpenLine(orig_lines[orig_start])
            || !IsHkObjectCloseLine(orig_lines[orig_start + orig_count - 1])
            || !IsHkObjectOpenLine(mod_lines[mod_start])
            || !IsHkObjectCloseLine(mod_lines[mod_start + mod_count - 1]))
        {
            AppendRangeHistogramHunks(
                orig_lines, orig_start, orig_start + orig_count, mod_lines, mod_start, mod_start + mod_count, out_hunks);
            return;
        }

        Vec<StructuredBlock> orig_params;
        Vec<StructuredBlock> mod_params;

        if (!TryParseParamBlocks(orig_lines, orig_start + 1, orig_start + orig_count - 1, orig_params)
            || !TryParseParamBlocks(mod_lines, mod_start + 1, mod_start + mod_count - 1, mod_params)
            || orig_params.size() != mod_params.size())
        {
            AppendRangeHistogramHunks(
                orig_lines, orig_start, orig_start + orig_count, mod_lines, mod_start, mod_start + mod_count, out_hunks);
            return;
        }

        for (size_t p = 0; p < orig_params.size(); ++p)
        {
            if (orig_params[p].Name == mod_params[p].Name) continue;

            AppendRangeHistogramHunks(
                orig_lines, orig_start, orig_start + orig_count, mod_lines, mod_start, mod_start + mod_count, out_hunks);
            return;
        }

        if (orig_lines[orig_start] != mod_lines[mod_start])
        {
            out_hunks.push_back(nemesis::DiffHunk<std::string>{orig_start, 1, {mod_lines[mod_start]}});
        }

        for (size_t p = 0; p < orig_params.size(); ++p)
        {
            const auto& op = orig_params[p];
            const auto& mp = mod_params[p];

            if (op.Count == 1 && mp.Count == 1)
            {
                if (orig_lines[op.Start] != mod_lines[mp.Start])
                {
                    out_hunks.push_back(nemesis::DiffHunk<std::string>{op.Start, 1, {mod_lines[mp.Start]}});
                }

                continue;
            }

            if (op.Count < 2 || mp.Count < 2)
            {
                AppendRangeHistogramHunks(
                    orig_lines, op.Start, op.Start + op.Count, mod_lines, mp.Start, mp.Start + mp.Count, out_hunks);
                continue;
            }

            if (orig_lines[op.Start] != mod_lines[mp.Start])
            {
                out_hunks.push_back(nemesis::DiffHunk<std::string>{op.Start, 1, {mod_lines[mp.Start]}});
            }

            const size_t oi_begin = op.Start + 1;
            const size_t oi_end   = op.Start + op.Count - 1;
            const size_t mi_begin = mp.Start + 1;
            const size_t mi_end   = mp.Start + mp.Count - 1;

            if (oi_begin == oi_end && mi_begin == mi_end) continue;

            Vec<StructuredBlock> orig_objs;
            Vec<StructuredBlock> mod_objs;
            const bool orig_empty = (oi_begin == oi_end);
            const bool mod_empty  = (mi_begin == mi_end);
            const bool orig_is_oa = !orig_empty && TryParseObjectArray(orig_lines, oi_begin, oi_end, orig_objs);
            const bool mod_is_oa  = !mod_empty && TryParseObjectArray(mod_lines, mi_begin, mi_end, mod_objs);

            if ((orig_is_oa && mod_is_oa) || (orig_empty && mod_is_oa) || (orig_is_oa && mod_empty))
            {
                DiffObjectArray(orig_lines, orig_objs, mod_lines, mod_objs, oi_end, out_hunks);
                continue;
            }

            AppendRangeHistogramHunks(orig_lines, oi_begin, oi_end, mod_lines, mi_begin, mi_end, out_hunks);
        }
    }
}

Vec<nemesis::DiffHunk<std::string>> nemesis::XmlObjectDiff::ComputeHunks(const VecStr& orig_lines,
                                                                         const VecStr& mod_lines)
{
    Vec<nemesis::DiffHunk<std::string>> hunks;
    DiffSingleObject(orig_lines, 0, orig_lines.size(), mod_lines, 0, mod_lines.size(), hunks);
    return hunks;
}
