// This file is read by scripts/verify.mjs after documented solutions are extracted.
// Each case can also be exported with its solution as an independent executable.
// Random tests use fixed seeds so failures are reproducible.

// case:1
void test_1() {
    p1::Solution s;
    vector<int> nums{2, 7, 11, 15};
    auto result = s.twoSum(nums, 9);
    CHECK(result.size() == 2);
    CHECK(result[0] != result[1] && nums.at(result[0]) + nums.at(result[1]) == 9);
    nums = {3, 3};
    result = s.twoSum(nums, 6);
    CHECK(result.size() == 2 && result[0] != result[1]);
    nums = {-3, 4, 3, 90};
    result = s.twoSum(nums, 0);
    CHECK(result.size() == 2 && nums.at(result[0]) + nums.at(result[1]) == 0);
}
// endcase

// case:49
void test_49() {
    p49::Solution s;
    vector<string> words{"eat", "tea", "tan", "ate", "nat", "bat"};
    CHECK(canonicalGroups(s.groupAnagrams(words)) == canonicalGroups(vector<vector<string>>{{"eat","tea","ate"},{"tan","nat"},{"bat"}}));
    words = {"", "", "a"};
    CHECK(canonicalGroups(s.groupAnagrams(words)) == canonicalGroups(vector<vector<string>>{{"",""},{"a"}}));
}
// endcase

// case:128
void test_128() {
    p128::Solution s;
    vector<int> nums{100, 4, 200, 1, 3, 2, 2};
    CHECK(s.longestConsecutive(nums) == 4);
    nums.clear(); CHECK(s.longestConsecutive(nums) == 0);
    nums = {INT_MIN, INT_MIN + 1, INT_MAX}; CHECK(s.longestConsecutive(nums) == 2);
    mt19937 rng(128);
    for (int t = 0; t < 150; ++t) {
        nums = randomVector(rng, t % 20, -10, 10);
        set<int> ordered(nums.begin(), nums.end());
        int best = 0, run = 0, previous = -100;
        for (int x : ordered) { run = x == previous + 1 ? run + 1 : 1; best = max(best, run); previous = x; }
        CHECK(s.longestConsecutive(nums) == best);
    }
}
// endcase

// case:283
void test_283() {
    p283::Solution s;
    vector<int> nums{0, 1, 0, 3, 12}; s.moveZeroes(nums);
    CHECK(nums == vector<int>({1,3,12,0,0}));
    nums = {0,0}; s.moveZeroes(nums); CHECK(nums == vector<int>({0,0}));
    nums = {1,0,1}; s.moveZeroes(nums); CHECK(nums == vector<int>({1,1,0}));
}
// endcase

// case:11
void test_11() {
    p11::Solution s;
    vector<int> heights{1,8,6,2,5,4,8,3,7}; CHECK(s.maxArea(heights) == 49);
    heights = {1,1}; CHECK(s.maxArea(heights) == 1);
    mt19937 rng(11);
    for (int t = 0; t < 150; ++t) {
        heights = randomVector(rng, 2 + t % 15, 0, 12);
        int best = 0;
        for (int l = 0; l < (int)heights.size(); ++l) for (int r = l + 1; r < (int)heights.size(); ++r)
            best = max(best, min(heights[l], heights[r]) * (r - l));
        CHECK(s.maxArea(heights) == best);
    }
}
// endcase

// case:15
void test_15() {
    p15::Solution s;
    vector<int> nums{-1,0,1,2,-1,-4};
    CHECK(canonicalGroups(s.threeSum(nums)) == canonicalGroups(vector<vector<int>>{{-1,-1,2},{-1,0,1}}));
    nums = {0,0,0,0}; CHECK(s.threeSum(nums) == vector<vector<int>>({{0,0,0}}));
    mt19937 rng(15);
    for (int t = 0; t < 120; ++t) {
        nums = randomVector(rng, t % 10, -5, 5);
        set<vector<int>> expected;
        for (int i = 0; i < (int)nums.size(); ++i) for (int j = i + 1; j < (int)nums.size(); ++j)
            for (int k = j + 1; k < (int)nums.size(); ++k) if (nums[i] + nums[j] + nums[k] == 0) {
                vector<int> triple{nums[i],nums[j],nums[k]}; sort(triple.begin(), triple.end()); expected.insert(triple);
            }
        auto answer = canonicalGroups(s.threeSum(nums));
        CHECK(answer == vector<vector<int>>(expected.begin(), expected.end()));
    }
}
// endcase

// case:42
void test_42() {
    p42::Solution s;
    vector<int> heights{4,2,0,3,2,5}; CHECK(s.trap(heights) == 9);
    heights = {1,2,3}; CHECK(s.trap(heights) == 0);
    mt19937 rng(42);
    for (int t = 0; t < 180; ++t) {
        heights = randomVector(rng, t % 18, 0, 10);
        int expected = 0;
        for (int i = 0; i < (int)heights.size(); ++i) {
            int left = *max_element(heights.begin(), heights.begin() + i + 1);
            int right = *max_element(heights.begin() + i, heights.end());
            expected += min(left, right) - heights[i];
        }
        CHECK(s.trap(heights) == expected);
    }
}
// endcase

// case:3
void test_3() {
    p3::Solution s;
    CHECK(s.lengthOfLongestSubstring("abba") == 2);
    CHECK(s.lengthOfLongestSubstring("") == 0);
    CHECK(s.lengthOfLongestSubstring("abcabcbb") == 3);
    CHECK(s.lengthOfLongestSubstring(" ") == 1);
}
// endcase

// case:438
void test_438() {
    p438::Solution s;
    CHECK(s.findAnagrams("cbaebabacd", "abc") == vector<int>({0,6}));
    CHECK(s.findAnagrams("abab", "ab") == vector<int>({0,1,2}));
    CHECK(s.findAnagrams("a", "aa").empty());
    CHECK(s.findAnagrams("baa", "aa") == vector<int>({1}));
}
// endcase

// case:560
void test_560() {
    p560::Solution s;
    vector<int> nums{1,-1,1}; CHECK(s.subarraySum(nums, 1) == 3);
    nums = {0,0,0}; CHECK(s.subarraySum(nums, 0) == 6);
    mt19937 rng(560);
    for (int t = 0; t < 200; ++t) {
        nums = randomVector(rng, 1 + t % 15, -4, 4);
        int target = t % 11 - 5;
        CHECK(s.subarraySum(nums, target) == bruteSubarrayCount(nums, target));
    }
}
// endcase

// case:239
void test_239() {
    p239::Solution s;
    vector<int> nums{1,3,-1,-3,5,3,6,7};
    CHECK(s.maxSlidingWindow(nums, 3) == vector<int>({3,3,5,5,6,7}));
    CHECK(s.maxSlidingWindow(nums, 1) == nums);
    mt19937 rng(239);
    for (int t = 0; t < 150; ++t) {
        nums = randomVector(rng, 1 + t % 20, -5, 5);
        int k = 1 + t % nums.size();
        vector<int> expected;
        for (int l = 0; l + k <= (int)nums.size(); ++l)
            expected.push_back(*max_element(nums.begin() + l, nums.begin() + l + k));
        CHECK(s.maxSlidingWindow(nums, k) == expected);
    }
}
// endcase

