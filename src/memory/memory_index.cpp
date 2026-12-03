// src/memory/memory_index.cpp — YOU IMPLEMENT. Spec §4.3.

#include "memory/memory_index.h"
#include <algorithm>
#include <utility>
#include <vector>

MemoryIndex::~MemoryIndex() { clear(); }

bool MemoryIndex::insert(MemoryRecord rec) {
    // Clue: memory ids arrive as 1, 2, 3, ..., so the tree is one long right
    // spine. A loop handles 5,000 nodes easily; so does recursion.
    Node* node = root_;
    Node* parent = nullptr;
    while (node != nullptr) {
        if (rec.id == node->rec.id) return false;
        parent = node;
        if (rec.id < node->rec.id) node = node->left;
        else node = node->right;
    }
    Node* new_node = new Node{std::move(rec), nullptr, nullptr};
    if (parent == nullptr) root_ = new_node;
    else if (new_node->rec.id < parent->rec.id) parent->left = new_node;
    else parent->right = new_node;
    ++count_;
    return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    const Node* node = root_;
    while (node != nullptr) {
        if (id == node->rec.id) return &node->rec;
        node = id < node->rec.id ? node->left : node->right;
    }
    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    // Clue: the successor (leftmost node of the right subtree) has no left
    // child but MAY have a right child: that child takes its place.
    // Clue: --count_ exactly once per successful remove. Counting inside
    // the helper AND here double-counts the two-children case.
    // Clue: when the removed node is the root, root_ itself must change.
    Node* node = root_;
    Node* parent = nullptr;
    while (node != nullptr && node->rec.id != id) {
        parent = node;
        if (id < node->rec.id) node = node->left;
        else node = node->right;
    }
    if (node == nullptr) return false;

    if (node->left != nullptr && node->right != nullptr) {
        Node* successor = node->right;
        Node* prev = node;
        while (successor->left != nullptr) {
            prev = successor;
            successor = successor->left;
        }
        node->rec = std::move(successor->rec);
        parent = prev;
        node = successor;
    }

    Node* child = node->left;
    if (child == nullptr) child = node->right;
    if (parent == nullptr) root_ = child;
    else if (parent->left == node) parent->left = child;
    else parent->right = child;
    delete node;
    --count_;
    return true;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    if (root_ == nullptr) return 0;
    std::size_t result = 0;
    std::vector<std::pair<const Node*, std::size_t>> pending{{root_, 1}};
    while (!pending.empty()) {
        const Node* node = pending.back().first;
        std::size_t depth = pending.back().second;
        pending.pop_back();
        result = std::max(result, depth);
        if (node->left != nullptr) pending.emplace_back(node->left, depth + 1);
        if (node->right != nullptr) pending.emplace_back(node->right, depth + 1);
    }
    return result;
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    std::vector<const Node*> pending;
    const Node* node = root_;
    while (node != nullptr || !pending.empty()) {
        while (node != nullptr) {
            pending.push_back(node);
            node = node->left;
        }
        node = pending.back();
        pending.pop_back();
        fn(node->rec);
        node = node->right;
    }
}

void MemoryIndex::clear() {
    // Clue: after freeing the nodes, set root_ = nullptr and count_ = 0, or
    // the destructor frees them a second time.
    std::vector<Node*> pending;
    if (root_ != nullptr) pending.push_back(root_);
    while (!pending.empty()) {
        Node* node = pending.back();
        pending.pop_back();
        if (node->left != nullptr) pending.push_back(node->left);
        if (node->right != nullptr) pending.push_back(node->right);
        delete node;
    }
    root_ = nullptr;
    count_ = 0;
}
