// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <numeric>
#include <random>
#include <stdexcept>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================

TEST(heap_empty_exceptions) {
    MinHeap<int> h;
    bool top_threw = false;
    bool pop_threw = false;
    try { h.top(); } catch (const std::out_of_range&) { top_threw = true; }
    try { h.pop(); } catch (const std::out_of_range&) { pop_threw = true; }
    CHECK(top_threw);
    CHECK(pop_threw);
    CHECK(h.empty());
}

TEST(heap_top_k_boundaries) {
    std::vector<int> values{3, 1, 4, 4, 2};
    CHECK(top_k(values, 0).empty());
    CHECK(top_k(std::vector<int>{}, 5).empty());
    CHECK_EQ(top_k(values, 10), (std::vector<int>{4, 4, 3, 2, 1}));
    CHECK_EQ(top_k(values, 2, std::greater<int>{}), (std::vector<int>{1, 2}));
}

TEST(heap_top_k_benchmark) {
    std::mt19937 rng(309);
    std::uniform_int_distribution<int> dist(0, 1000000);
    std::vector<int> values(100000);
    for (auto& x : values) x = dist(rng);
    auto sorted = values;
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    auto best = top_k(values, 10);
    auto middle = Clock::now();
    std::sort(sorted.begin(), sorted.end(), std::greater<int>{});
    auto end = Clock::now();
    sorted.resize(10);
    CHECK_EQ(best, sorted);
    std::printf("top_k: %.3f ms; full sort: %.3f ms\n",
        std::chrono::duration<double, std::milli>(middle - start).count(),
        std::chrono::duration<double, std::milli>(end - middle).count());
}

TEST(lru_update_and_stats) {
    LruCache<int, int> c(2);
    c.put(1, 10);
    c.put(2, 20);
    c.put(1, 11);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{1, 2}));
    CHECK(c.contains(2));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{1, 2}));
    CHECK_EQ(c.stats().hits, std::size_t{0});
    CHECK_EQ(c.stats().misses, std::size_t{0});
    CHECK_EQ(c.stats().evictions, std::size_t{0});
    REQUIRE(c.get(1));
    CHECK_EQ(*c.get(1), 11);
    CHECK(c.get(3) == nullptr);
    c.put(3, 30);
    CHECK_EQ(c.stats().hits, std::size_t{2});
    CHECK_EQ(c.stats().misses, std::size_t{1});
    CHECK_EQ(c.stats().evictions, std::size_t{1});
    c.clear();
    CHECK_EQ(c.size(), std::size_t{0});
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

TEST(lru_zero_and_one_capacity) {
    LruCache<int, int> zero(0);
    zero.put(1, 1);
    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get(1) == nullptr);
    LruCache<int, int> one(1);
    one.put(1, 1);
    one.put(2, 2);
    CHECK(!one.contains(1));
    CHECK_EQ(one.keys_mru_to_lru(), (std::vector<int>{2}));
    CHECK(one.erase(2));
    CHECK(one.keys_mru_to_lru().empty());
    one.put(3, 3);
    CHECK_EQ(one.keys_mru_to_lru(), (std::vector<int>{3}));
}

TEST(lru_erase_positions) {
    LruCache<int, int> c(5);
    for (int i = 1; i <= 5; ++i) c.put(i, i);
    CHECK(c.erase(5));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 3, 2, 1}));
    CHECK(c.erase(3));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2, 1}));
    CHECK(c.erase(1));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2}));
    CHECK(!c.erase(99));
    CHECK_EQ(c.stats().evictions, std::size_t{0});
}

TEST(bst_removal_and_height) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80, 65}) {
        REQUIRE(t.insert({id, std::to_string(id)}));
    }
    CHECK_EQ(t.height(), std::size_t{4});
    CHECK(!t.insert({50, "duplicate"}));
    REQUIRE(t.find(50));
    CHECK_EQ(t.find(50)->text, std::string("50"));
    CHECK(t.remove(20));
    CHECK(t.remove(30));
    CHECK(t.remove(50));
    CHECK(!t.remove(50));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{40, 60, 65, 70, 80}));
    CHECK_EQ(t.size(), ids.size());
    t.clear();
    CHECK_EQ(t.height(), std::size_t{0});
}