// case:76
void test_76() {
    p76::Solution s;
    CHECK(s.minWindow("ADOBECODEBANC", "ABC") == "BANC");
    CHECK(s.minWindow("a", "aa").empty());
    CHECK(s.minWindow("aa", "aa") == "aa");
    mt19937 rng(76);
    for (int t = 0; t < 100; ++t) {
        string text, pattern;
        for (int i = 0; i < 1 + t % 9; ++i) text += char('a' + rng() % 3);
        for (int i = 0; i < 1 + t % 3; ++i) pattern += char('a' + rng() % 3);
        int best = INT_MAX;
        array<int, 256> need{};
        for (unsigned char c : pattern) ++need[c];
        for (int l = 0; l < (int)text.size(); ++l) for (int r = l; r < (int)text.size(); ++r) {
            array<int, 256> have{};
            for (int i = l; i <= r; ++i) ++have[(unsigned char)text[i]];
            bool ok = true;
            for (int c = 0; c < 256; ++c) if (have[c] < need[c]) ok = false;
            if (ok) best = min(best, r - l + 1);
        }
        string answer = s.minWindow(text, pattern);
        CHECK(answer.size() == (best == INT_MAX ? 0u : (size_t)best));
        if (!answer.empty()) {
            CHECK(text.find(answer) != string::npos);
            array<int, 256> have{};
            for (unsigned char c : answer) ++have[c];
            for (int c = 0; c < 256; ++c) CHECK(have[c] >= need[c]);
        }
    }
}
// endcase

// case:53
void test_53() {
    p53::Solution s;
    vector<int> nums{-2,1,-3,4,-1,2,1,-5,4}; CHECK(s.maxSubArray(nums) == 6);
    nums = {-3,-1,-2}; CHECK(s.maxSubArray(nums) == -1);
    mt19937 rng(53);
    for (int t = 0; t < 100; ++t) {
        nums = randomVector(rng, 1 + t % 10, -5, 5);
        int best = INT_MIN;
        for (int l = 0; l < (int)nums.size(); ++l) for (int r = l; r < (int)nums.size(); ++r)
            best = max(best, accumulate(nums.begin() + l, nums.begin() + r + 1, 0));
        CHECK(s.maxSubArray(nums) == best);
    }
}
// endcase

// case:56
void test_56() {
    p56::Solution s;
    vector<vector<int>> intervals{{1,3},{2,6},{8,10},{10,12}};
    CHECK(s.merge(intervals) == vector<vector<int>>({{1,6},{8,12}}));
    intervals = {{1,10},{2,3}}; CHECK(s.merge(intervals) == vector<vector<int>>({{1,10}}));
    intervals = {{1,4},{4,5}}; CHECK(s.merge(intervals) == vector<vector<int>>({{1,5}}));
}
// endcase

// case:189
void test_189() {
    p189::Solution s;
    vector<int> nums{1,2,3,4,5,6,7}; s.rotate(nums, 3);
    CHECK(nums == vector<int>({5,6,7,1,2,3,4}));
    nums = {1,2}; s.rotate(nums, 3); CHECK(nums == vector<int>({2,1}));
    s.rotate(nums, 0); CHECK(nums == vector<int>({2,1}));
}
// endcase

// case:238
void test_238() {
    p238::Solution s;
    vector<int> nums{1,2,3,4}; CHECK(s.productExceptSelf(nums) == vector<int>({24,12,8,6}));
    nums = {-1,1,0,-3,3}; CHECK(s.productExceptSelf(nums) == vector<int>({0,0,9,0,0}));
    nums = {0,2,0}; CHECK(s.productExceptSelf(nums) == vector<int>({0,0,0}));
}
// endcase

// case:41
void test_41() {
    p41::Solution s;
    vector<int> nums{3,4,-1,1}; CHECK(s.firstMissingPositive(nums) == 2);
    nums = {1,1}; CHECK(s.firstMissingPositive(nums) == 2);
    mt19937 rng(41);
    for (int t = 0; t < 180; ++t) {
        nums = randomVector(rng, 1 + t % 15, -5, 20);
        set<int> values(nums.begin(), nums.end());
        int expected = 1;
        while (values.count(expected)) ++expected;
        CHECK(s.firstMissingPositive(nums) == expected);
    }
}
// endcase

// case:73
void test_73() {
    p73::Solution s;
    vector<vector<int>> matrix{{1,1,1},{1,0,1},{1,1,1}};
    s.setZeroes(matrix); CHECK(matrix == vector<vector<int>>({{1,0,1},{0,0,0},{1,0,1}}));
    matrix = {{0,1},{2,3}}; s.setZeroes(matrix); CHECK(matrix == vector<vector<int>>({{0,0},{0,3}}));
    matrix = {{1,0,3}}; s.setZeroes(matrix); CHECK(matrix == vector<vector<int>>({{0,0,0}}));
    matrix = {{1},{0},{3}}; s.setZeroes(matrix); CHECK(matrix == vector<vector<int>>({{0},{0},{0}}));
}
// endcase

// case:54
void test_54() {
    p54::Solution s;
    vector<vector<int>> matrix{{1,2,3},{4,5,6},{7,8,9}};
    CHECK(s.spiralOrder(matrix) == vector<int>({1,2,3,6,9,8,7,4,5}));
    matrix = {{1,2,3,4}}; CHECK(s.spiralOrder(matrix) == vector<int>({1,2,3,4}));
    matrix = {{1},{2},{3}}; CHECK(s.spiralOrder(matrix) == vector<int>({1,2,3}));
    matrix = {{1,2,3},{4,5,6}}; CHECK(s.spiralOrder(matrix) == vector<int>({1,2,3,6,5,4}));
}
// endcase

// case:48
void test_48() {
    p48::Solution s;
    vector<vector<int>> matrix{{1,2},{3,4}}, original = matrix;
    s.rotate(matrix); CHECK(matrix == vector<vector<int>>({{3,1},{4,2}}));
    for (int i = 0; i < 3; ++i) s.rotate(matrix);
    CHECK(matrix == original);
    matrix = {{1}}; s.rotate(matrix); CHECK(matrix == vector<vector<int>>({{1}}));
}
// endcase

// case:240
void test_240() {
    p240::Solution s;
    vector<vector<int>> matrix{{1,4,7},{2,5,8},{3,6,9}};
    CHECK(s.searchMatrix(matrix, 5)); CHECK(!s.searchMatrix(matrix, 10));
    CHECK(s.searchMatrix(matrix, 3)); CHECK(!s.searchMatrix(matrix, 0));
}
// endcase

// case:160
void test_160() {
    p160::Solution s;
    Arena a;
    auto common = a.list({8,4,5});
    auto first = a.list({4,1}); first->next->next = common;
    auto second = a.list({5,6,1}); second->next->next->next = common;
    CHECK(s.getIntersectionNode(first, second) == common);
    CHECK(s.getIntersectionNode(a.list({1,2}), a.list({1,2})) == nullptr);
    CHECK(s.getIntersectionNode(nullptr, first) == nullptr);
}
// endcase

