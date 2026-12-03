// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"
#include <algorithm>
#include <queue>
#include <unordered_set>
#include <utility>

bool DepGraph::add_node(const std::string& name) {
    if (has_node(name)) return false;
    requires_[name] = {};
    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    auto it = requires_.find(from);
    if (it == requires_.end()) return false;
    auto& edges = it->second;
    if (std::find(edges.begin(), edges.end(), to) != edges.end()) return false;
    edges.push_back(to);
    required_by_[to].push_back(from);
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept { return requires_.size(); }

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    static const std::vector<std::string> empty;
    auto it = requires_.find(name);
    return it == requires_.end() ? empty : it->second;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    // Clues:
    //  * Keep a vector<string> path of the gray nodes: push_back when a node
    //    turns gray, pop_back when it turns black. When an edge reaches a
    //    gray node x, the cycle is the part of path from x to the end, then
    //    x again. Check yourself with a>b, a>c, c>a: the answer is
    //    "cycle: a -> c -> a" (b is already finished and must not appear).
    //  * Append a node to *out when it turns BLACK (after its requirements),
    //    never when it turns gray.
    //  * Order of checks for each edge: missing node, then gray (cycle),
    //    then white (visit). Black: skip, that is not a cycle.
    //  * Separators are exactly " -> " (space, dash, greater-than, space).
    if (!has_node(root)) {
        if (error) *error = "unknown: " + root;
        return false;
    }
    enum class Color { White, Gray, Black };
    std::unordered_map<std::string, Color> colors;
    struct Frame {
        std::string node;
        std::size_t next_edge;
    };
    std::vector<Frame> path{{root, 0}};
    std::vector<std::string> order;
    colors[root] = Color::Gray;

    while (!path.empty()) {
        auto& frame = path.back();
        const auto& edges = requirements(frame.node);
        if (frame.next_edge == edges.size()) {
            colors[frame.node] = Color::Black;
            order.push_back(frame.node);
            path.pop_back();
            continue;
        }
        const std::string& next = edges[frame.next_edge++];
        if (!has_node(next)) {
            if (error) *error = "missing: " + next + " (required by " + frame.node + ")";
            return false;
        }
        if (colors[next] == Color::Gray) {
            if (error) {
                *error = "cycle: ";
                std::size_t i = 0;
                while (path[i].node != next) ++i;
                for (; i < path.size(); ++i) *error += path[i].node + " -> ";
                *error += next;
            }
            return false;
        }
        if (colors[next] == Color::White) {
            colors[next] = Color::Gray;
            path.push_back({next, 0});
        }
    }
    if (out) *out = std::move(order);
    return true;
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    // Clues:
    //  * Mark `name` itself as seen before you start, so a cycle can't add
    //    it to the result.
    //  * The order is by (distance, name). Easiest: sort each BFS level
    //    alphabetically before appending it. Sorting the whole result by
    //    name alone loses the nearest-first order.
    //  * std::queue<std::pair<std::string, int>> (node, distance) works, or
    //    process one level (a vector) at a time.
    std::unordered_set<std::string> visited{name};
    std::queue<std::pair<std::string, std::size_t>> pending;
    std::vector<std::pair<std::size_t, std::string>> found;
    pending.emplace(name, 0);
    while (!pending.empty()) {
        auto current = std::move(pending.front());
        pending.pop();
        auto it = required_by_.find(current.first);
        if (it == required_by_.end()) continue;
        for (const auto& dependent : it->second) {
            if (visited.insert(dependent).second) {
                std::size_t distance = current.second + 1;
                pending.emplace(dependent, distance);
                found.emplace_back(distance, dependent);
            }
        }
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> result;
    for (const auto& entry : found) result.push_back(entry.second);
    return result;
}
