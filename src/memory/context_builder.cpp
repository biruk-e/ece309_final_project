// src/memory/context_builder.cpp — YOU IMPLEMENT. Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    // Clues:
    //  * Heap entries:  MinHeap<std::pair<int, std::size_t>> heap;
    //    std::pair compares .first, then .second, which is exactly
    //    "lowest rank first, then oldest first".
    //  * "The last keep_recent items" start at index items.size() - keep_recent,
    //    but these are unsigned: if keep_recent > items.size() that
    //    subtraction wraps around to a huge number. Handle that case first.
    //  * A vector<bool> keep(items.size(), true) makes the final pass easy:
    //    collect the indices still marked true, in ascending order.
    //  * total_tokens is the sum of the KEPT items; over_budget is
    //    total_tokens > budget.
    ContextPlan plan;
    for (const auto& item : items) plan.total_tokens += item.tokens;
    std::vector<bool> keep(items.size(), true);
    if (plan.total_tokens > budget) {
        MinHeap<std::pair<int, std::size_t>> heap;
        std::size_t recent_start = keep_recent >= items.size() ? 0 : items.size() - keep_recent;
        for (std::size_t i = 0; i < recent_start; ++i) {
            if (items[i].role != Role::System && !items[i].pinned) {
                heap.push({drop_rank(items[i].role), i});
            }
        }
        while (plan.total_tokens > budget && !heap.empty()) {
            std::size_t i = heap.pop().second;
            keep[i] = false;
            plan.total_tokens -= items[i].tokens;
        }
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (keep[i]) plan.keep.push_back(i);
    }
    plan.over_budget = plan.total_tokens > budget;
    return plan;
}