// case:206
void test_206() {
    p206::Solution s;
    Arena a;
    auto head = a.list({1,2,3});
    auto original = listNodes(head);
    auto reversed = s.reverseList(head);
    CHECK(listValues(reversed) == vector<int>({3,2,1}));
    reverse(original.begin(), original.end());
    CHECK(listNodes(reversed) == original);
    CHECK(s.reverseList(nullptr) == nullptr);
}
// endcase

// case:234
void test_234() {
    p234::Solution s;
    Arena a;
    auto head = a.list({1,2,3,2,1});
    auto original = listNodes(head);
    CHECK(s.isPalindrome(head)); CHECK(listNodes(head) == original);
    head = a.list({1,2}); original = listNodes(head);
    CHECK(!s.isPalindrome(head)); CHECK(listNodes(head) == original);
    CHECK(s.isPalindrome(a.list({1,2,2,1})));
    CHECK(s.isPalindrome(nullptr));
}
// endcase

// case:141
void test_141() {
    p141::Solution s;
    Arena a;
    auto head = a.list({1,2,3});
    CHECK(!s.hasCycle(head));
    head->next->next->next = head->next; CHECK(s.hasCycle(head));
    auto single = a.list({1}); single->next = single; CHECK(s.hasCycle(single));
    CHECK(!s.hasCycle(nullptr));
}
// endcase

// case:142
void test_142() {
    p142::Solution s;
    Arena a;
    auto head = a.list({3,2,0,-4});
    CHECK(s.detectCycle(head) == nullptr);
    head->next->next->next->next = head->next;
    CHECK(s.detectCycle(head) == head->next);
    auto single = a.list({1}); single->next = single;
    CHECK(s.detectCycle(single) == single);
}
// endcase

// case:21
void test_21() {
    p21::Solution s;
    Arena a;
    auto first = a.list({1,2,4}), second = a.list({1,3,4});
    auto before = listNodes(first), more = listNodes(second);
    before.insert(before.end(), more.begin(), more.end());
    auto merged = s.mergeTwoLists(first, second);
    CHECK(listValues(merged) == vector<int>({1,1,2,3,4,4}));
    auto after = listNodes(merged);
    CHECK(unordered_set<ListNode*>(before.begin(), before.end()) == unordered_set<ListNode*>(after.begin(), after.end()));
    CHECK(s.mergeTwoLists(nullptr, nullptr) == nullptr);
    auto single = a.list({0}); CHECK(s.mergeTwoLists(nullptr, single) == single);
}
// endcase

// case:2
void test_2() {
    p2::Solution s;
    Arena a;
    auto first = a.list({2,4,3}), second = a.list({5,6,4});
    auto answer = s.addTwoNumbers(first, second); a.adoptList(answer);
    CHECK(listValues(answer) == vector<int>({7,0,8}));
    CHECK(listValues(first) == vector<int>({2,4,3}));
    answer = s.addTwoNumbers(a.list({9,9}), a.list({1})); a.adoptList(answer);
    CHECK(listValues(answer) == vector<int>({0,0,1}));
    answer = s.addTwoNumbers(a.list({0}), a.list({0})); a.adoptList(answer);
    CHECK(listValues(answer) == vector<int>({0}));
}
// endcase

// case:19
void test_19() {
    p19::Solution s;
    Arena a;
    CHECK(listValues(s.removeNthFromEnd(a.list({1,2,3,4,5}), 2)) == vector<int>({1,2,3,5}));
    CHECK(s.removeNthFromEnd(a.list({1}), 1) == nullptr);
    CHECK(listValues(s.removeNthFromEnd(a.list({1,2}), 2)) == vector<int>({2}));
}
// endcase

// case:24
void test_24() {
    p24::Solution s;
    Arena a;
    auto head = a.list({1,2,3}); auto original = listNodes(head);
    auto answer = s.swapPairs(head);
    CHECK(listValues(answer) == vector<int>({2,1,3}));
    CHECK(listNodes(answer) == vector<ListNode*>({original[1], original[0], original[2]}));
    CHECK(s.swapPairs(nullptr) == nullptr);
    CHECK(listValues(s.swapPairs(a.list({1,2,3,4}))) == vector<int>({2,1,4,3}));
}
// endcase

// case:25
void test_25() {
    p25::Solution s;
    Arena a;
    auto head = a.list({1,2,3,4,5}); auto original = listNodes(head);
    auto answer = s.reverseKGroup(head, 2);
    CHECK(listValues(answer) == vector<int>({2,1,4,3,5}));
    CHECK(listNodes(answer) == vector<ListNode*>({original[1],original[0],original[3],original[2],original[4]}));
    CHECK(listValues(s.reverseKGroup(a.list({1,2,3,4,5}), 3)) == vector<int>({3,2,1,4,5}));
    head = a.list({1}); CHECK(s.reverseKGroup(head, 1) == head);
}
// endcase

// case:138
void test_138() {
    p138::Solution s;
    Arena a;
    auto original = a.randomList({7,13,11,10,1}, {-1,0,4,2,0});
    auto copy = s.copyRandomList(original); a.adoptRandom(copy);
    vector<Node*> oldNodes, newNodes;
    for (Node* p = original; p; p = p->next) oldNodes.push_back(p);
    unordered_set<Node*> seen;
    for (Node* p = copy; p; p = p->next) { CHECK(seen.insert(p).second); newNodes.push_back(p); }
    CHECK(oldNodes.size() == newNodes.size());
    vector<int> targets{-1,0,4,2,0};
    for (size_t i = 0; i < oldNodes.size(); ++i) {
        CHECK(find(oldNodes.begin(), oldNodes.end(), newNodes[i]) == oldNodes.end());
        CHECK(oldNodes[i]->val == newNodes[i]->val);
        CHECK(newNodes[i]->random == (targets[i] < 0 ? nullptr : newNodes[targets[i]]));
        CHECK(oldNodes[i]->random == (targets[i] < 0 ? nullptr : oldNodes[targets[i]]));
    }
    auto self = a.randomList({5}, {0});
    copy = s.copyRandomList(self); a.adoptRandom(copy);
    CHECK(copy != self && copy->random == copy && self->random == self);
    CHECK(s.copyRandomList(nullptr) == nullptr);
}
// endcase

// case:148
void test_148() {
    p148::Solution s;
    Arena a;
    auto head = a.list({4,2,1,3}); auto original = listNodes(head);
    auto answer = s.sortList(head); auto after = listNodes(answer);
    CHECK(listValues(answer) == vector<int>({1,2,3,4}));
    CHECK(unordered_set<ListNode*>(original.begin(), original.end()) == unordered_set<ListNode*>(after.begin(), after.end()));
    CHECK(listValues(s.sortList(a.list({2,1}))) == vector<int>({1,2}));
    CHECK(listValues(s.sortList(a.list({1,1,1}))) == vector<int>({1,1,1}));
    CHECK(s.sortList(nullptr) == nullptr);
}
// endcase

// case:23
void test_23() {
    p23::Solution s;
    Arena a;
    vector<ListNode*> lists{a.list({1,4,5}), a.list({1,3,4}), a.list({2,6})};
    CHECK(listValues(s.mergeKLists(lists)) == vector<int>({1,1,2,3,4,4,5,6}));
    lists = {}; CHECK(s.mergeKLists(lists) == nullptr);
    lists = {nullptr, a.list({0})}; CHECK(listValues(s.mergeKLists(lists)) == vector<int>({0}));
}
// endcase

