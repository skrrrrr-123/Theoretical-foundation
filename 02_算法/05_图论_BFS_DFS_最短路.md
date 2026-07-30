# 05 图论、BFS、DFS 与最短路

图论题看起来复杂，但面试中最常见的其实是几类固定模型：

- 网格搜索。
- 连通分量。
- 最短步数。
- 拓扑排序。
- 最短路径。
- 二分图判断。

---

## 1. 图的表示

### 邻接表

适合稀疏图，最常用。

```cpp
int n;
vector<vector<int>> graph(n);

graph[u].push_back(v);
graph[v].push_back(u); // 无向图才需要反向边
```

图示：

```mermaid
flowchart LR
    A["0"] --- B["1"]
    A --- C["2"]
    B --- D["3"]
    C --- D
```

邻接表：

```text
0: 1, 2
1: 0, 3
2: 0, 3
3: 1, 2
```

### 邻接矩阵

适合点少、边多的图。

```cpp
vector<vector<int>> g(n, vector<int>(n, 0));
g[u][v] = 1;
```

空间复杂度 `O(n^2)`。

---

## 2. BFS 广度优先搜索

BFS 一层一层扩散，适合求“最短步数”。

```mermaid
flowchart TD
    A["起点"] --> B["距离 1"]
    A --> C["距离 1"]
    B --> D["距离 2"]
    B --> E["距离 2"]
    C --> F["距离 2"]
```

模板：

```cpp
vector<int> bfs(int start, vector<vector<int>>& graph) {
    int n = graph.size();
    vector<int> dist(n, -1);
    queue<int> q;

    dist[start] = 0;
    q.push(start);

    while (!q.empty()) {
        int u = q.front();
        q.pop();

        for (int v : graph[u]) {
            if (dist[v] == -1) {
                dist[v] = dist[u] + 1;
                q.push(v);
            }
        }
    }

    return dist;
}
```

---

## 3. 网格 BFS：最短路径

常见方向数组：

```cpp
int dirs[4][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}};
```

例题：网格中从左上角到右下角，`0` 表示可走，`1` 表示障碍。

```cpp
int shortestPathBinaryMatrix(vector<vector<int>>& grid) {
    int n = grid.size();
    if (grid[0][0] == 1 || grid[n - 1][n - 1] == 1) return -1;

    vector<vector<int>> dist(n, vector<int>(n, -1));
    queue<pair<int, int>> q;
    int dirs[8][2] = {
        {1,0}, {-1,0}, {0,1}, {0,-1},
        {1,1}, {1,-1}, {-1,1}, {-1,-1}
    };

    dist[0][0] = 1;
    q.push({0, 0});

    while (!q.empty()) {
        auto [x, y] = q.front();
        q.pop();

        if (x == n - 1 && y == n - 1) return dist[x][y];

        for (auto& d : dirs) {
            int nx = x + d[0];
            int ny = y + d[1];

            if (nx < 0 || nx >= n || ny < 0 || ny >= n) continue;
            if (grid[nx][ny] == 1 || dist[nx][ny] != -1) continue;

            dist[nx][ny] = dist[x][y] + 1;
            q.push({nx, ny});
        }
    }

    return -1;
}
```

---

## 4. DFS 深度优先搜索

DFS 一条路走到底，再回头。

适合：

- 判断连通性。
- 遍历所有节点。
- 网格岛屿问题。
- 回溯搜索。

模板：

```cpp
void dfs(int u, vector<vector<int>>& graph, vector<int>& visited) {
    visited[u] = 1;

    for (int v : graph[u]) {
        if (!visited[v]) {
            dfs(v, graph, visited);
        }
    }
}
```

---

## 5. 岛屿数量

题目：二维网格中，`1` 是陆地，`0` 是水，统计岛屿数量。

思路：

遍历每个格子，遇到陆地就 DFS，把相连陆地全部标记掉。

```cpp
int numIslands(vector<vector<char>>& grid) {
    int m = grid.size();
    int n = grid[0].size();
    int ans = 0;

    function<void(int, int)> dfs = [&](int x, int y) {
        if (x < 0 || x >= m || y < 0 || y >= n) return;
        if (grid[x][y] != '1') return;

        grid[x][y] = '2';

        dfs(x + 1, y);
        dfs(x - 1, y);
        dfs(x, y + 1);
        dfs(x, y - 1);
    };

    for (int i = 0; i < m; ++i) {
        for (int j = 0; j < n; ++j) {
            if (grid[i][j] == '1') {
                ++ans;
                dfs(i, j);
            }
        }
    }

    return ans;
}
```

---