TEST(bst_height_measurement) {
    std::vector<std::uint64_t> ids(1000);
    std::iota(ids.begin(), ids.end(), 1);
    MemoryIndex sequential;
    MemoryIndex shuffled;
    for (auto id : ids) REQUIRE(sequential.insert({id, ""}));
    std::mt19937 rng(309);
    std::shuffle(ids.begin(), ids.end(), rng);
    for (auto id : ids) REQUIRE(shuffled.insert({id, ""}));
    CHECK_EQ(sequential.height(), std::size_t{1000});
    CHECK(shuffled.height() < sequential.height());
    std::printf("BST heights: sequential=%zu shuffled=%zu\n", sequential.height(), shuffled.height());
}

TEST(ctx_protected_over_budget) {
    std::vector<ContextItem> items{{Role::System, 10, false}, {Role::Tool, 10, true},
        {Role::Tool, 10, false}, {Role::Assistant, 10, false}, {Role::User, 10, false}};
    auto p = select_context(items, 20, 1);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4}));
    CHECK_EQ(p.total_tokens, std::size_t{30});
    CHECK(p.over_budget);
    p = select_context(items, 50, 0);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 2, 3, 4}));
    CHECK(!p.over_budget);
    p = select_context(items, 0, 99);
    CHECK_EQ(p.keep.size(), items.size());
    CHECK(p.over_budget);
}

TEST(pol_individual_rules) {
    AllowlistPolicy allow({"ls", "git"});
    ArgumentPatternPolicy patterns({"", ";", "rm -rf"});
    ConfirmPolicy confirm({"git"});
    CommandRequest req{"ls", {"-l"}, ""};
    CHECK_EQ(allow.evaluate(req).kind, Decision::Kind::Allow);
    CHECK_EQ(patterns.evaluate(req).kind, Decision::Kind::Allow);
    CHECK_EQ(confirm.evaluate(req).kind, Decision::Kind::Allow);
    req.program = "git";
    CHECK_EQ(confirm.evaluate(req).kind, Decision::Kind::Ask);
    req.args = {"status;"};
    CHECK_EQ(patterns.evaluate(req).kind, Decision::Kind::Deny);
    req = {"rm", {"-rf", "/"}, ""};
    CHECK_EQ(allow.evaluate(req).kind, Decision::Kind::Deny);
    CHECK_EQ(patterns.evaluate(req).kind, Decision::Kind::Deny);
    ManualClock clock;
    RateLimitPolicy zero(0, 10, clock);
    CHECK_EQ(zero.evaluate(req).kind, Decision::Kind::Deny);
    CHECK_EQ(zero.tracked(), std::size_t{0});
}