// case:146
void test_146() {
    p146::LRUCache cache(2);
    cache.put(1,1); cache.put(2,2); CHECK(cache.get(1) == 1);
    cache.put(3,3); CHECK(cache.get(2) == -1);
    cache.put(4,4); CHECK(cache.get(1) == -1);
    CHECK(cache.get(3) == 3); CHECK(cache.get(4) == 4);
    p146::LRUCache single(1);
    single.put(1,1); single.put(1,10); CHECK(single.get(1) == 10);
    single.put(2,2); CHECK(single.get(1) == -1); CHECK(single.get(2) == 2);
    p146::LRUCache update(2);
    update.put(1,1); update.put(2,2); update.put(1,9); update.put(3,3);
    CHECK(update.get(2) == -1 && update.get(1) == 9);
}
// endcase

// case:94
void test_94() {
    p94::Solution s;
    Arena a;
    CHECK(s.inorderTraversal(a.tree({1,nullopt,2,3})) == vector<int>({1,3,2}));
    CHECK(s.inorderTraversal(nullptr).empty());
    CHECK(s.inorderTraversal(a.tree({2,1,3})) == vector<int>({1,2,3}));
}
// endcase

// case:104
void test_104() {
    p104::Solution s;
    Arena a;
    CHECK(s.maxDepth(a.tree({3,9,20,nullopt,nullopt,15,7})) == 3);
    CHECK(s.maxDepth(nullptr) == 0);
    CHECK(s.maxDepth(a.tree({1,nullopt,2,nullopt,3,nullopt,4})) == 4);
}
// endcase

// case:226
void test_226() {
    p226::Solution s;
    Arena a;
    auto root = a.tree({4,2,7,1,3,6,9});
    auto original = preorderValues(root);
    CHECK(s.invertTree(root) == root);
    CHECK(preorderValues(root) == vector<int>({4,7,9,6,2,3,1}));
    s.invertTree(root); CHECK(preorderValues(root) == original);
    CHECK(s.invertTree(nullptr) == nullptr);
}
// endcase

// case:101
void test_101() {
    p101::Solution s;
    Arena a;
    CHECK(s.isSymmetric(a.tree({1,2,2,3,4,4,3})));
    CHECK(!s.isSymmetric(a.tree({1,2,2,nullopt,3,nullopt,3})));
    CHECK(s.isSymmetric(nullptr));
}
// endcase

// case:543
void test_543() {
    p543::Solution s;
    Arena a;
    CHECK(s.diameterOfBinaryTree(a.tree({1,2,3,4,5})) == 3);
    CHECK(s.diameterOfBinaryTree(a.tree({1})) == 0);
    CHECK(s.diameterOfBinaryTree(a.tree({1,2,nullopt,3,4,5,nullopt,nullopt,6})) == 4);
}
// endcase

// case:102
void test_102() {
    p102::Solution s;
    Arena a;
    CHECK(s.levelOrder(a.tree({3,9,20,nullopt,nullopt,15,7})) == vector<vector<int>>({{3},{9,20},{15,7}}));
    CHECK(s.levelOrder(nullptr).empty());
    CHECK(s.levelOrder(a.tree({1,nullopt,2})) == vector<vector<int>>({{1},{2}}));
}
// endcase

// case:108
void test_108() {
    p108::Solution s;
    Arena a;
    vector<int> nums{-10,-3,0,5,9};
    auto root = s.sortedArrayToBST(nums); a.adoptTree(root);
    CHECK(inorderValues(root) == nums); CHECK(balancedHeight(root) == 3);
    nums = {1}; root = s.sortedArrayToBST(nums); a.adoptTree(root);
    CHECK(inorderValues(root) == nums); CHECK(balancedHeight(root) == 1);
    nums.clear(); CHECK(s.sortedArrayToBST(nums) == nullptr);
}
// endcase

// case:98
void test_98() {
    p98::Solution s;
    Arena a;
    CHECK(s.isValidBST(a.tree({2,1,3})));
    CHECK(!s.isValidBST(a.tree({5,1,6,nullopt,nullopt,3,7})));
    CHECK(!s.isValidBST(a.tree({2,2,3})));
    CHECK(s.isValidBST(a.tree({INT_MIN,nullopt,INT_MAX})));
}
// endcase

// case:230
void test_230() {
    p230::Solution s;
    Arena a;
    auto root = a.tree({3,1,4,nullopt,2});
    CHECK(s.kthSmallest(root, 1) == 1);
    CHECK(s.kthSmallest(root, 2) == 2);
    CHECK(s.kthSmallest(root, 4) == 4);
}
// endcase

// case:199
void test_199() {
    p199::Solution s;
    Arena a;
    CHECK(s.rightSideView(a.tree({1,2,3,nullopt,5})) == vector<int>({1,3,5}));
    CHECK(s.rightSideView(nullptr).empty());
    CHECK(s.rightSideView(a.tree({1,2,nullopt,3})) == vector<int>({1,2,3}));
}
// endcase

// case:114
void test_114() {
    p114::Solution s;
    Arena a;
    auto root = a.tree({1,2,5,3,4,nullopt,6});
    auto expected = preorderValues(root);
    unordered_set<TreeNode*> original;
    vector<TreeNode*> pending{root};
    while (!pending.empty()) {
        auto node = pending.back(); pending.pop_back(); original.insert(node);
        if (node->left) pending.push_back(node->left);
        if (node->right) pending.push_back(node->right);
    }
    s.flatten(root);
    vector<int> values;
    unordered_set<TreeNode*> visited;
    for (auto node = root; node; node = node->right) {
        CHECK(visited.insert(node).second); CHECK(node->left == nullptr); values.push_back(node->val);
    }
    CHECK(values == expected); CHECK(visited == original);
    s.flatten(nullptr);
    auto one = a.tree({1}); s.flatten(one); CHECK(!one->left && !one->right);
}
// endcase

// case:105
void test_105() {
    p105::Solution s;
    Arena a;
    vector<int> pre{3,9,20,15,7}, in{9,3,15,20,7};
    auto root = s.buildTree(pre, in); a.adoptTree(root);
    CHECK(preorderValues(root) == pre); CHECK(inorderValues(root) == in);
    pre = {1,2,3}; in = {3,2,1}; root = s.buildTree(pre, in); a.adoptTree(root);
    CHECK(preorderValues(root) == pre); CHECK(inorderValues(root) == in);
}
// endcase

// case:437
void test_437() {
    p437::Solution s;
    Arena a;
    CHECK(s.pathSum(a.tree({10,5,-3,3,2,nullopt,11,3,-2,nullopt,1}), 8) == 3);
    CHECK(s.pathSum(a.tree({0,0,0}), 0) == 5);
    CHECK(s.pathSum(a.tree({1,1,1}), 0) == 0);
    CHECK(s.pathSum(a.tree({1000000000,1000000000,nullopt,1000000000,nullopt,1000000000}), 0) == 0);
}
// endcase

