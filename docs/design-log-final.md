# Final Project Design Log
**Author:** Biruk Kebede · **P2 code used:** instructor reference · **P3 code used:** my own.
**Tools used:** I used CMake, GCC, CTest, and WSL for compiling and testing the project locally.

## 1. LRU cache: why get and put are O(1)
<!-- List every pointer change in (a) a get() hit on a middle node and
     (b) a put() that evicts. Then argue O(1). -->
In order to avoid scanning the list, I used an unordered map with keys that map to each node in the list. This was done using a doubly linked list where the head is the most recently used entry and the tail is the least recently used.

The pointer changes below represent what happens for a get() hit on a middle node X. P and N represent the previous and next nodes respectively; H is the current head.

1. P->next = N
2. N->prev = P
3. X->prev = nullptr
4. X->next = H
5. H->prev = X
6. head_ = X

These steps move X without needing to allocate or delete a node. It's worth noting that a hit on the head doesn't require any pointer changes.

For a put() that evicts during insertion, the pointers are updated in two stages. First the least recently used node (the tail) is detached. This is done using `victim->prev->next = nullptr` and `tail_ = victim->prev`. Then, a new node is attached at the head which is done using `node->prev = nullptr`, `node->next = head_`, `head_->prev = node`, `head_ = node`.

Performing get() during a successful hit on a non-head node requires four operations: finding a node using the hash map, detaching the node from the linked list, moving the node to the head, and returning the pointer to its value. The first operation has a time complexity of O(1) on average, while the other three have O(1) guaranteed. Thus, adding all of the time complexities gives an average time complexity of O(1) for the whole function.

On the other hand, a put() that requires eviction requires 8 main operations. These are shown below along with their corresponding time complexity:

| Operation | Time Complexity |
| --- | --- |
| Checking if the new key exists | O(1) average |
| Allocating a new node | O(1) |
| Identifying the victim using `tail_` | O(1) |
| Removing the victim from the map | O(1) average |
| Detaching the victim | O(1) |
| Deleting the victim | O(1) |
| Inserting the new entry into the map | O(1) amortized average |
| Attaching the new node at the head | O(1) |

Because all of the operations above take constant time on average, the total time complexity of `put()` when eviction is required is amortized O(1) on average.

## 2. Heap and top_k
<!-- Why is top_k O(n log k)? One measurement against a full sort. -->
`top_k` returns the largest k elements from a collection in descending order. A naive approach to peforming this task is to sort the entire collection of elements and then return the top k elements post-sorting. However, this is inefficient because it requires O(n log n) time even though we only need a small subset of elements. Instead, we can maintain a min-heap of at most k elements. A min-heap is used because we want immediate access to the smallest of the elements we have decided to keep if we see one that is larger than it and need to replace it.

When calculating the time complexity of `top_k` with this more efficient implementation, there are two variables that are important. The number of elements in the the input n, and the number of largest elements we want to retrieve k.

Since the min-heap never contains more than k elements, it has a height that is proportional to log k instead of log n. This delivers the time complexities shown in the table below for their corresponding operations.

| Operation | Time Complexity |
| --- | --- |
| Examining every input element | O(n) |
| Checking the heap's root | O(1) per element |
| Inserting an element into the heap | O(log k) |
| Removing the heap's root | O(log k) |
| Popping all remaining k elements | O(k log k) |
| Reversing the resulting vector | O(k) |

The worst case requires heap manipulation for every element which makes processing the input have a time complexity of O(n log k). Removing the remaining elements and reversing them takes O(k log k + k) which gives an overall time complexity of O(n log k + k log k + k). Assuming a k between 2 and n, this simplifies to O(n log k).

The measurements from a local test I performed on 100,000 random with k = 10 were 7.309 ms for `top_k` and 57.270 ms for a full sort. This means that the heap approach was approximately 7.84 times faster! The test also verified that both produced the exact same ten elements.


## 3. BST height
<!-- Your printed heights for ids 1..1000 inserted in order vs. shuffled.
     Why do sequential ids degenerate the tree, what does it do to find(),
     and what would fix it? -->

Inserting increasing elements sequentially in a binary search tree can result in unwanted degenerate trees that have a height of n, where n is the number of inserted elements. This happens because the next element is always greater than the previously inserted one and is thus always inserted to the right of the lowest node. A balanced tree has a height of O(log n). Because find() moves level by level, its time complexity for a degenerate versus balanced tree is summarized by the table below.

| Tree Shape | Height | Worst-case `find()`|
|---|---|---|
| Balanced | O(log n) | O(log n) |
| Degenerate | n | O(n) |

Although an ordinary binary search tree doesn't guarantee balancing like an AVL does, simply inserting in shuffled order can significantly reduce the height of the tree and thus speed up find(). I performed a test that inserted a 1000 values into a BST in sequential order and then did the same in shuffled order. This resulted in a height of 1000 and 25 respectively, which is a 97.5% reduction in height.

## 4. Three colors in DFS
<!-- Why gray and black must be different. Give a small graph where a
     visited/not-visited DFS would report a cycle that is not there. -->
White, gray, and black represent a node that has not been explored yet, a node that is currently being explored, and a node that has been fully explored respectively. An edge to a gray node indicates a cycle because that node is alrady on the active path. An edge to a black node, however, does not indicate a cycle.

An example is a graph where A requires B and C, with both B and C requiring D. The DFS finishes D while exploring B. Later, when it reaches D again through C, a two-color algorithm that treats every visited node as the same would incorrectly report a cycle. Using three colors solves this issue because D is black and can be skipped. Using post-order traversal produces the valid order for loading: D, B, C, A.
## 5. Inverted index vs. linear scan
<!-- Your timing table at 100 / 1,000 / 5,000 documents, and what the trend
     shows. -->

Below is my timing table at 100, 1000, and 5000 documents.

| documents | index (ms/query) | linear (ms/query) |
|---|---|---|
| 100 | 0.0462 | 1.1612 |
| 1,000 | 0.0590 | 11.0246 |
| 5,000 | 0.0819 | 54.5575 |

The trend shows that linear search time increases much faster than indexed search time as the collection grows. This is because linear search examines every document whereas indexed search only examines the posting lists that are associated with the query words. The indexed search was approximately 666 times faster than the linear search time at 5000 documents. The benefit of this search method can vary depending on how common the word is as a very common word might still have a long posting list. These measurements exclude index construction which requires more time and storage.

## 6. Threat model
<!-- 3–5 sentences: what does the default policy chain defend against, and
     what does it NOT? (Hint: python3 is on the allowlist.) -->

The policy chain is designed to reject programs that aren't on the allowlist, block forbidden command patterns, require user confirmation for certain programs, and limit the frequency of requests. All of these policies work together to reduce the likelihood of potentially dangerous commands being accepted. However, it is important to note that having a program such as `python3` on the allowlist does not guarantee safety because the program has the ability to perform all sorts of harmful operations. User confirmation and rate limiting are not substitutes for sandboxing and explicitly restricting filesystem permissions. Although these risks exist in real command execution, this project simulates all commands and never actually executes them.

## 7. What I would design differently

The main thing I would design differently would be to use an AVL tree since memory IDs are assigned sequentially. Despite the additional height of bookeeping and rotation logic, balancing would significantly improve the performance of lookup for larger memory stores.