TEST(pol_nested_chain) {
    CommandRequest req{"git", {"status"}, ""};
    PolicyChain outer;
    CHECK(!outer.add(nullptr));
    CHECK_EQ(outer.evaluate(req).kind, Decision::Kind::Deny);
    auto inner = std::make_unique<PolicyChain>();
    REQUIRE(inner->add(std::make_unique<ConfirmPolicy>(std::vector<std::string>{"git"})));
    REQUIRE(outer.add(std::move(inner)));
    CHECK_EQ(outer.evaluate(req).kind, Decision::Kind::Ask);
    CHECK_EQ(outer.evaluate(req).policy, std::string("confirm"));
    REQUIRE(outer.add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls"})));
    CHECK_EQ(outer.evaluate(req).kind, Decision::Kind::Deny);
    CHECK_EQ(outer.evaluate(req).policy, std::string("allowlist"));
}

TEST(graph_chain_and_errors) {
    DepGraph g;
    for (const auto* name : {"a", "b", "c"}) REQUIRE(g.add_node(name));
    CHECK(!g.add_node("a"));
    REQUIRE(g.add_edge("a", "b"));
    REQUIRE(g.add_edge("b", "c"));
    CHECK(!g.add_edge("a", "b"));
    CHECK(!g.add_edge("unknown", "a"));
    std::vector<std::string> out;
    std::string error;
    REQUIRE(g.order_from("a", &out, &error));
    CHECK_EQ(out, (std::vector<std::string>{"c", "b", "a"}));
    CHECK(!g.order_from("unknown", &out, &error));
    CHECK_EQ(error, std::string("unknown: unknown"));
    REQUIRE(g.add_edge("c", "a"));
    CHECK(!g.order_from("a", &out, &error));
    CHECK_EQ(error, std::string("cycle: a -> b -> c -> a"));
    DepGraph missing;
    REQUIRE(missing.add_node("a"));
    REQUIRE(missing.add_edge("a", "gone"));
    CHECK(!missing.order_from("a", &out, &error));
    CHECK_EQ(error, std::string("missing: gone (required by a)"));
    DepGraph self;
    REQUIRE(self.add_node("x"));
    REQUIRE(self.add_edge("x", "x"));
    CHECK(!self.order_from("x", &out, &error));
    CHECK_EQ(error, std::string("cycle: x -> x"));
}

TEST(graph_dependents_distance) {
    DepGraph g;
    for (const auto* name : {"a", "b", "c", "z"}) REQUIRE(g.add_node(name));
    REQUIRE(g.add_edge("z", "missing"));
    REQUIRE(g.add_edge("b", "missing"));
    REQUIRE(g.add_edge("a", "z"));
    REQUIRE(g.add_edge("c", "b"));
    REQUIRE(g.add_edge("b", "c"));
    CHECK_EQ(g.dependents("missing"), (std::vector<std::string>{"b", "z", "a", "c"}));
    CHECK_EQ(g.dependents("b"), (std::vector<std::string>{"c"}));
}

TEST(index_distinct_words_and_empty) {
    SkillIndex ix;
    ix.add(0, "Word word WORD other");
    ix.add(1, "word");
    REQUIRE(ix.postings("word"));
    CHECK_EQ(*ix.postings("word"), (std::vector<std::size_t>{0, 1}));
    CHECK_EQ(ix.word_count(), std::size_t{2});
    CHECK(ix.postings("missing") == nullptr);
    CHECK(ix.search("", 3).empty());
    CHECK(ix.search("missing", 3).empty());
    CHECK(ix.search("word", 0).empty());
    CHECK_EQ(ix.search("WORD word other", 2), (std::vector<std::size_t>{0, 1}));
}

TEST(index_benchmark) {
    using Clock = std::chrono::steady_clock;
    for (std::size_t n : {100u, 1000u, 5000u}) {
        std::vector<std::string> docs;
        SkillIndex ix;
        for (std::size_t i = 0; i < n; ++i) {
            docs.push_back("skill number " + std::to_string(i) + " group" + std::to_string(i % 100));
            ix.add(i, docs.back());
        }
        std::vector<std::string> queries;
        for (std::size_t i = 0; i < 30; ++i) {
            queries.push_back("group" + std::to_string(i) + " " + std::to_string(i));
        }
        std::vector<std::vector<std::size_t>> indexed, linear;
        auto start = Clock::now();
        for (const auto& q : queries) indexed.push_back(ix.search(q, 5));
        auto middle = Clock::now();
        for (const auto& q : queries) linear.push_back(linear_search(docs, q, 5));
        auto end = Clock::now();
        CHECK_EQ(indexed, linear);
        std::printf("%zu docs: index %.4f ms/query; linear %.4f ms/query\n", n,
            std::chrono::duration<double, std::milli>(middle - start).count() / queries.size(),
            std::chrono::duration<double, std::milli>(end - middle).count() / queries.size());
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