// case:236
void test_236() {
    p236::Solution s;
    Arena a;
    auto root = a.tree({3,5,1,6,2,0,8,nullopt,nullopt,7,4});
    CHECK(s.lowestCommonAncestor(root, root->left, root->right) == root);
    CHECK(s.lowestCommonAncestor(root, root->left, root->left->right->right) == root->left);
    CHECK(s.lowestCommonAncestor(root, root->left->right->left, root->left->right->right) == root->left->right);
}
// endcase

// case:124
void test_124() {
    p124::Solution s;
    Arena a;
    CHECK(s.maxPathSum(a.tree({-10,9,20,nullopt,nullopt,15,7})) == 42);
    CHECK(s.maxPathSum(a.tree({-3})) == -3);
    CHECK(s.maxPathSum(a.tree({2,-1})) == 2);
}
// endcase

// case:200
void test_200() {
    p200::Solution s;
    vector<vector<char>> grid{{'1','1','0'},{'0','1','0'},{'0','0','1'}};
    CHECK(s.numIslands(grid) == 2);
    grid = {{'1','0'},{'0','1'}}; CHECK(s.numIslands(grid) == 2);
    grid = {{'0','0'}}; CHECK(s.numIslands(grid) == 0);
    grid = {{'1','1'},{'1','1'}}; CHECK(s.numIslands(grid) == 1);
}
// endcase

// case:994
void test_994() {
    p994::Solution s;
    vector<vector<int>> grid{{2,1,1},{1,1,0},{0,1,1}}; CHECK(s.orangesRotting(grid) == 4);
    grid = {{2,1,1},{0,1,1},{1,0,1}}; CHECK(s.orangesRotting(grid) == -1);
    grid = {{0,2}}; CHECK(s.orangesRotting(grid) == 0);
    grid = {{1}}; CHECK(s.orangesRotting(grid) == -1);
    grid = {{2,1,1,1,2}}; CHECK(s.orangesRotting(grid) == 2);
}
// endcase

// case:207
void test_207() {
    p207::Solution s;
    vector<vector<int>> edges{{1,0},{2,1}}; CHECK(s.canFinish(4, edges));
    edges.push_back({0,2}); CHECK(!s.canFinish(4, edges));
    edges.clear(); CHECK(s.canFinish(3, edges));
    edges = {{0,0}}; CHECK(!s.canFinish(1, edges));
}
// endcase

// case:208
void test_208() {
    p208::Trie trie;
    trie.insert("apple"); CHECK(trie.search("apple"));
    CHECK(!trie.search("app")); CHECK(trie.startsWith("app"));
    trie.insert("app"); CHECK(trie.search("app"));
    trie.insert("apple"); CHECK(!trie.startsWith("b")); CHECK(!trie.search("apples"));
    p208::Trie separate;
    CHECK(!separate.search("apple"));
    separate.insert("zoo"); CHECK(separate.startsWith("z")); CHECK(separate.search("zoo"));
}
// endcase

// case:46
void test_46() {
    p46::Solution s;
    vector<int> nums{1,2,3}; auto result = s.permute(nums);
    CHECK(result.size() == 6);
    CHECK(set<vector<int>>(result.begin(), result.end()).size() == 6);
    for (auto permutation : result) { sort(permutation.begin(), permutation.end()); CHECK(permutation == nums); }
    nums = {0}; CHECK(s.permute(nums) == vector<vector<int>>({{0}}));
}
// endcase

// case:78
void test_78() {
    p78::Solution s;
    vector<int> nums{1,2};
    CHECK(canonicalGroups(s.subsets(nums)) == canonicalGroups(vector<vector<int>>{{},{1},{2},{1,2}}));
    nums = {0}; CHECK(canonicalGroups(s.subsets(nums)) == canonicalGroups(vector<vector<int>>{{},{0}}));
    nums = {1,2,3}; auto result = s.subsets(nums);
    CHECK(result.size() == 8 && set<vector<int>>(result.begin(), result.end()).size() == 8);
}
// endcase

// case:17
void test_17() {
    p17::Solution s;
    CHECK(s.letterCombinations("23") == vector<string>({"ad","ae","af","bd","be","bf","cd","ce","cf"}));
    CHECK(s.letterCombinations("7") == vector<string>({"p","q","r","s"}));
    CHECK(s.letterCombinations("").empty());
    CHECK(s.letterCombinations("79").size() == 16);
}
// endcase

// case:39
void test_39() {
    p39::Solution s;
    vector<int> candidates{2,3,6,7};
    CHECK(canonicalGroups(s.combinationSum(candidates, 7)) == canonicalGroups(vector<vector<int>>{{2,2,3},{7}}));
    candidates = {2}; CHECK(s.combinationSum(candidates, 1).empty());
    candidates = {2,3,5}; auto answer = s.combinationSum(candidates, 8);
    CHECK(canonicalGroups(answer) == canonicalGroups(vector<vector<int>>{{2,2,2,2},{2,3,3},{3,5}}));
}
// endcase

// case:22
void test_22() {
    p22::Solution s;
    CHECK(s.generateParenthesis(1) == vector<string>({"()"}));
    auto answer = s.generateParenthesis(3);
    CHECK(answer.size() == 5 && set<string>(answer.begin(), answer.end()).size() == 5);
    for (const string& text : answer) {
        CHECK(text.size() == 6);
        int balance = 0;
        for (char c : text) { balance += c == '(' ? 1 : -1; CHECK(balance >= 0); }
        CHECK(balance == 0);
    }
}
// endcase

// case:79
void test_79() {
    p79::Solution s;
    vector<vector<char>> board{{'A','B','C','E'},{'S','F','C','S'},{'A','D','E','E'}};
    auto original = board;
    CHECK(s.exist(board, "ABCCED")); CHECK(board == original);
    CHECK(!s.exist(board, "ABCB")); CHECK(board == original);
    board = {{'A','B'}}; CHECK(!s.exist(board, "ABA"));
    board = {{'A'}}; CHECK(s.exist(board, "A"));
}
// endcase

// case:131
void test_131() {
    p131::Solution s;
    auto answer = s.partition("aab"); sort(answer.begin(), answer.end());
    CHECK(answer == vector<vector<string>>({{"a","a","b"},{"aa","b"}}));
    CHECK(s.partition("a") == vector<vector<string>>({{"a"}}));
    answer = s.partition("aaa"); CHECK(answer.size() == 4);
    for (const auto& parts : answer) {
        string joined;
        for (const auto& part : parts) { CHECK(!part.empty() && palindrome(part)); joined += part; }
        CHECK(joined == "aaa");
    }
}
// endcase

// case:51
void test_51() {
    p51::Solution s;
    auto answer = s.solveNQueens(4);
    CHECK(answer.size() == 2 && set<vector<string>>(answer.begin(), answer.end()).size() == 2);
    for (const auto& board : answer) {
        set<int> columns, down, up;
        CHECK(board.size() == 4);
        for (int r = 0; r < 4; ++r) {
            CHECK(board[r].size() == 4 && count(board[r].begin(), board[r].end(), 'Q') == 1);
            int c = (int)board[r].find('Q');
            CHECK(columns.insert(c).second && down.insert(r-c).second && up.insert(r+c).second);
        }
    }
    CHECK(s.solveNQueens(1) == vector<vector<string>>({{"Q"}}));
    CHECK(s.solveNQueens(2).empty()); CHECK(s.solveNQueens(3).empty());
}
// endcase

