#pragma once

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <deque>
#include <functional>
#include <iostream>
#include <list>
#include <map>
#include <numeric>
#include <optional>
#include <queue>
#include <random>
#include <set>
#include <stack>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace std;

struct ListNode {
    int val;
    ListNode* next;
    ListNode(int value = 0, ListNode* nextNode = nullptr) : val(value), next(nextNode) {}
};

struct TreeNode {
    int val;
    TreeNode* left;
    TreeNode* right;
    TreeNode(int value = 0, TreeNode* l = nullptr, TreeNode* r = nullptr)
        : val(value), left(l), right(r) {}
};

struct Node {
    int val;
    Node* next = nullptr;
    Node* random = nullptr;
    explicit Node(int value) : val(value) {}
};

inline int checks = 0;
#define CHECK(...) do { \
    ++checks; \
    if (!(__VA_ARGS__)) throw runtime_error(string("check failed at line ") + \
        to_string(__LINE__) + ": " + #__VA_ARGS__); \
} while (false)

// Own original and newly returned nodes once. Destruction does not follow links,
// so shared tails, cycles and detached nodes can be cleaned up safely in tests.
class Arena {
    unordered_set<ListNode*> lists;
    unordered_set<TreeNode*> trees;
    unordered_set<Node*> randoms;
public:
    Arena() = default;
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    ~Arena() {
        for (auto p : lists) delete p;
        for (auto p : trees) delete p;
        for (auto p : randoms) delete p;
    }
    ListNode* list(initializer_list<int> values) {
        ListNode dummy;
        ListNode* tail = &dummy;
        for (int value : values) {
            tail->next = new ListNode(value);
            tail = tail->next;
            lists.insert(tail);
        }
        return dummy.next;
    }
    void adoptList(ListNode* head) {
        unordered_set<ListNode*> seen;
        while (head && seen.insert(head).second) {
            lists.insert(head);
            head = head->next;
        }
    }
    TreeNode* tree(initializer_list<optional<int>> values) {
        vector<optional<int>> input(values);
        if (input.empty() || !input[0]) return nullptr;
        auto make = [&](int val) { auto p = new TreeNode(val); trees.insert(p); return p; };
        TreeNode* root = make(*input[0]);
        queue<TreeNode*> q;
        q.push(root);
        size_t i = 1;
        while (i < input.size() && !q.empty()) {
            TreeNode* cur = q.front(); q.pop();
            if (input[i]) { cur->left = make(*input[i]); q.push(cur->left); }
            ++i;
            if (i < input.size() && input[i]) { cur->right = make(*input[i]); q.push(cur->right); }
            ++i;
        }
        return root;
    }
    void adoptTree(TreeNode* root) {
        vector<TreeNode*> pending;
        unordered_set<TreeNode*> seen;
        if (root) pending.push_back(root);
        while (!pending.empty()) {
            TreeNode* p = pending.back(); pending.pop_back();
            if (!seen.insert(p).second) continue;
            trees.insert(p);
            if (p->left) pending.push_back(p->left);
            if (p->right) pending.push_back(p->right);
        }
    }
    Node* randomList(initializer_list<int> values, initializer_list<int> targets) {
        vector<Node*> nodes;
        for (int value : values) {
            auto p = new Node(value);
            randoms.insert(p);
            nodes.push_back(p);
        }
        vector<int> indices(targets);
        CHECK(nodes.size() == indices.size());
        for (size_t i = 0; i < nodes.size(); ++i) {
            nodes[i]->next = i + 1 < nodes.size() ? nodes[i + 1] : nullptr;
            nodes[i]->random = indices[i] < 0 ? nullptr : nodes.at(indices[i]);
        }
        return nodes.empty() ? nullptr : nodes[0];
    }
    void adoptRandom(Node* head) {
        unordered_set<Node*> seen;
        while (head && seen.insert(head).second) {
            randoms.insert(head);
            head = head->next;
        }
    }
};

inline vector<ListNode*> listNodes(ListNode* head) {
    vector<ListNode*> result;
    unordered_set<ListNode*> seen;
    while (head) {
        CHECK(seen.insert(head).second); // A result that unexpectedly has a cycle fails.
        result.push_back(head);
        head = head->next;
    }
    return result;
}

inline vector<int> listValues(ListNode* head) {
    vector<int> result;
    for (auto p : listNodes(head)) result.push_back(p->val);
    return result;
}

inline vector<int> preorderValues(TreeNode* root) {
    vector<int> result;
    if (!root) return result;
    vector<TreeNode*> pending{root};
    unordered_set<TreeNode*> seen;
    while (!pending.empty()) {
        auto p = pending.back(); pending.pop_back();
        CHECK(seen.insert(p).second);
        result.push_back(p->val);
        if (p->right) pending.push_back(p->right);
        if (p->left) pending.push_back(p->left);
    }
    return result;
}

inline vector<int> inorderValues(TreeNode* root) {
    vector<int> result;
    function<void(TreeNode*)> visit = [&](TreeNode* p) {
        if (!p) return;
        visit(p->left);
        result.push_back(p->val);
        visit(p->right);
    };
    visit(root);
    return result;
}

inline int balancedHeight(TreeNode* root) {
    if (!root) return 0;
    int left = balancedHeight(root->left), right = balancedHeight(root->right);
    CHECK(abs(left - right) <= 1);
    return 1 + max(left, right);
}

template<class T> vector<vector<T>> canonicalGroups(vector<vector<T>> groups) {
    for (auto& group : groups) sort(group.begin(), group.end());
    sort(groups.begin(), groups.end());
    return groups;
}

inline bool palindrome(const string& s) {
    string reversed = s;
    reverse(reversed.begin(), reversed.end());
    return s == reversed;
}

inline int bruteSubarrayCount(const vector<int>& nums, int target) {
    int answer = 0;
    for (int l = 0; l < (int)nums.size(); ++l) {
        long long sum = 0;
        for (int r = l; r < (int)nums.size(); ++r) {
            sum += nums[r];
            answer += sum == target;
        }
    }
    return answer;
}

inline vector<int> randomVector(mt19937& rng, int n, int low, int high) {
    uniform_int_distribution<int> dist(low, high);
    vector<int> values(n);
    for (int& x : values) x = dist(rng);
    return values;
}