## 6. 拓扑排序

拓扑排序用于有向无环图 DAG。

典型场景：

- 课程表。
- 任务依赖。
- 编译依赖。

如果有环，则不存在拓扑序。

```mermaid
flowchart LR
    A["先修 A"] --> B["课程 B"]
    A --> C["课程 C"]
    B --> D["课程 D"]
    C --> D
```

### Kahn 算法

核心：

1. 统计每个点入度。
2. 入度为 0 的点入队。
3. 每弹出一个点，就删除它的出边。
4. 如果最后处理节点数等于总数，说明无环。

```cpp
bool canFinish(int numCourses, vector<vector<int>>& prerequisites) {
    vector<vector<int>> graph(numCourses);
    vector<int> indegree(numCourses, 0);

    for (auto& p : prerequisites) {
        int course = p[0];
        int pre = p[1];
        graph[pre].push_back(course);
        indegree[course]++;
    }

    queue<int> q;
    for (int i = 0; i < numCourses; ++i) {
        if (indegree[i] == 0) q.push(i);
    }

    int count = 0;

    while (!q.empty()) {
        int u = q.front();
        q.pop();
        ++count;

        for (int v : graph[u]) {
            indegree[v]--;
            if (indegree[v] == 0) {
                q.push(v);
            }
        }
    }

    return count == numCourses;
}
```

---

## 7. Dijkstra 最短路

Dijkstra 用于“非负权边”的最短路径。

适合：

- 地图路径。
- 网络延迟。
- 带权图最短距离。

核心思想：

每次取当前距离最小的点，把它作为中转点去更新邻居。

```mermaid
flowchart LR
    A["起点 0"] -- "4" --> B["1"]
    A -- "1" --> C["2"]
    C -- "2" --> B
    B -- "1" --> D["3"]
    C -- "5" --> D
```

从 0 到 3：

```text
0 -> 2 -> 1 -> 3
距离 = 1 + 2 + 1 = 4
```

代码模板：

```cpp
vector<int> dijkstra(int n, vector<vector<pair<int, int>>>& graph, int start) {
    const int INF = 1e9;
    vector<int> dist(n, INF);

    using P = pair<int, int>; // {距离, 节点}
    priority_queue<P, vector<P>, greater<P>> pq;

    dist[start] = 0;
    pq.push({0, start});

    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();

        if (d != dist[u]) continue;

        for (auto [v, w] : graph[u]) {
            if (dist[v] > dist[u] + w) {
                dist[v] = dist[u] + w;
                pq.push({dist[v], v});
            }
        }
    }

    return dist;
}
```

复杂度：`O((V + E) log V)`。

---

## 8. 二分图判断

二分图：可以把所有点分成两个集合，使每条边都连接不同集合的点。

可以用染色法：

```text
未染色: 0
颜色 A: 1
颜色 B: -1
```

```cpp
bool isBipartite(vector<vector<int>>& graph) {
    int n = graph.size();
    vector<int> color(n, 0);

    for (int i = 0; i < n; ++i) {
        if (color[i] != 0) continue;

        queue<int> q;
        q.push(i);
        color[i] = 1;

        while (!q.empty()) {
            int u = q.front();
            q.pop();

            for (int v : graph[u]) {
                if (color[v] == 0) {
                    color[v] = -color[u];
                    q.push(v);
                } else if (color[v] == color[u]) {
                    return false;
                }
            }
        }
    }

    return true;
}
```

---

## 9. 最小生成树 Kruskal

最小生成树：连接所有点，并且总边权最小。

Kruskal 思路：

1. 按边权从小到大排序。
2. 每次选择不会形成环的边。
3. 用并查集判断两个点是否已经连通。

下面代码里的 `DSU` 是并查集模板，见 [04_树_堆_并查集.md](04_树_堆_并查集.md)。

```cpp
struct Edge {
    int u;
    int v;
    int w;
};

int minimumCost(int n, vector<Edge>& edges) {
    sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) {
        return a.w < b.w;
    });

    DSU dsu(n);
    int cost = 0;
    int used = 0;

    for (auto& e : edges) {
        if (dsu.unite(e.u, e.v)) {
            cost += e.w;
            used++;
        }
    }

    return used == n - 1 ? cost : -1;
}
```

---

## 10. 小结

图论题先判断类型：

- 无权最短路：BFS。
- 遍历连通块：DFS 或 BFS。
- 有依赖关系：拓扑排序。
- 非负权最短路：Dijkstra。
- 连通性合并：并查集。
- 最小连接代价：最小生成树。

网格题本质上也是图。每个格子是一个点，上下左右是边。