// case:35
void test_35() {
    p35::Solution s;
    vector<int> nums{1,3,5,6};
    CHECK(s.searchInsert(nums, 5) == 2); CHECK(s.searchInsert(nums, 2) == 1);
    CHECK(s.searchInsert(nums, 0) == 0); CHECK(s.searchInsert(nums, 7) == 4);
}
// endcase

// case:74
void test_74() {
    p74::Solution s;
    vector<vector<int>> matrix{{1,3,5},{7,9,11}};
    CHECK(s.searchMatrix(matrix, 7)); CHECK(!s.searchMatrix(matrix, 6));
    CHECK(!s.searchMatrix(matrix, 12));
    matrix = {{1}}; CHECK(s.searchMatrix(matrix, 1)); CHECK(!s.searchMatrix(matrix, 0));
}
// endcase

// case:34
void test_34() {
    p34::Solution s;
    vector<int> nums{5,7,7,8,8,10}; CHECK(s.searchRange(nums, 8) == vector<int>({3,4}));
    CHECK(s.searchRange(nums, 6) == vector<int>({-1,-1}));
    nums.clear(); CHECK(s.searchRange(nums, 0) == vector<int>({-1,-1}));
    nums = {INT_MAX,INT_MAX}; CHECK(s.searchRange(nums, INT_MAX) == vector<int>({0,1}));
}
// endcase

// case:33
void test_33() {
    p33::Solution s;
    vector<int> nums{4,5,6,7,0,1,2}; CHECK(s.search(nums, 0) == 4); CHECK(s.search(nums, 3) == -1);
    for (int n = 1; n <= 12; ++n) for (int pivot = 0; pivot < n; ++pivot) {
        nums.resize(n); iota(nums.begin(), nums.end(), -3);
        rotate(nums.begin(), nums.begin() + pivot, nums.end());
        for (int target = -4; target <= n - 2; ++target) {
            auto it = find(nums.begin(), nums.end(), target);
            int expected = it == nums.end() ? -1 : (int)(it - nums.begin());
            CHECK(s.search(nums, target) == expected);
        }
    }
}
// endcase

// case:153
void test_153() {
    p153::Solution s;
    vector<int> nums{3,4,5,1,2}; CHECK(s.findMin(nums) == 1);
    nums = {1}; CHECK(s.findMin(nums) == 1);
    for (int n = 1; n <= 15; ++n) for (int pivot = 0; pivot < n; ++pivot) {
        nums.resize(n); iota(nums.begin(), nums.end(), -10);
        rotate(nums.begin(), nums.begin() + pivot, nums.end());
        CHECK(s.findMin(nums) == -10);
    }
}
// endcase

// case:4
void test_4() {
    p4::Solution s;
    vector<int> a{1,3}, b{2}; CHECK(s.findMedianSortedArrays(a,b) == 2.0);
    a = {1,2}; b = {3,4}; CHECK(s.findMedianSortedArrays(a,b) == 2.5);
    a = {}; b = {INT_MAX,INT_MAX}; CHECK(s.findMedianSortedArrays(a,b) == (double)INT_MAX);
    mt19937 rng(4);
    for (int t = 0; t < 200; ++t) {
        a = randomVector(rng, t % 11, -20, 20); b = randomVector(rng, 1 + t % 7, -20, 20);
        sort(a.begin(), a.end()); sort(b.begin(), b.end());
        vector<int> merged = a; merged.insert(merged.end(), b.begin(), b.end()); sort(merged.begin(), merged.end());
        int n = (int)merged.size();
        double expected = ((double)merged[(n-1)/2] + merged[n/2]) / 2;
        CHECK(s.findMedianSortedArrays(a,b) == expected);
    }
}
// endcase

// case:20
void test_20() {
    p20::Solution s;
    CHECK(s.isValid("()[]{}")); CHECK(s.isValid("([{}])"));
    CHECK(!s.isValid("([)]")); CHECK(!s.isValid("]")); CHECK(!s.isValid("(("));
}
// endcase

// case:155
void test_155() {
    p155::MinStack s;
    s.push(-2); s.push(0); s.push(-3); CHECK(s.getMin() == -3);
    s.pop(); CHECK(s.top() == 0); CHECK(s.getMin() == -2);
    s.push(-2); s.pop(); CHECK(s.getMin() == -2);
    s.pop(); s.pop(); s.push(INT_MAX); s.push(INT_MIN); CHECK(s.getMin() == INT_MIN);
    s.pop(); CHECK(s.getMin() == INT_MAX);
}
// endcase

// case:394
void test_394() {
    p394::Solution s;
    CHECK(s.decodeString("3[a2[c]]") == "accaccacc");
    CHECK(s.decodeString("2[abc]3[cd]ef") == "abcabccdcdcdef");
    CHECK(s.decodeString("12[a]") == string(12, 'a'));
    CHECK(s.decodeString("abc") == "abc");
}
// endcase

// case:739
void test_739() {
    p739::Solution s;
    vector<int> temperatures{73,74,75,71,69,72,76,73};
    CHECK(s.dailyTemperatures(temperatures) == vector<int>({1,1,4,2,1,1,0,0}));
    temperatures = {70,70,70}; CHECK(s.dailyTemperatures(temperatures) == vector<int>({0,0,0}));
    temperatures = {80,70,60}; CHECK(s.dailyTemperatures(temperatures) == vector<int>({0,0,0}));
}
// endcase

// case:84
void test_84() {
    p84::Solution s;
    vector<int> heights{2,1,5,6,2,3}; CHECK(s.largestRectangleArea(heights) == 10);
    heights = {2,2}; CHECK(s.largestRectangleArea(heights) == 4);
    mt19937 rng(84);
    for (int t = 0; t < 200; ++t) {
        heights = randomVector(rng, t % 15, 0, 10);
        int best = 0;
        for (int l = 0; l < (int)heights.size(); ++l) {
            int lowest = INT_MAX;
            for (int r = l; r < (int)heights.size(); ++r) { lowest = min(lowest, heights[r]); best = max(best, lowest * (r-l+1)); }
        }
        CHECK(s.largestRectangleArea(heights) == best);
    }
}
// endcase

// case:215
void test_215() {
    p215::Solution s;
    vector<int> nums{3,2,1,5,6,4}; CHECK(s.findKthLargest(nums, 2) == 5);
    nums = {3,2,3,1,2,4,5,5,6}; CHECK(s.findKthLargest(nums, 4) == 4);
    CHECK(s.findKthLargest(nums, 1) == 6); CHECK(s.findKthLargest(nums, 9) == 1);
}
// endcase

// case:347
void test_347() {
    p347::Solution s;
    vector<int> nums{1,1,1,2,2,3}; auto result = s.topKFrequent(nums, 2); sort(result.begin(), result.end());
    CHECK(result == vector<int>({1,2}));
    nums = {1}; CHECK(s.topKFrequent(nums, 1) == vector<int>({1}));
    nums = {-1,-1,2,3}; CHECK(s.topKFrequent(nums, 1) == vector<int>({-1}));
}
// endcase

// case:295
void test_295() {
    p295::MedianFinder s;
    s.addNum(1); CHECK(s.findMedian() == 1.0);
    s.addNum(2); CHECK(s.findMedian() == 1.5);
    s.addNum(3); CHECK(s.findMedian() == 2.0);
    p295::MedianFinder extreme;
    extreme.addNum(INT_MAX); extreme.addNum(INT_MAX); CHECK(extreme.findMedian() == (double)INT_MAX);
    p295::MedianFinder random;
    mt19937 rng(295); vector<int> sorted;
    for (int i = 0; i < 200; ++i) {
        int x = (int)(rng() % 101) - 50;
        random.addNum(x); sorted.push_back(x); sort(sorted.begin(), sorted.end());
        int n = (int)sorted.size();
        CHECK(random.findMedian() == ((double)sorted[(n-1)/2] + sorted[n/2]) / 2.0);
    }
}
// endcase

// case:121
void test_121() {
    p121::Solution s;
    vector<int> prices{7,1,5,3,6,4}; CHECK(s.maxProfit(prices) == 5);
    prices = {7,6,4,3,1}; CHECK(s.maxProfit(prices) == 0);
    prices = {1}; CHECK(s.maxProfit(prices) == 0);
}
// endcase

// case:55
void test_55() {
    p55::Solution s;
    vector<int> nums{2,3,1,1,4}; CHECK(s.canJump(nums));
    nums = {3,2,1,0,4}; CHECK(!s.canJump(nums));
    nums = {0}; CHECK(s.canJump(nums));
    mt19937 rng(55);
    for (int t = 0; t < 150; ++t) {
        nums = randomVector(rng, 1 + t % 15, 0, 4);
        vector<bool> reachable(nums.size(), false); reachable[0] = true;
        for (int i = 0; i < (int)nums.size(); ++i) if (reachable[i])
            for (int j = i + 1; j < (int)nums.size() && j <= i + nums[i]; ++j) reachable[j] = true;
        CHECK(s.canJump(nums) == reachable.back());
    }
}
// endcase

// case:45
void test_45() {
    p45::Solution s;
    vector<int> nums{2,3,1,1,4}; CHECK(s.jump(nums) == 2);
    nums = {0}; CHECK(s.jump(nums) == 0);
    nums = {1,1,1}; CHECK(s.jump(nums) == 2);
    mt19937 rng(45);
    for (int t = 0; t < 150; ++t) {
        nums = randomVector(rng, 1 + t % 15, 0, 5);
        vector<int> steps(nums.size(), 1000); steps[0] = 0;
        for (int i = 0; i < (int)nums.size(); ++i)
            for (int j = i + 1; j < (int)nums.size() && j <= i + nums[i]; ++j) steps[j] = min(steps[j], steps[i] + 1);
        if (steps.back() < 1000) CHECK(s.jump(nums) == steps.back());
    }
}
// endcase

// case:763
void test_763() {
    p763::Solution s;
    CHECK(s.partitionLabels("ababcbacadefegdehijhklij") == vector<int>({9,7,8}));
    CHECK(s.partitionLabels("aaaa") == vector<int>({4}));
    CHECK(s.partitionLabels("abc") == vector<int>({1,1,1}));
}
// endcase

// case:70
void test_70() {
    p70::Solution s;
    CHECK(s.climbStairs(1) == 1); CHECK(s.climbStairs(2) == 2);
    CHECK(s.climbStairs(5) == 8); CHECK(s.climbStairs(45) == 1836311903);
}
// endcase

// case:118
void test_118() {
    p118::Solution s;
    CHECK(s.generate(1) == vector<vector<int>>({{1}}));
    CHECK(s.generate(5) == vector<vector<int>>({{1},{1,1},{1,2,1},{1,3,3,1},{1,4,6,4,1}}));
}
// endcase

// case:198
void test_198() {
    p198::Solution s;
    vector<int> nums{2,7,9,3,1}; CHECK(s.rob(nums) == 12);
    nums = {2,1,1,2}; CHECK(s.rob(nums) == 4);
    nums = {0}; CHECK(s.rob(nums) == 0);
    mt19937 rng(198);
    for (int t = 0; t < 80; ++t) {
        nums = randomVector(rng, 1 + t % 10, 0, 10);
        int best = 0, n = (int)nums.size();
        for (int mask = 0; mask < (1 << n); ++mask) {
            if (mask & (mask << 1)) continue;
            int sum = 0;
            for (int i = 0; i < n; ++i) if (mask & (1 << i)) sum += nums[i];
            best = max(best, sum);
        }
        CHECK(s.rob(nums) == best);
    }
}
// endcase

// case:279
void test_279() {
    p279::Solution s;
    CHECK(s.numSquares(12) == 3); CHECK(s.numSquares(13) == 2);
    CHECK(s.numSquares(1) == 1); CHECK(s.numSquares(16) == 1);
}
// endcase

// case:322
void test_322() {
    p322::Solution s;
    vector<int> coins{1,2,5}; CHECK(s.coinChange(coins, 11) == 3);
    coins = {2}; CHECK(s.coinChange(coins, 3) == -1); CHECK(s.coinChange(coins, 0) == 0);
    coins = {1,3,4}; CHECK(s.coinChange(coins, 6) == 2);
}
// endcase

// case:139
void test_139() {
    p139::Solution s;
    vector<string> words{"leet","code"}; CHECK(s.wordBreak("leetcode", words));
    words = {"apple","pen"}; CHECK(s.wordBreak("applepenapple", words));
    words = {"cats","dog","sand","and","cat"}; CHECK(!s.wordBreak("catsandog", words));
    words = {"a","aa"}; CHECK(!s.wordBreak("aaaaab", words));
}
// endcase

// case:300
void test_300() {
    p300::Solution s;
    vector<int> nums{10,9,2,5,3,7,101,18}; CHECK(s.lengthOfLIS(nums) == 4);
    nums = {2,2,2}; CHECK(s.lengthOfLIS(nums) == 1);
    mt19937 rng(300);
    for (int t = 0; t < 150; ++t) {
        nums = randomVector(rng, 1 + t % 15, -5, 5);
        vector<int> dp(nums.size(), 1);
        for (int i = 0; i < (int)nums.size(); ++i) for (int j = 0; j < i; ++j)
            if (nums[j] < nums[i]) dp[i] = max(dp[i], dp[j] + 1);
        CHECK(s.lengthOfLIS(nums) == *max_element(dp.begin(), dp.end()));
    }
}
// endcase

// case:152
void test_152() {
    p152::Solution s;
    vector<int> nums{-2,3,-4}; CHECK(s.maxProduct(nums) == 24);
    nums = {-2,0,-1}; CHECK(s.maxProduct(nums) == 0);
    nums = {-3}; CHECK(s.maxProduct(nums) == -3);
    mt19937 rng(152);
    for (int t = 0; t < 150; ++t) {
        nums = randomVector(rng, 1 + t % 8, -3, 3);
        int best = INT_MIN;
        for (int l = 0; l < (int)nums.size(); ++l) {
            int product = 1;
            for (int r = l; r < (int)nums.size(); ++r) { product *= nums[r]; best = max(best, product); }
        }
        CHECK(s.maxProduct(nums) == best);
    }
}
// endcase

// case:416
void test_416() {
    p416::Solution s;
    vector<int> nums{1,5,11,5}; CHECK(s.canPartition(nums));
    nums = {1,2,5}; CHECK(!s.canPartition(nums));
    nums = {1,2,3,5}; CHECK(!s.canPartition(nums));
    mt19937 rng(416);
    for (int t = 0; t < 100; ++t) {
        nums = randomVector(rng, 1 + t % 10, 1, 10);
        int total = accumulate(nums.begin(), nums.end(), 0), n = (int)nums.size();
        bool expected = false;
        for (int mask = 0; mask < (1 << n); ++mask) {
            int sum = 0;
            for (int i = 0; i < n; ++i) if (mask & (1 << i)) sum += nums[i];
            if (2 * sum == total) expected = true;
        }
        CHECK(s.canPartition(nums) == expected);
    }
}
// endcase

// case:32
void test_32() {
    p32::Solution s;
    CHECK(s.longestValidParentheses("()(())") == 6);
    CHECK(s.longestValidParentheses(")()())") == 4);
    CHECK(s.longestValidParentheses("") == 0);
    // Enumerate every parentheses string of length <= 9, compare all substrings.
    for (int n = 0; n <= 9; ++n) for (int mask = 0; mask < (1 << n); ++mask) {
        string text;
        for (int i = 0; i < n; ++i) text += (mask & (1 << i)) ? '(' : ')';
        int best = 0;
        for (int l = 0; l < n; ++l) {
            int balance = 0;
            for (int r = l; r < n; ++r) {
                balance += text[r] == '(' ? 1 : -1;
                if (balance < 0) break;
                if (balance == 0) best = max(best, r - l + 1);
            }
        }
        CHECK(s.longestValidParentheses(text) == best);
    }
}
// endcase

// case:62
void test_62() {
    p62::Solution s;
    CHECK(s.uniquePaths(3,7) == 28); CHECK(s.uniquePaths(3,3) == 6);
    CHECK(s.uniquePaths(1,8) == 1); CHECK(s.uniquePaths(8,1) == 1);
}
// endcase

// case:64
void test_64() {
    p64::Solution s;
    vector<vector<int>> grid{{1,3,1},{1,5,1},{4,2,1}}, original = grid;
    CHECK(s.minPathSum(grid) == 7); CHECK(grid == original);
    grid = {{1,2,3},{4,5,6}}; CHECK(s.minPathSum(grid) == 12);
    grid = {{0}}; CHECK(s.minPathSum(grid) == 0);
}
// endcase

// case:5
void test_5() {
    p5::Solution s;
    string answer = s.longestPalindrome("babad");
    CHECK(answer == "bab" || answer == "aba");
    CHECK(s.longestPalindrome("cbbd") == "bb");
    CHECK(s.longestPalindrome("a") == "a");
    mt19937 rng(5);
    for (int t = 0; t < 120; ++t) {
        string text;
        for (int i = 0; i < 1 + t % 12; ++i) text += char('a' + rng() % 3);
        size_t best = 0;
        for (size_t l = 0; l < text.size(); ++l) for (size_t len = 1; l + len <= text.size(); ++len)
            if (palindrome(text.substr(l, len))) best = max(best, len);
        answer = s.longestPalindrome(text);
        CHECK(answer.size() == best && palindrome(answer) && text.find(answer) != string::npos);
    }
}
// endcase

// case:1143
void test_1143() {
    p1143::Solution s;
    CHECK(s.longestCommonSubsequence("abcde", "ace") == 3);
    CHECK(s.longestCommonSubsequence("abc", "def") == 0);
    CHECK(s.longestCommonSubsequence("abc", "abc") == 3);
    CHECK(s.longestCommonSubsequence("aaaa", "aa") == 2);
}
// endcase

// case:72
void test_72() {
    p72::Solution s;
    CHECK(s.minDistance("horse", "ros") == 3);
    CHECK(s.minDistance("intention", "execution") == 5);
    CHECK(s.minDistance("", "abc") == 3);
    CHECK(s.minDistance("abc", "") == 3);
    CHECK(s.minDistance("same", "same") == 0);
}
// endcase

// case:136
void test_136() {
    p136::Solution s;
    vector<int> nums{4,1,2,1,2}; CHECK(s.singleNumber(nums) == 4);
    nums = {-1,-1,-2}; CHECK(s.singleNumber(nums) == -2);
    nums = {0,1,1}; CHECK(s.singleNumber(nums) == 0);
}
// endcase

// case:169
void test_169() {
    p169::Solution s;
    vector<int> nums{2,2,1,1,1,2,2}; CHECK(s.majorityElement(nums) == 2);
    nums = {3,2,3}; CHECK(s.majorityElement(nums) == 3);
    nums = {1}; CHECK(s.majorityElement(nums) == 1);
}
// endcase

// case:75
void test_75() {
    p75::Solution s;
    vector<int> nums{2,0,2,1,1,0}; s.sortColors(nums); CHECK(nums == vector<int>({0,0,1,1,2,2}));
    nums = {1,2,0}; s.sortColors(nums); CHECK(nums == vector<int>({0,1,2}));
    nums = {2,2}; s.sortColors(nums); CHECK(nums == vector<int>({2,2}));
    mt19937 rng(75);
    for (int t = 0; t < 100; ++t) {
        nums = randomVector(rng, 1 + t % 20, 0, 2); auto expected = nums;
        sort(expected.begin(), expected.end()); s.sortColors(nums); CHECK(nums == expected);
    }
}
// endcase

// case:31
void test_31() {
    p31::Solution s;
    vector<int> nums{1,3,2}; s.nextPermutation(nums); CHECK(nums == vector<int>({2,1,3}));
    nums = {3,2,1}; s.nextPermutation(nums); CHECK(nums == vector<int>({1,2,3}));
    nums = {1,1,5}; s.nextPermutation(nums); CHECK(nums == vector<int>({1,5,1}));
    mt19937 rng(31);
    for (int t = 0; t < 160; ++t) {
        nums = randomVector(rng, 1 + t % 9, 0, 4); auto expected = nums;
        next_permutation(expected.begin(), expected.end()); s.nextPermutation(nums); CHECK(nums == expected);
    }
}
// endcase

// case:287
void test_287() {
    p287::Solution s;
    vector<int> nums{1,3,4,2,2}, before = nums; CHECK(s.findDuplicate(nums) == 2); CHECK(nums == before);
    nums = {2,2,2,2,2}; CHECK(s.findDuplicate(nums) == 2);
    mt19937 rng(287);
    for (int n = 1; n <= 20; ++n) for (int duplicate = 1; duplicate <= n; ++duplicate) {
        nums.resize(n); iota(nums.begin(), nums.end(), 1); nums.push_back(duplicate);
        shuffle(nums.begin(), nums.end(), rng); before = nums;
        CHECK(s.findDuplicate(nums) == duplicate); CHECK(nums == before);
    }
}
// endcase
