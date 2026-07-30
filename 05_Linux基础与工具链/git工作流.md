# Git 工作流：从心智模型到团队协作

> **本文定位**：本仓库《[嵌入式Linux开发指南](./嵌入式Linux开发指南.md)》第 4.4 节已经讲过 Git 的安装、`config`、`init/add/commit/push/pull` 和分支的最基础命令，本文**不再重复这些内容**。本文解决的是下一层问题：**为什么这些命令是这样设计的**（对象模型 + 三棵树），以及**工程实践中每天真正用到的工作流**——分支协作、rebase、冲突解决、误操作恢复、bisect 调试、固件版本发布。读完后你应该做到：不靠死记硬背，任何 Git 命令都能推断出它对"三棵树"分别做了什么。
>
> 读者假设：你已经会 `add/commit/push`，写过 [makefile](./makefile.md)、用过 [CMake](./CMake与单元测试.md)，在 Windows + WSL2 环境下开发，未来代码要部署到 aarch64 板子。文中所有命令均在 WSL2 Ubuntu 中验证即可，与板子无关（Git 只在开发机上用）。

---

## 目录

1. [心智模型：对象、引用与三棵树（本文根基）](#第一章心智模型对象引用与三棵树)
2. [分支实战：feature 分支工作流](#第二章分支实战feature-分支工作流)
3. [rebase：重放提交的艺术](#第三章rebase重放提交的艺术)
4. [日常高频技能：log / diff / stash / cherry-pick / amend](#第四章日常高频技能)
5. [救命技能：reflog 与历史修复](#第五章救命技能reflog-与历史修复)
6. [团队协作：PR、SSH、提交规范与 .gitignore](#第六章团队协作)
7. [调试利器：bisect 与 blame](#第七章调试利器bisect-与-blame)
8. [tag 与版本发布：给固件打版本号](#第八章tag-与版本发布)
9. [给本仓库的落地建议](#第九章给本仓库的落地建议)
10. [自测题（附参考答案）](#自测题)

---

## 第一章：心智模型——对象、引用与三棵树

> 这一章是全文的根基。后面所有"高级"命令（reset、rebase、cherry-pick、reflog）在这套模型下都是显然的。

### 1.1 Git 不存"差异"，存"快照"

很多人以为 Git 像补丁一样存每次提交的 diff——**错**。Git 的仓库（`.git/objects/`）是一个**内容寻址的键值数据库**：key 是内容的 SHA-1 哈希，value 是对象本身。对象只有 4 种：

| 对象类型 | 存什么 | 类比 |
|---------|--------|------|
| **blob** | 一个文件的**内容**（不含文件名！） | inode 的数据块 |
| **tree** | 一层目录：文件名 → blob/tree 的哈希映射 | 目录项（dentry） |
| **commit** | 指向一棵 tree + 父提交哈希 + 作者/时间/message | 快照的"元数据头" |
| **tag** | 指向某个 commit 的带签名说明的对象（附注 tag） | 带标签的书签 |

你对 Linux 文件系统很熟，直接用这个类比：**blob 是数据块，tree 是目录，commit 是"整个文件系统在某一刻的只读快照 + 指向上一个快照的指针"**。

亲手验证一次（在任意仓库里）：

```bash
# 看最新提交是什么对象
git cat-file -t HEAD          # 输出: commit
git cat-file -p HEAD          # 打印 commit 内容，能看到 tree 和 parent 两行
# 输出示例：
# tree 8f2a1c...              ← 本次快照的根目录
# parent a1b2c3...            ← 父提交（第一个提交没有这行）
# author Li <ggggyuanli@gmail.com> 1753500000 +0800
# ...

# 顺着 tree 往下看，就是在"ls 一个快照"
git cat-file -p HEAD^{tree}   # 列出根目录：每行是 <权限> <类型> <哈希> <文件名>

# blob 的哈希只由内容决定，与文件名、时间无关：
echo "hello" | git hash-object --stdin    # 任何机器上都输出同一个哈希
# ce013625030ba8dba906f756967f9e9ca394464a
```

**由此推出的三个重要结论**（面试高频）：

1. **相同内容的文件在仓库里只存一份**（同一个 blob），所以"每次提交都是全量快照"并不浪费空间。
2. **commit 的哈希覆盖了全部历史**：哈希由 tree + parent + 元数据算出，parent 又包含它的 parent……改动任何一个历史提交，它之后所有提交的哈希都会变。这就是为什么"改历史"（rebase/amend）会产生**全新的提交**，也是为什么公共分支不能随便改历史。
3. commit 之间靠 parent 指针连成**有向无环图（DAG）**，分支合并就是让一个 commit 有两个 parent。

### 1.2 引用：分支只是一个 41 字节的文件

分支听起来很重，实际上：

```bash
cat .git/refs/heads/main
# 输出：a1b2c3d4...（40 个字符的哈希 + 换行）——分支就是这个！
```

- **分支 = 一个存着 commit 哈希的文件**（指针）。`git commit` 时，当前分支指针自动前移到新提交。
- **HEAD = 指向"当前分支"的指针**（`cat .git/HEAD` 输出 `ref: refs/heads/main`）。它是"指针的指针"。
- **detached HEAD（游离 HEAD）**：当你 `git checkout <某个哈希或tag>` 时，HEAD 直接指向 commit 而不是分支。此时提交不会有任何分支记录它——切走后这些提交会"丢失"（其实 reflog 还能找回，见第五章）。**面试高频**：什么是 detached HEAD、什么时候出现、里面的提交怎么救回来（`git switch -c 新分支` 或事后 reflog）。

所以：**创建分支（`git branch dev`）就是新建一个 41 字节的文件，瞬间完成，零拷贝**。这就是 Git 鼓励"随手开分支"的底层原因——它便宜到可以忽略。

```bash
# 亲眼确认"分支只是指针"
git branch tmp                 # 创建分支
diff <(git rev-parse tmp) <(git rev-parse HEAD)   # 无输出：两个指针指向同一提交
git branch -d tmp              # 删除分支 = 删除那个文件，提交对象还在
```

### 1.3 三棵树：工作区、暂存区、HEAD

Git 的日常操作都在三个"树"之间搬运内容：

```
┌──────────────┐   git add    ┌──────────────┐  git commit  ┌──────────────┐
│   工作区      │ ───────────> │  暂存区(index)│ ───────────> │  HEAD 快照    │
│ 你正在编辑的  │              │ 下次提交的    │              │ 当前分支最新   │
│ 真实文件      │ <─────────── │ "草稿"快照    │ <─────────── │ commit 的 tree│
└──────────────┘ git restore  └──────────────┘ git restore  └──────────────┘
                                               --staged
```

| 树 | 物理位置 | 是什么 |
|----|---------|--------|
| 工作区（working tree） | 你的项目目录 | 真实文件，编辑器直接改的东西 |
| 暂存区（index / staging area） | `.git/index`（二进制文件） | **下一次提交的预演快照**，`add` 就是把工作区内容做成 blob 塞进去 |
| HEAD | 当前分支指向的 commit 的 tree | 上一次提交定格的快照 |

`git status` 的两段输出对应两组差异：**"Changes to be committed" = 暂存区 vs HEAD**；**"Changes not staged" = 工作区 vs 暂存区**。理解了这个，`status` 的每一行你都能精确解释。

### 1.4 用三棵树解释 reset（面试高频）

`git reset [模式] <目标提交>` 做的事**永远是同一件**：把**当前分支指针**（连同 HEAD）移到目标提交，然后按模式决定"另外两棵树跟不跟着动"：

| 命令 | ① 移动分支指针 | ② 重置暂存区 | ③ 重置工作区 | 一句话效果 |
|------|:---:|:---:|:---:|-----------|
| `git reset --soft HEAD~1` | ✅ | ❌ | ❌ | 撤销 commit，改动全部**留在暂存区**（马上可以重新 commit） |
| `git reset --mixed HEAD~1`（默认） | ✅ | ✅ | ❌ | 撤销 commit + add，改动**留在工作区**（要重新 add） |
| `git reset --hard HEAD~1` | ✅ | ✅ | ✅ | 提交、暂存、工作区改动**全部消失**（危险！但 reflog 可救，见第五章） |

三条经典应用：

```bash
# 场景1：刚 commit 完发现 message 写错/还想再改点东西 → 拆开重来
git reset --soft HEAD~1        # 提交撤销，所有内容原封不动躺在暂存区

# 场景2：把最近 3 个乱七八糟的提交合并成 1 个（rebase -i 之外的土办法）
git reset --soft HEAD~3 && git commit -m "feat: 完整实现串口配置模块"

# 场景3：本地实验代码彻底不要了，回到干净状态
git reset --hard HEAD          # 目标是 HEAD 本身：指针不动，只是把两棵树刷成 HEAD 的样子
```

> **记忆法**：soft/mixed/hard 是"破坏力递增"——soft 只动指针，mixed 多动暂存区，hard 三棵树全动。不用背，想一下"reset 从 HEAD 往外一层层覆盖"即可。

### 1.5 用三棵树解释 checkout / restore / switch

老命令 `git checkout` 身兼两职，Git 2.23 起拆成两个语义清晰的新命令：

| 老命令 | 新命令 | 对三棵树做什么 |
|--------|--------|----------------|
| `git checkout dev`（切分支） | `git switch dev` | 移动 **HEAD 本身**指向 dev（分支指针都不动），再把暂存区+工作区更新为 dev 的快照，**未提交的本地修改会尽量保留**（冲突则拒绝切换） |
| `git checkout -- file.c`（丢弃修改） | `git restore file.c` | 用**暂存区**的版本覆盖**工作区**的 file.c（不碰 HEAD） |
| `git checkout HEAD -- file.c` | `git restore --staged --worktree file.c` | 用 **HEAD** 版本同时覆盖暂存区和工作区 |
| `git reset HEAD file.c`（撤销 add） | `git restore --staged file.c` | 用 HEAD 版本覆盖**暂存区**（工作区不动）——即"取消暂存" |

**reset 与 checkout 切分支的本质区别**（面试高频）：`reset` 移动的是**当前分支指针**（HEAD 跟着分支走），`checkout/switch` 移动的是 **HEAD 自己**（换一个分支挂靠，分支指针都不动）。一句话：**reset 改写"这个分支的历史"，checkout 只是"换个地方站着看"**。

```bash
# restore 还能从任意提交取历史版本的单个文件（常用！）
git restore --source=HEAD~3 src/uart.c   # 把 3 个提交前的 uart.c 拿回工作区
git restore --source=v1.2.0 config.h     # 从 tag v1.2.0 取一个文件
```

### 常见坑与排错表（第一章）

| 症状 | 原因 | 解法 |
|------|------|------|
| `checkout <哈希>` 后提示 "detached HEAD"，提交后切走，提交找不到了 | HEAD 游离时提交不属于任何分支 | 立刻 `git switch -c 救回分支`；已经切走则 `git reflog` 找哈希再建分支 |
| `reset --hard` 后发现丢了没提交的代码 | `--hard` 覆盖了工作区，**未提交内容不在对象库里** | 提交过的用 reflog 找回；从未 `add` 过的内容 Git 无能为力（编辑器本地历史/IDE local history 是最后希望） |
| `git status` 同一个文件同时出现在两段里 | 该文件 add 之后又改了——暂存区存的是 add 那一刻的快照 | 正常现象；再 `add` 一次覆盖暂存版本，或 `git diff` 看工作区新改动 |
| 改了文件但 `git diff` 没输出 | 改动已经 `add` 进暂存区，`git diff` 默认比较"工作区 vs 暂存区" | 用 `git diff --cached` 看暂存区 vs HEAD（见第四章） |
| Windows/WSL2 下 status 显示所有文件都被修改 | 换行符（CRLF/LF）或文件权限位差异 | WSL2 内 `git config --global core.autocrlf input`；跨 `/mnt/c` 访问的仓库再加 `git config core.filemode false` |

---

## 第二章：分支实战——feature 分支工作流

### 2.1 为什么要 feature 分支

原则只有一条：**main（或 master）分支永远保持"可发布"状态**，任何开发——哪怕改一行——都在独立分支上做，验证通过后再合入。对嵌入式项目尤其重要：main 上任何一个提交都应该能编译出一个可烧录、能跑的固件。

### 2.2 完整走一遍：创建 → 开发 → 合并 → 删除

以"给温度监控项目加 MQTT 上报"为例（对应本仓库 `10_应用项目实战/01_temperature_monitor`，MQTT 背景见 [04_通信协议/RS485_ModbusRTU_MQTT.md](../04_通信协议/RS485_ModbusRTU_MQTT.md)）：

```bash
# ── 第 1 步：从最新的 main 拉出 feature 分支 ──
git switch main
git pull                                  # 确保基于最新代码开分支
git switch -c feature/mqtt-report         # -c = create，等价于老写法 checkout -b

# ── 第 2 步：开发，小步提交 ──
vim src/mqtt_client.c
git add src/mqtt_client.c include/mqtt_client.h
git commit -m "feat(mqtt): 添加 MQTT 客户端连接与重连逻辑"

vim src/main.c
git add -p                                # -p 交互式挑选改动块（hunk）暂存，
                                          # 一次改动拆成多个语义清晰的提交，强烈推荐
git commit -m "feat(mqtt): 主循环接入温度上报，周期 5s"

# ── 第 3 步：合并前，先把 main 的新进展同步过来（防止合并时才发现大冲突）──
git fetch origin                          # 只下载远程对象和引用，不动本地任何分支（与 pull 的区别！）
git rebase origin/main                    # 团队约定用 rebase 的话（见第三章）；保守做法用 merge

# ── 第 4 步：验证通过后合入 main ──
git switch main
git pull                                  # 再次确保 main 最新
git merge --no-ff feature/mqtt-report -m "merge: 合入 MQTT 上报功能"

# ── 第 5 步：删除已合并的分支（指针而已，随手删，历史都在）──
git branch -d feature/mqtt-report         # -d 只删"已合并"的分支，安全
git push origin --delete feature/mqtt-report   # 远程分支也删掉（如果推过）
```

> `git branch -d` 会拒绝删除未合并的分支（防丢提交），确认不要了才用 `-D` 强删。强删后 24 小时内也能靠 reflog 找回（第五章）。

### 2.3 merge 的三种结果（面试高频）

**结果一：Fast-forward（快进）**——main 自分叉后**没有任何新提交**，合并只需把 main 指针直接前移到 feature 的最新提交。**不产生新 commit，历史是一条直线**。

```
合并前:  main → A → B          合并后:  A → B → C → D
                     \                            ↑
              feature → C → D            main、feature 都指向 D
```

**结果二：--no-ff / 三方合并**——main 分叉后也有新提交（或强制 `--no-ff`），Git 找到两分支的**共同祖先**，做三方比较，生成一个**有两个 parent 的 merge commit**。

```
合并前:  A → B → E (main)      合并后:  A → B → E ──── M (main)
              \                               \       /
               C → D (feature)                 C → D
```

**结果三：冲突**——三方合并时，**同一文件的同一区域**在两边都改了，Git 无法决定用哪边，停下来等人裁决。

**ff 还是 no-ff 怎么选**：`--no-ff` 强制生成 merge commit，保留"这几个提交属于同一个功能"的分组信息，且整组功能可用 `git revert -m 1 <merge提交>` 一键回滚——**团队合入功能分支建议 --no-ff**；个人小仓库、单人线性开发用默认 ff 让历史更干净。

### 2.4 冲突解决完整操作

制造并解决一次冲突（可照抄演练）：

```bash
# 假设 main 和 feature/tune 都改了 config.h 里同一行的采样周期
git switch main
git merge feature/tune
# Auto-merging config.h
# CONFLICT (content): Merge conflict in config.h
# Automatic merge failed; fix conflicts and then commit the result.

git status              # "Unmerged paths" 列出所有冲突文件——这是你的待办清单
```

打开 `config.h`，看到**冲突标记**：

```c
#define SAMPLE_HZ
<<<<<<< HEAD
#define SAMPLE_PERIOD_MS 1000    /* ← 当前分支（main，即执行 merge 时你所在的分支）的版本 */
=======
#define SAMPLE_PERIOD_MS 500     /* ← 被合入分支（feature/tune）的版本 */
>>>>>>> feature/tune
```

**读法**：`<<<<<<< HEAD` 到 `=======` 是**你这边**（ours）的内容，`=======` 到 `>>>>>>>` 是**对方**（theirs）的内容。解决 = 把这一段编辑成最终想要的样子（可以取一边、可以融合、可以重写），**删掉三行标记**，然后：

```bash
# 逐个文件解决后：
git add config.h            # add 即宣告"此文件冲突已解决"
git status                  # 确认没有 Unmerged paths 了
git commit                  # 完成合并（message 已自动生成，直接保存退出）

# 中途想放弃这次合并、回到 merge 之前：
git merge --abort

# 整个文件直接取某一边（大文件冲突时省事）：
git checkout --ours   Makefile   # 取当前分支版本
git checkout --theirs Makefile   # 取对方分支版本
git add Makefile
```

**强烈推荐开启 diff3 风格**，冲突块里多显示一段共同祖先的原始内容，很多"两边到底谁改了什么"一眼就清楚：

```bash
git config --global merge.conflictstyle diff3
# 冲突块变成三段：ours / ||||||| 共同祖先原文 / theirs
```

> 解决冲突的黄金习惯：解决完**先编译 + 跑测试再 commit**。冲突解错（尤其是函数签名两边都改过）编译器会替你把关，别裸提交。

### 常见坑与排错表（第二章）

| 症状 | 原因 | 解法 |
|------|------|------|
| 切分支时报 "Your local changes would be overwritten" | 未提交的修改与目标分支冲突 | `git stash` 存起来切过去，或先提交；详见第四章 stash |
| merge 后想撤销整个合并 | merge commit 也是提交 | 未推送：`git reset --hard ORIG_MERGE_HEAD` 不存在，用 `git reset --hard HEAD~1`；已推送：`git revert -m 1 <merge哈希>` |
| 冲突文件里只顾删标记，忘了逻辑融合 | 只做了文本操作 | 每个冲突块要理解两边**意图**；开 diff3 看祖先版本辅助判断 |
| `git pull` 之后出现意料外的 merge commit | pull = fetch + merge，本地有提交时就会合并 | 用 `git pull --rebase`，或 `git config --global pull.rebase true`（个人分支推荐） |
| 忘记自己在哪个分支上提交了半天 | 没看提示符 | shell 提示符显示分支（WSL2 Ubuntu 的 bash 可在 `~/.bashrc` 用 `__git_ps1`）；提交错了用 cherry-pick 搬运（第四章） |
| 分支删除后 push 报错 "remote ref does not exist" | 本地记录的远程分支已过期 | `git fetch --prune`（或配 `git config --global fetch.prune true` 自动清理） |

---

## 第三章：rebase——重放提交的艺术

### 3.1 原理：不是"移动"，是"重放"

`git rebase main` 在 feature 分支上执行时，做三件事：

1. 找出 feature 相对 main 的独有提交（C、D）；
2. 把 HEAD 移到 main 的最新提交；
3. 把 C、D 的**改动内容**（diff）按顺序**逐个重新提交**一遍。

```
rebase 前:  A → B → E (main)         rebase 后:  A → B → E (main)
                 \                                        \
                  C → D (feature)                          C' → D' (feature)
```

关键点：**C' 和 D' 是全新的提交对象**——内容可能一样，但 parent 变了，由 1.1 节的结论②，哈希必然全变。原来的 C、D 没有被"修改"，只是没有分支再指着它们（reflog 里还在）。

rebase 后的历史是一条直线，merge 时必然 fast-forward——这就是"线性历史"党的玩法。

```bash
# 标准用法：合并前把 feature 垫到最新 main 之上
git switch feature/mqtt-report
git fetch origin
git rebase origin/main
# 若重放某个提交时冲突：
#   解决冲突 → git add <文件> → git rebase --continue
#   跳过这个提交       → git rebase --skip
#   彻底放弃，回到 rebase 前 → git rebase --abort   （随时可用，无副作用）
```

### 3.2 rebase vs merge 的选择原则（面试高频）

| 维度 | merge | rebase |
|------|-------|--------|
| 历史形状 | 保留真实分叉，有 merge commit | 线性，像"从未分叉过" |
| 提交哈希 | 原有提交不变 | 被重放的提交**全部换新哈希** |
| 冲突处理 | 一次性集中解决 | 每个重放的提交可能各冲突一次 |
| 可追溯性 | 真实反映开发过程 | 历史更整洁但"被美化过" |

**黄金法则（必背，面试必问）：永远不要 rebase 公共分支——只 rebase "还没有别人基于它开发"的提交。**

为什么：你把已推送的提交 C、D rebase 成 C'、D' 后强推，同事本地还基于旧 C、D 工作；他们 pull 时 Git 认为 C、D 和 C'、D' 是四个不相干的提交，会做出一团乱麻的合并，且每个人都要手动收拾。**改哈希 = 换历史，公共历史一旦被换，所有下游都要跟着返工。**

实用决策口诀：

- 自己的 feature 分支（没人基于它开发）→ **随便 rebase**，推荐推送前先 rebase 到最新 main 并整理提交；
- main / develop / 任何多人共享的分支 → **只 merge，永不 rebase**；
- 已经推送的 feature 分支，且开了 PR 有人在看 → rebase 后要 `git push --force-with-lease`（比 `--force` 安全：远程若有你不知道的新提交会拒绝覆盖）。

### 3.3 interactive rebase：提交历史大扫除

开发时提交往往是"流水账"：`修bug`、`又修一点`、`typo`……合入 main 前用 `rebase -i` 整理成有意义的提交序列。

```bash
# 整理最近 4 个提交（HEAD~4 是"不动的地基"，其后 4 个会被列出）
git rebase -i HEAD~4
```

编辑器打开一个"剧本"，**从上到下 = 从旧到新**（与 log 相反，注意！）：

```text
pick a1b2c3d feat(uart): 添加 termios 串口配置
pick e4f5a6b 修bug
pick 9c8d7e6 又修一点
pick 0f1e2d3 feat(uart): 支持奇偶校验参数

# 常用指令（改每行行首的词）：
# pick   = 保留该提交
# reword = 保留，但停下来让你改 commit message
# squash = 并入上一行的提交，两条 message 合并编辑
# fixup  = 并入上一行的提交，丢弃本条 message（比 squash 更常用）
# drop   = 删除该提交（也可直接删掉这一行）
# edit   = 停在该提交上，让你修改内容后 --continue（拆分提交用它）
```

把它改成：

```text
pick   a1b2c3d feat(uart): 添加 termios 串口配置
fixup  e4f5a6b 修bug
fixup  9c8d7e6 又修一点
reword 0f1e2d3 feat(uart): 支持奇偶校验参数
```

保存退出后：两个"修bug"提交被吸收进第一个提交，第四个提交停下来让你把 message 改得更准确。结果是干净的 2 个提交。

**配套神器 `--fixup`**：开发中发现 3 个提交前的代码有个小错，不想破坏当前节奏：

```bash
git add src/uart.c
git commit --fixup a1b2c3d        # 生成一个 "fixup! feat(uart): ..." 提交
# ……继续开发……最后一次性整理：
git rebase -i --autosquash HEAD~6 # fixup 提交自动排到目标提交后面并标为 fixup
# 配置 git config --global rebase.autosquash true 后连 --autosquash 都不用敲
```

### 常见坑与排错表（第三章）

| 症状 | 原因 | 解法 |
|------|------|------|
| rebase 到一半不知道自己在哪 | 处于逐个重放的中间态 | `git status` 第一行会明确写 "interactive rebase in progress"；三选一：`--continue / --skip / --abort` |
| rebase 后 push 被拒绝 "non-fast-forward" | 哈希全变了，远程还是旧历史 | 确认是自己的私有分支后 `git push --force-with-lease`；如果是公共分支，说明你违反了黄金法则，立刻和团队沟通 |
| 同一个冲突在 rebase 时反复出现 | 每个重放提交都碰同一区域 | 开启 rerere 让 Git 记住冲突解法：`git config --global rerere.enabled true` |
| squash 时想保留全部 message，结果丢了 | 用了 fixup | fixup 丢弃 message 是设计行为，要保留就用 squash |
| rebase -i 里不小心删了某行提交，做完才发现 | 删行 = drop | `git reflog` 找到 rebase 前的 HEAD，`git reset --hard HEAD@{n}` 整体回滚（第五章） |
| 对含 merge commit 的历史 rebase 后 merge 结构消失 | rebase 默认线性化、丢弃 merge | 需要保留合并结构用 `git rebase --rebase-merges`；一般建议：有 merge 的历史别 rebase |

---

## 第四章：日常高频技能

### 4.1 log：像查数据库一样查历史

```bash
# ── 形状类：看分支拓扑（最常用组合，建议做成 alias）──
git log --oneline --graph --all --decorate -20
git config --global alias.lg "log --oneline --graph --all --decorate"
# 以后敲 git lg 即可

# ── 内容类 ──
git log -p src/uart.c              # 该文件每次提交的完整 diff
git log --stat -5                  # 最近 5 次提交的改动统计（哪些文件、增删行数）
git log -L 20,45:src/uart.c        # 只追踪 uart.c 第 20~45 行的演变史（神器！）
git log -L :uart_set_baud:src/uart.c   # 按函数名追踪：uart_set_baud 的每次改动

# ── 过滤类 ──
git log --grep="MQTT" --oneline    # 按 message 关键字过滤
git log -S "epoll_wait" --oneline  # pickaxe：找"增删了这个字符串"的提交
                                   # （比 --grep 强：定位某段代码是谁、哪次提交引入/删除的）
git log --author="Li" --since="2 weeks ago" --oneline
git log v1.0.0..v1.1.0 --oneline   # 两个版本之间都有哪些提交（发布 changelog 就靠它）
git log main..feature/x --oneline  # feature 有而 main 没有的提交（合并前 review 用）
```

> `A..B` 与 `A...B` 的区别（面试偶考）：`log A..B` = B 有而 A 没有的提交；`log A...B` = 两边独有提交的并集（对称差）。注意 `diff A...B` 语义不同：它表示"B 相对共同祖先的改动"，正是 PR 页面展示的 diff。

### 4.2 diff：三种比较对象

对照 1.3 节的三棵树，`diff` 的三个形态一目了然：

```bash
git diff                  # ① 工作区 vs 暂存区 —— "改了但还没 add 的部分"
git diff --cached         # ② 暂存区 vs HEAD  —— "下次 commit 会提交什么"（提交前必看！）
git diff HEAD             # ③ 工作区 vs HEAD  —— "上次提交以来我总共改了什么"（①+②）

# 扩展形态：任意两点比较
git diff HEAD~3 HEAD -- src/         # 两个提交之间，限定 src/ 目录
git diff main...feature/x            # feature 相对分叉点的改动（PR 视角）
git diff v1.0.0 v1.1.0 --stat        # 两个版本改动概览
git diff --word-diff                 # 按词着色，改配置文件/文档时比按行清晰
```

### 4.3 stash：临时抽屉

场景：feature 写到一半，main 上有个紧急 bug 要修，但半成品既不想提交也不能丢。

```bash
git stash push -m "uart 半成品：波特率切换未完成"   # 存入抽屉，工作区瞬间干净
git stash push -u -m "..."       # -u 连未跟踪的新文件一起存（默认不存新文件，易踩坑！）
git stash push -m "只存这俩" src/a.c src/b.c        # 只存指定文件
git stash push -p                # 交互式挑选改动块存（和 add -p 同款体验）

git stash list                   # stash@{0} 是最新的（栈结构）
git stash show -p stash@{0}      # 看某条 stash 的完整 diff（不加 -p 只有统计）

# ……切到 main 修完 bug 回来……
git stash pop                    # 恢复最新一条并从栈中删除
git stash apply stash@{1}        # 恢复指定条目但保留在栈里（要在多个分支重放时用 apply）
git stash drop stash@{1}         # 删除指定条目
git stash branch fix/from-stash stash@{0}   # 冲突时的王牌：基于存 stash 时的提交
                                            # 新建分支并弹出，保证不冲突

# 恢复某个 stash 里的单个文件（restore --source 也能操作 stash）
git restore --source=stash@{0} -- src/uart.c
```

> stash 底层其实也是 commit（存进 refs/stash），所以 `git log stash@{0}` 都能看——再次印证"Git 里一切皆提交对象"。

### 4.4 cherry-pick：跨分支搬运单个提交

场景：release 分支上修了一个 bug，同样的修复也要落到 main；或者提交提错了分支。

```bash
git switch main
git cherry-pick e4f5a6b            # 把 e4f5a6b 的"改动内容"在 main 上重放为一个新提交
git cherry-pick e4f5a6b -x         # -x 在 message 追加 "(cherry picked from commit ...)"
                                   # 跨维护分支同步补丁时强烈建议加，方便日后追踪
git cherry-pick A..B               # 搬一段区间：A 之后到 B 的所有提交（不含 A！）
git cherry-pick A^..B              # 含 A 的写法
git cherry-pick -n e4f5a6b         # --no-commit：只把改动放进工作区+暂存区，攒几个一起提交

# 冲突处理与 rebase 一致：解决 → add → git cherry-pick --continue / --abort
```

注意 cherry-pick 与 rebase 本是同源：**rebase 就是批量 cherry-pick**。所以它同样产生新哈希——同一个修复在两个分支上是两个不同提交，这也是为什么加 `-x` 留线索很重要。

### 4.5 amend：修补最近一次提交

```bash
# 场景1：message 写错了
git commit --amend -m "feat(uart): 支持 termios 原始模式配置"

# 场景2：忘了一个文件
git add include/uart.h
git commit --amend --no-edit       # --no-edit 沿用原 message

# 场景3：作者信息配错了（换电脑忘了 git config）
git commit --amend --reset-author --no-edit
```

**本质**：amend 不是"修改"旧提交，而是**用一个新提交替换它**（哈希必变，1.1 结论②）。因此规则与 rebase 相同：**已推送到公共分支的提交不要 amend**；自己的分支 amend 后需要 `push --force-with-lease`。

### 常见坑与排错表（第四章）

| 症状 | 原因 | 解法 |
|------|------|------|
| stash pop 弹出后新建文件不见了 | 默认 stash 不含未跟踪文件 | 存的时候就要 `-u`；已丢的话新文件从未进对象库，无法找回 |
| stash pop 冲突后 stash 条目还在，重复 pop 又冲突 | 冲突时 pop 不会自动 drop | 解决冲突后手动 `git stash drop`；或干脆用 `stash branch` |
| cherry-pick 一段区间少了第一个提交 | `A..B` 不含 A | 用 `A^..B` |
| amend 后 push 被拒 | 哈希变了 | 私有分支 `--force-with-lease`；已被他人拉取则放弃 amend，改用新提交修正 |
| `git log --grep` 搜不到中文 | 关键字大小写/编码没问题的话，多半是搜了 diff 内容而非 message | 搜代码内容用 `-S` 或 `-G`，`--grep` 只搜 message |
| `-L :函数名:文件` 报错找不到函数 | Git 靠正则猜函数边界，对宏包裹的函数会失手 | 退化用行号形式 `-L 起,止:文件` |

---

## 第五章：救命技能——reflog 与历史修复

### 5.1 reflog：HEAD 的黑匣子（面试高频）

`git reflog` 记录**本地仓库 HEAD 的每一次移动**——commit、checkout、reset、rebase、merge、cherry-pick……全都在案（默认保留 90 天，不可达对象 30 天）。它是纯本地的（不会 push），也正因此是你**误操作后的第一根救命稻草**。

```bash
git reflog
# a1b2c3d HEAD@{0}: reset: moving to HEAD~3     ← 刚才的误操作
# f6e5d4c HEAD@{1}: commit: feat(mqtt): 断线重连  ← 被 reset 掉的提交还在！
# 9a8b7c6 HEAD@{2}: commit: feat(mqtt): 接入主循环
# ...
```

**救场一：误 `reset --hard`，丢了 3 个提交**

```bash
git reflog                          # 找到 reset 前 HEAD 所在的哈希（HEAD@{1}）
git reset --hard HEAD@{1}           # 整个分支瞬间回到 reset 之前
# 原理：那些提交对象一直躺在 .git/objects 里，reset --hard 只是把指针移走了；
# reflog 帮你找回哈希，再把指针移回去而已。
```

**救场二：误删分支（`branch -D`）**

```bash
git branch -D feature/important     # 手滑强删
git reflog                          # 找到该分支最后一次 commit 的哈希，比如 f6e5d4c
git branch feature/important f6e5d4c   # 在该哈希上重建分支，完好如初
```

**救场三：rebase 做砸了，想整体回到 rebase 之前**

```bash
git reflog                          # 找 "rebase (start)" 之前的那条 HEAD@{n}
git reset --hard HEAD@{n}
# 偷懒写法：ORIG_HEAD 保存了 rebase/merge/reset 等危险操作前的位置
git reset --hard ORIG_HEAD
```

> reflog 的边界要说清楚（面试追问点）：它只能救**进过对象库**的东西——提交过的、stash 过的都能救；**从未 add/commit 的工作区改动它救不了**。另外 reflog 是 per-仓库本地的，clone 不带、rm -rf 仓库后没有。

### 5.2 恢复误删的文件

```bash
# 情况1：删了文件还没提交（工作区误删）
rm src/uart.c                       # 手滑
git restore src/uart.c              # 从暂存区/HEAD 拿回来，一秒恢复

# 情况2：删除已经提交了，若干次提交之后才发现
git log --oneline --diff-filter=D -- src/uart.c   # 找到"删除它"的那次提交
git restore --source=<删除提交>^ -- src/uart.c     # 从删除前一个提交（^）恢复

# 情况3：add 过但从未 commit，之后被覆盖/丢弃
git fsck --lost-found               # 扫描无主 blob，去 .git/lost-found/other/ 里翻
                                    # （blob 没有文件名，要靠内容辨认，成功率看运气）
```

### 5.3 提交了大文件 / 敏感文件：从整个历史里移除

典型事故：把 500MB 的 `rootfs.tar` 或交叉编译产物提交了，后来虽然 `git rm` 删了，但**仓库还是巨大**——因为历史提交里 blob 还在，clone 时照样全量下载。

**为什么普通手段没用**：`git rm` + commit 只是让"新快照"不含它，历史快照原封不动。要真正瘦身必须**改写全部相关历史**（每个含它的 commit 都要换 tree、换哈希——又回到 1.1 结论②）。

工具选择：官方推荐 **git-filter-repo**（老的 `filter-branch` 已被官方标记为不推荐：又慢又容易出错）：

```bash
# WSL2 里安装
sudo apt install git-filter-repo    # 或 pip install git-filter-repo

# 在仓库的全新 clone 上操作（filter-repo 强制要求 fresh clone，防止改坏工作仓库）
git clone git@github.com:you/repo.git repo-clean && cd repo-clean

git filter-repo --invert-paths --path rootfs.tar          # 从所有历史提交中抹掉该文件
git filter-repo --strip-blobs-bigger-than 10M             # 或：抹掉所有超过 10MB 的 blob

# 之后：force push + 通知所有人重新 clone（历史哈希全变，旧 clone 全部作废）
```

**必须知道的三个后果**：① 全部提交哈希改变，等同于对整个仓库违反一次"rebase 黄金法则"，需要全员配合重新 clone；② 如果删的是密钥/密码，**改历史不等于泄漏解除**——密钥已经泄漏，必须立刻吊销换新；③ 预防远胜治疗——`.gitignore` 写好（见 6.4），并考虑给二进制大文件用 Git LFS。

### 常见坑与排错表（第五章）

| 症状 | 原因 | 解法 |
|------|------|------|
| reflog 里找不到想要的记录 | 超过保留期被 gc 回收，或操作发生在另一台机器 | reflog 是本地的、有期限的；重要节点用 tag/分支固定，别依赖 reflog 长期保存 |
| `reset --hard HEAD@{1}` 后发现回错位置 | reflog 序号理解反了（{0} 是最新） | 别慌，这次 reset 又被记进 reflog 了，继续用 reflog 跳回去 |
| filter-repo 之后仓库体积没变小 | 本地对象要等 gc；且旧 clone 依然全量 | `git gc --prune=now --aggressive` 看本地效果；远端以 push 后新 clone 的体积为准 |
| 误删文件用 `restore` 恢复失败，提示 pathspec 不匹配 | 该文件从未被跟踪过 | Git 只管跟踪过的文件；未跟踪文件的删除与 Git 无关，找回收站/编辑器历史 |
| force push 清理历史后，同事 pull 出现大量冲突 | 同事本地还是旧历史 | 全员：备份未推送工作 → 重新 clone → cherry-pick 搬运本地提交；这就是改公共历史的代价 |

---

## 第六章：团队协作

### 6.1 GitHub fork / PR / code review 流程

开源项目和多数公司都用 **fork + Pull Request** 模式（公司内部有时简化为"同仓库分支 + PR"，流程相同，少了 fork 一步）：

```bash
# ── 一次性设置 ──
# 1. GitHub 页面上点 Fork，把 upstream 仓库复制到自己名下
git clone git@github.com:you/mosquitto.git        # 2. clone 自己的 fork
cd mosquitto
git remote add upstream git@github.com:eclipse/mosquitto.git   # 3. 添加上游
git remote -v      # origin = 你的 fork（可写），upstream = 官方仓库（只读）

# ── 每个功能/修复的循环 ──
git fetch upstream                         # 1. 同步上游最新代码
git switch -c fix/reconnect-race upstream/main   # 2. 基于上游 main 开分支
# ……开发、提交（遵守 6.3 的 message 规范）……
git push -u origin fix/reconnect-race      # 3. 推到自己的 fork
# 4. GitHub 页面出现提示，点 "Compare & pull request"，填写：
#    - 标题 = 一句话说清改了什么（会成为合并后的 commit 标题）
#    - 描述 = 为什么改 + 怎么验证的（嵌入式项目务必写清在什么板子/环境验证）
# 5. CI 跑通过、reviewer 提意见 → 本地修改后继续 push，PR 自动更新
git add -u && git commit -m "fix: 按 review 意见改用 CLOCK_MONOTONIC"
git push
# 6. 合并后清理
git switch main && git branch -d fix/reconnect-race
```

**Code review 实用守则**（作为提交者）：PR 要小（300 行内最容易被认真看）；一个 PR 只做一件事；被评论不是被攻击，逐条回复"已改"或说明理由。（作为 reviewer）：先看设计再抠细节；用提问代替命令（"这里用 epoll 边沿触发是否会漏事件？"）；能跑一下就跑一下。

### 6.2 SSH key 配置（WSL2）

HTTPS 每次 push 要 token，SSH 一劳永逸。**在 WSL2 里操作**（Windows 侧另有一套，别混用）：

```bash
# 1. 生成密钥对（ed25519 是当前推荐算法，比 RSA 短且快）
ssh-keygen -t ed25519 -C "ggggyuanli@gmail.com"
# 一路回车（默认路径 ~/.ssh/id_ed25519，passphrase 可留空或设置）

# 2. 把公钥内容贴到 GitHub → Settings → SSH and GPG keys → New SSH key
cat ~/.ssh/id_ed25519.pub          # 复制整行 ssh-ed25519 AAAA... 邮箱

# 3. 验证
ssh -T git@github.com
# 成功输出：Hi <你的用户名>! You've successfully authenticated, but GitHub does
# not provide shell access.       ← 这句"but"是正常的，不是错误

# 4. 已用 HTTPS clone 的仓库切到 SSH
git remote set-url origin git@github.com:you/repo.git
```

> 权限要点：`~/.ssh` 目录 700、私钥 600，否则 ssh 会拒绝使用（"Permissions are too open"）。私钥（无 `.pub` 后缀的那个）**永远不给任何人、不进任何仓库**。

### 6.3 commit message 规范：Conventional Commits

格式：`<type>(<scope>): <subject>`，空行后可写 body（为什么这么改）和 footer（关联 issue、破坏性变更）。

| type | 用途 | 示例 |
|------|------|------|
| feat | 新功能 | `feat(uart): 支持 460800 波特率` |
| fix | 修 bug | `fix(mqtt): 修复断网后重连不释放旧 socket 的 fd 泄漏` |
| docs | 只改文档 | `docs: 补充 epoll 笔记的 LT/ET 对比` |
| refactor | 重构（不改行为） | `refactor(log): 抽取环形缓冲区为独立模块` |
| perf | 性能优化 | `perf(parse): Modbus CRC 查表法替代逐位计算` |
| test | 加/改测试 | `test(uart): 增加奇偶校验回环测试` |
| build | 构建系统/依赖 | `build: CMake 添加 aarch64 工具链文件` |
| chore | 杂务（不改 src/test） | `chore: 更新 .gitignore` |
| ci | CI 配置 | `ci: PR 触发交叉编译检查` |
| revert | 回滚提交 | `revert: feat(uart): 支持 460800 波特率` |

**给中文团队的实用建议**：

1. **type/scope 用英文（工具链要解析它们），subject 用中文**——上表就是这个风格。团队内可读性远比"看起来国际化"重要；
2. subject 用**祈使句式陈述做了什么**，不写句号，50 字以内；body 每行 72 字符内，重点写 **why**（"为什么要改"比"改了什么"有价值，后者 diff 里都有）；
3. 破坏性变更在 footer 写 `BREAKING CHANGE: 配置文件字段 baud 改名为 baudrate`，工具会据此提升主版本号（见第八章 semver）；
4. 规范的价值不在好看：`git log --grep="^fix"` 一键筛出所有修复、changelog 可以自动生成（commitizen/git-cliff）、语义化版本可以自动推导。**规范是给机器和三个月后的自己看的**。

### 6.4 .gitignore：C / 嵌入式项目模板

```gitignore
# ───── 编译中间产物 ─────
*.o
*.a            # 静态库
*.so
*.so.*         # 动态库及带版本号的
*.d            # gcc -MMD 生成的依赖文件
*.gch          # 预编译头

# ───── 链接/固件产物（本机和交叉编译的都在内）─────
*.elf
*.bin
*.hex
*.map          # 链接器内存映射
*.lst          # 反汇编清单
*.img
*.itb          # FIT image
uImage
zImage

# ───── 构建目录（约定所有构建都在 build*/ 下，一条规则全覆盖）─────
build/
build-*/       # 如 build-aarch64/、build-x86/，多目标构建目录
cmake-build-*/ # CLion 默认构建目录
output/        # Buildroot 产物

# ───── core dump 与调试产物 ─────
core
core.*         # core.<pid>（板子上 ulimit -c unlimited 拉回来分析的文件别提交）
vgcore.*       # valgrind 的 core
*.gcda
*.gcno         # gcov 覆盖率数据
perf.data*

# ───── 工具链 / 第三方（本地解压的 sysroot、工具链不进库）─────
toolchain/
sysroot/
*.tar.gz
*.tar.xz

# ───── 编辑器与系统 ─────
.vscode/*
!.vscode/launch.json       # 调试配置团队共享，显式放行（! 是白名单语法）
!.vscode/tasks.json
.idea/
*.swp                      # vim 交换文件
.DS_Store
Thumbs.db

# ───── 其他 ─────
compile_commands.json      # clangd 用的编译数据库，由 CMake 生成，机器相关
*.log
```

三条使用要点：

```bash
# 1. .gitignore 只对"未跟踪"文件生效！已提交过的文件要先从暂存区移除：
git rm --cached build/firmware.elf    # --cached 只解除跟踪，不删本地文件
git commit -m "chore: 停止跟踪构建产物"

# 2. 查某个文件为什么被忽略（规则多了容易误伤）：
git check-ignore -v src/main.o
# .gitignore:3:*.o    src/main.o     ← 第 3 行的 *.o 规则命中

# 3. 临时想看所有被忽略的文件：
git status --ignored
```

### 常见坑与排错表（第六章）

| 症状 | 原因 | 解法 |
|------|------|------|
| push 报 "Permission denied (publickey)" | SSH key 没配好，或 WSL2/Windows 两套 key 混了 | `ssh -T git@github.com` 定位；确认在 WSL2 里生成并添加的是 `~/.ssh/id_ed25519.pub`；`ssh -vT` 看它实际尝试了哪些 key |
| PR 显示大量无关提交 | 分支不是从最新上游拉的，或错把 main 合进来过 | `git rebase upstream/main` 整理后 force-with-lease；开分支时养成 `-c xx upstream/main` 的习惯 |
| .gitignore 加了规则但文件还在 status 里 | 文件已被跟踪 | `git rm --cached` 解除跟踪（见上） |
| fork 落后上游几百个提交 | 从未同步 | `git fetch upstream && git switch main && git merge --ff-only upstream/main && git push`；`--ff-only` 保证 main 纯净，合不动就说明 main 被污染了 |
| 同事的中文 commit message 在你终端显示乱码 | 终端/Git 编码不一致 | 全员统一 UTF-8：`git config --global i18n.commitEncoding utf-8`，WSL2 里 `locale` 确认 `zh_CN.UTF-8` 或 `C.UTF-8` |
| 私钥不小心提交进仓库 | .gitignore 没覆盖 | **立刻吊销该密钥**（GitHub 删除公钥、重新生成），再按 5.3 用 filter-repo 清历史——顺序不能反 |

---

## 第七章：调试利器——bisect 与 blame

### 7.1 git bisect：二分定位引入 bug 的提交（面试高频）

场景：固件跑着跑着发现"温度上报偶发丢包"，确定 v1.0.0 时还是好的，现在（100 个提交之后）是坏的。逐个提交排查要试 100 次，**二分只要 log₂100 ≈ 7 次**。

```bash
git bisect start
git bisect bad                 # 当前提交是坏的
git bisect good v1.0.0         # v1.0.0 是好的
# Git 自动 checkout 到区间正中的提交，你编译测试后回答：
git bisect good                # 这个提交没问题 → 范围砍半，Git 跳到新的中点
git bisect bad                 # 这个提交有问题 → 另一半砍掉
# ……重复 6~7 轮……
# 最终输出：<哈希> is the first bad commit（并显示该提交详情）
git bisect reset               # 结束，回到 bisect 前的位置
```

**全自动模式**是 bisect 的真正威力：写一个测试脚本，**返回 0 表示好、返回 1~127（除 125）表示坏、返回 125 表示"此提交无法测试请跳过"**，然后 `git bisect run` 全程无人值守。

下面是一个**完整可运行的演练脚本**，自己造一个带 bug 的仓库并用 bisect 自动揪出来（复制到 WSL2 里直接跑）：

```bash
#!/bin/bash
# bisect_drill.sh —— git bisect 完整演练：
# 造 20 个提交的仓库，第 13 个悄悄引入 bug，再用 bisect run 自动定位它
set -e

# 1. 建演练仓库
rm -rf /tmp/bisect-drill && mkdir /tmp/bisect-drill && cd /tmp/bisect-drill
git init -q && git config user.name drill && git config user.email d@d.com

# 2. 初始版本：一个正确的 add 函数 + 测试
cat > calc.c <<'EOF'
int add(int a, int b) { return a + b; }
EOF
cat > test.c <<'EOF'
int add(int, int);
int main(void) { return add(2, 3) == 5 ? 0 : 1; }   /* 通过返回 0，失败返回 1 */
EOF
git add . && git commit -qm "c01: 初始版本"

# 3. 制造 19 个后续提交，其中第 13 个引入 bug（把 + 改成 -）
for i in $(seq 2 20); do
    if [ "$i" -eq 13 ]; then
        # 引入 bug 的提交（现实中它会混在一次"看似无害的重构"里）
        sed -i 's/a + b/a - b/' calc.c
        git commit -qam "c13: 重构 add 的实现"
    else
        echo "// 第 $i 次无关修改" >> calc.c
        git commit -qam "c$(printf %02d "$i"): 无关修改"
    fi
done

# 4. 写自动判定脚本：编译 + 运行测试（这就是你项目里的"最小复现用例"）
cat > check.sh <<'EOF'
#!/bin/bash
gcc -o test calc.c test.c 2>/dev/null || exit 125   # 编译都过不了 → 125 = 跳过此提交
./test                                              # 退出码 0=good 1=bad，bisect 直接采纳
EOF
chmod +x check.sh

# 5. 自动二分：整个区间 20 个提交，约 4~5 次编译测试后直接报出凶手
git bisect start HEAD "$(git rev-list --max-parents=0 HEAD)"   # bad=HEAD good=第一个提交
git bisect run ./check.sh
echo "──── 上方 'is the first bad commit' 应指向 c13 ────"
git bisect reset
```

运行效果：几秒钟后输出 `... is the first bad commit`，指向 "c13: 重构 add 的实现"。

**工程实践要点**：

- check 脚本就是"最小复现用例"——平时 bug 报告里要求的复现步骤，此刻直接变成生产力；交叉编译项目里脚本可以是 `make CROSS_COMPILE=aarch64-linux-gnu- && scp 到板子跑测试 && 取回结果`，只要退出码对，bisect 照样全自动；
- **它假设 bug 是"单个提交引入"且区间内提交都可构建**——这正是"小步提交、每个提交可编译"习惯的最大回报（呼应 2.2 与 9.2 节）；
- `git bisect log` 可导出决策记录，`git bisect skip` 手动跳过坏提交。

### 7.2 blame：这行代码是谁、为什么写的

```bash
git blame -L 40,60 src/uart.c        # 只看 40~60 行：每行显示 最后修改的提交/作者/时间
git blame -w -C -L 40,60 src/uart.c  # -w 忽略空白改动；-C 追踪跨文件复制的代码来源
                                     # （没有它们，一次 clang-format 就会"背走"全部 blame）

# blame 只给"最后一次"修改。要看该行完整演变史，回到 log -L：
git log -L 45,45:src/uart.c          # 第 45 行从诞生到现在的每次变更及其 diff
```

**正确用法**：blame 的价值不是"找谁背锅"，而是**找到那次提交的 message 和关联 PR/issue，理解这行"奇怪代码"当年为什么这么写**（多半是修某个具体 bug 的补丁）。删掉看似多余的代码前，先 blame 一下——这是老工程师的肌肉记忆。

### 常见坑与排错表（第七章）

| 症状 | 原因 | 解法 |
|------|------|------|
| bisect 中途忘了自己标到哪了 | 二分好几轮容易迷失 | `git bisect log` 查看全部已标记记录；`git bisect visualize` 图形化看剩余区间 |
| bisect 到某个提交编译都过不了 | 历史上有"坏提交"（不可构建） | 手动 `git bisect skip`；自动模式让脚本 `exit 125`（如演练脚本） |
| bisect run 的脚本明明失败却被当 good | 脚本最后一个命令掩盖了真实退出码 | 确保脚本退出码真实传递（`set -e` 或显式 `exit $?`）；注意 `make && ./test` 里 make 失败应给 125 而不是 1 |
| blame 显示的全是"格式化提交" | 全文件 reformat 覆盖了 blame | `-w` 忽略空白；GitHub 网页端点 "ignore whitespace"；仓库可配 `.git-blame-ignore-revs` 忽略指定的格式化提交 |
| bisect 结束后忘了 reset，一直在 detached HEAD 上干活 | bisect 过程就是不断 checkout 旧提交 | `git bisect reset` 回到起点；已经提交了的话按第一章 detached HEAD 方法救 |

---

## 第八章：tag 与版本发布

### 8.1 轻量 tag vs 附注 tag

| | 轻量 tag（lightweight） | 附注 tag（annotated） |
|--|--|--|
| 本质 | 一个指向 commit 的**纯指针**（refs/tags/ 下的文件） | 一个独立的 **tag 对象**（1.1 节第 4 种对象），再指向 commit |
| 携带信息 | 无 | 打 tag 的人、时间、说明信息、可 GPG 签名 |
| 命令 | `git tag v1.2.0` | `git tag -a v1.2.0 -m "..."` |
| 用途 | 本地临时书签 | **一切正式发布**（`git describe` 默认也只认它） |

```bash
# 发布版本：永远用附注 tag，-m 写 changelog 摘要
git tag -a v1.2.0 -m "v1.2.0: 支持 MQTT 断线重连；修复串口奇偶校验；见 CHANGELOG"

git tag                              # 列出所有 tag
git tag -l "v1.2.*"                  # 按模式过滤
git show v1.2.0                      # 看 tag 信息 + 所指提交
git tag -a v1.1.9 -m "补打" a1b2c3d  # 给历史提交补打 tag

# tag 默认不随 push 上传！要显式推：
git push origin v1.2.0               # 推单个
git push --follow-tags               # 推分支时顺带推"可达的附注 tag"（推荐配置成默认：
                                     #   git config --global push.followTags true）
# 删除
git tag -d v1.2.0                    # 删本地
git push origin --delete v1.2.0      # 删远程（发出去的版本号原则上不删不改，宁可发 v1.2.1）
```

### 8.2 语义化版本（Semantic Versioning）

`MAJOR.MINOR.PATCH`（如 `v2.4.1`）：

- **MAJOR**：不兼容的变更（配置文件格式变了、通信协议字段变了、A 板固件放到 B 板跑不了）；
- **MINOR**：向后兼容的新功能（老配置、老对端不受影响）；
- **PATCH**：向后兼容的 bug 修复。

预发布用后缀：`v2.0.0-rc.1`（release candidate）、`v1.3.0-beta.2`。与 6.3 节呼应：commit 里的 `feat` 对应 MINOR、`fix` 对应 PATCH、`BREAKING CHANGE` 对应 MAJOR——规范化提交让版本号可以由工具自动推导。

### 8.3 给固件版本号打 tag 的实践

嵌入式的核心诉求：**拿到板子上任何一个正在跑的固件，能唯一对应回一个 commit**。做法是把 `git describe` 的输出在构建时注入固件：

```bash
git describe --tags --dirty --always
# 三种典型输出：
#   v1.2.0                  ← 正好构建在 tag 上（正式发布版）
#   v1.2.0-14-ga1b2c3d      ← v1.2.0 之后第 14 个提交，当前哈希 a1b2c3d（开发版）
#   v1.2.0-14-ga1b2c3d-dirty ← 工作区还有未提交修改（这种固件严禁发给客户！）
```

Makefile 注入（CMake 同理，`execute_process` 调 git describe 后 `configure_file` 生成 version.h，参考 [CMake与单元测试](./CMake与单元测试.md)）：

```makefile
# Makefile 片段：把版本号编进固件
FW_VERSION := $(shell git describe --tags --dirty --always 2>/dev/null || echo unknown)
CFLAGS     += -DFW_VERSION=\"$(FW_VERSION)\"
```

```c
/* main.c —— 固件启动时打印版本，日志里永远知道跑的是哪个 commit */
#include <stdio.h>
#ifndef FW_VERSION
#define FW_VERSION "unknown"    /* 兜底：脱离 git 环境构建时 */
#endif
int main(void)
{
    printf("firmware %s (built %s %s)\n", FW_VERSION, __DATE__, __TIME__);
    /* ... */
}
```

**发布流程建议**：main 上验证通过 → `git tag -a vX.Y.Z -m "..."` → push tag → **CI 由 tag 触发交叉编译出正式固件**（保证发布物出自干净 tag，绝无 -dirty）→ 固件文件名带版本 `tempmon-aarch64-v1.2.0.bin` → GitHub Release 上传固件并粘贴 changelog（`git log v1.1.0..v1.2.0 --oneline` 整理而来）。

### 常见坑与排错表（第八章）

| 症状 | 原因 | 解法 |
|------|------|------|
| push 之后同事看不到我的 tag | tag 默认不随 push | `git push origin <tag>` 或配置 `push.followTags` |
| `git describe` 报 "No names found" | 仓库里还没有任何附注 tag | 打第一个附注 tag；或临时加 `--always` 退化输出短哈希 |
| describe 输出总带 -dirty | 工作区有未提交修改（常见元凶：构建过程自己生成/修改了被跟踪文件） | 构建产物必须进 .gitignore；发布构建前 `git status` 必须干净 |
| 同名 tag 本地远程不一致 | 有人移动过 tag（`tag -f`） | 原则：**发布过的 tag 永不移动**，错了就发新 PATCH 版本；确要同步用 `git fetch --tags --force` |
| 板子上的固件不知道对应哪个代码 | 构建时没注入版本 | 按 8.3 注入 FW_VERSION，让固件自报家门；这是嵌入式团队的红线规范 |
| CI 里 describe 拿不到 tag | CI 默认浅克隆（shallow clone）不含 tag/完整历史 | CI 配置里设 `fetch-depth: 0`（GitHub Actions）或 `git fetch --unshallow --tags` |

---

## 第九章：给本仓库的落地建议

本仓库（`E:/vscode-file/mimopro`，编号目录 `00_环境与测试指南` ~ `10_应用项目实战`）目前还不是 git 仓库。以下是从 `git init` 到日常习惯的具体方案。

### 9.1 初始化与首次提交的组织

**建议在 WSL2 的 Linux 文件系统里放仓库本体**（如 `~/mimopro`），而不是 `/mnt/e/...`：跨文件系统访问 git 操作慢 5~10 倍，且易踩换行符/权限位问题。如果暂时保留在 E 盘，务必做好下面第 2 步的配置。

```bash
cd /mnt/e/vscode-file/mimopro        # 或迁移后的 ~/mimopro

# 1. 初始化，主分支直接叫 main
git init -b main

# 2. Windows + WSL2 环境三件套配置（在 WSL2 里执行）
git config --global user.name  "你的名字"
git config --global user.email "ggggyuanli@gmail.com"
git config --global core.autocrlf input     # 提交时 CRLF→LF，检出不转换（WSL/Linux 推荐）
git config core.filemode false              # 仅 /mnt/* 下的仓库需要：忽略权限位假差异
git config --global init.defaultBranch main
git config --global pull.rebase true        # 个人仓库 pull 用 rebase，历史干净
git config --global rerere.enabled true     # 记住冲突解法
git config --global alias.lg "log --oneline --graph --all --decorate"

# 3. 先写 .gitignore（第 6.4 节模板精简版，学习仓库主要是文档+练习代码）
cat > .gitignore <<'EOF'
*.o
*.elf
*.out
a.out
build/
build-*/
core
core.*
*.swp
.vscode/*
!.vscode/launch.json
!.vscode/tasks.json
compile_commands.json
EOF

# 4. 首次提交：不要把所有东西挤成一个 "init"。按目录分层提交，
#    让 log 从第一天起就是一份仓库结构说明书：
git add .gitignore README.md
git commit -m "chore: 初始化仓库，添加 .gitignore 与 README"

git add 00_环境与测试指南 05_Linux基础与工具链
git commit -m "docs: 导入环境搭建与 Linux 工具链笔记"

git add 01_C语言与CPP 02_算法
git commit -m "docs: 导入 C/C++ 与算法笔记"

git add 03_单片机与RTOS 04_通信协议
git commit -m "docs: 导入单片机、RTOS 与通信协议笔记"

git add 06_Linux系统编程 07_Linux内核与驱动 08_UBoot与系统构建 09_体系结构与调试
git commit -m "docs: 导入 Linux 系统编程、内核驱动与系统构建笔记"

git add 10_应用项目实战
git commit -m "feat: 导入温度监控实战项目"

git add -A && git status             # 兜底检查：确认没有遗漏文件
```

### 9.2 学习仓库的提交习惯

学习仓库的 git 历史 = **你的学习日志**。原则：**一个"完成动作"一个提交**，而不是"一天攒一个大杂烩提交"。

| 学习动作 | 提交示例 |
|---------|---------|
| 做完一个编程练习 | `feat(06): 完成 epoll 回显服务器练习，支持 1000 并发` |
| 给文档做了批注/勘误 | `docs(04): 批注 MQTT QoS 三个等级的实测行为差异` |
| 写完一篇新笔记 | `docs(05): 新增 git 工作流笔记` |
| 修正练习代码的 bug | `fix(10): 温度采集线程退出时未 join 导致资源泄漏` |
| 复习自测 | `docs(05): 完成 Linux 综合自测卷并订正错题` |

这个习惯的三重回报：① 每个提交可独立回看，`git lg` 就是学习时间线；② 将来 bisect 定位"哪次改动弄坏了练习程序"成为可能（7.1 的前提）；③ 面试时你的 GitHub 提交历史本身就是最有说服力的学习证明——**规律的、message 规范的提交记录，比简历上一句"熟悉 Git"值钱得多**。

进一步建议：在 GitHub 建私有（或公开）仓库作为 origin，每天学习结束 `git push`——异地备份 + 养成推送习惯一举两得；练习项目（如 `10_应用项目实战` 下新项目）用 feature 分支开发、自己给自己发 PR 合并，把第二、六章的流程演练成肌肉记忆；每完成一个学习阶段打附注 tag（`git tag -a stage-linux-basic -m "Linux 基础阶段完成"`），复习时 `git diff stage-a stage-b --stat` 能直观看到阶段产出。

### 常见坑与排错表（第九章）

| 症状 | 原因 | 解法 |
|------|------|------|
| WSL2 里操作 /mnt/e 下的仓库巨慢 | 跨 9p 文件系统 I/O 开销大 | 仓库迁到 WSL2 原生文件系统（~/），Windows 侧用 `\\wsl$\Ubuntu\home\...` 或 VS Code Remote-WSL 访问 |
| Windows 编辑器和 WSL2 交替编辑后 diff 全是换行符 | CRLF/LF 混用 | `core.autocrlf input` + 编辑器统一 LF（VS Code 右下角选 LF；或加 `.gitattributes`：`* text=auto eol=lf`） |
| status 显示大量 filemode 变更 | NTFS 不存 Unix 权限位 | `git config core.filemode false`（仅限 /mnt/* 仓库） |
| 中文文件名在 status 里显示 `\346\226\207...` 转义 | Git 默认转义非 ASCII 路径 | `git config --global core.quotepath false` |
| 提交时把练习的编译产物一起交了 | .gitignore 不全 | 按 6.4 补规则 + `git rm --cached` 清理；提交前养成看一眼 `git status` 的习惯 |
| 想每天自动提交 | 自动提交产生无意义 message | 不建议自动 commit（历史失去信息量）；只自动 push 已有提交可以接受 |

---

## 自测题

尝试独立回答后再对照答案。标 ★ 的是面试高频。

**1. ★ `git reset --soft / --mixed / --hard` 的区别是什么？分别用三棵树解释。**

<details><summary>参考答案</summary>

三者都把当前分支指针（连同 HEAD）移到目标提交，区别在另外两棵树：`--soft` 只动指针，暂存区和工作区保持原样（原有改动呈"已暂存"状态）；`--mixed`（默认）再把暂存区重置为目标提交（改动退回工作区，呈"未暂存"状态）；`--hard` 三棵树全部重置为目标提交，未提交改动丢失（已提交的可用 reflog 找回）。
</details>

**2. ★ 分支在 Git 里的本质是什么？为什么创建/删除分支几乎零开销？**

<details><summary>参考答案</summary>

分支是 `.git/refs/heads/` 下一个仅存 40 位 commit 哈希的文本文件（指针）。创建分支只是写一个 41 字节文件，不复制任何代码；删除分支只是删这个文件，提交对象仍在对象库中。HEAD 则是指向当前分支的"指针的指针"。
</details>

**3. ★ 什么是 detached HEAD？在这种状态下做的提交如何救回？**

<details><summary>参考答案</summary>

HEAD 直接指向某个 commit 而非分支（如 `checkout <哈希>`、checkout tag、bisect 过程中）。此时的提交没有分支引用，切走后"看不见"。救法：切走前 `git switch -c 新分支`；已切走则 `git reflog` 找到提交哈希，`git branch 新分支 <哈希>`。
</details>

**4. ★ fast-forward 合并与三方合并（--no-ff）的区别？团队合入 feature 分支为什么常用 --no-ff？**

<details><summary>参考答案</summary>

ff：目标分支自分叉后无新提交，直接前移指针，不产生新提交，历史为直线。三方合并：基于共同祖先做合并，生成双 parent 的 merge commit。`--no-ff` 强制生成 merge commit，保留"这组提交属于同一功能"的结构信息，且可用 `git revert -m 1` 整组回滚，便于按功能审计历史。
</details>

**5. ★ rebase 的黄金法则是什么？违反后会发生什么？**

<details><summary>参考答案</summary>

永不 rebase 公共分支（已被他人基于其开发的历史）。rebase 重放提交会生成全新哈希，强推后同事本地的旧提交与新提交被视为不同历史，pull 时产生混乱的重复提交与冲突，全员需手动修复。只 rebase 自己私有分支；已推送的私有分支 rebase 后用 `--force-with-lease` 推送。
</details>

**6. 解释冲突标记 `<<<<<<< HEAD` / `=======` / `>>>>>>> branch` 各段的含义。解决冲突的完整步骤是什么？**

<details><summary>参考答案</summary>

`<<<<<<< HEAD` 到 `=======` 之间是当前分支（执行 merge 时所在分支，ours）的内容；`=======` 到 `>>>>>>> branch` 之间是被合入分支（theirs）的内容。步骤：`git status` 列出冲突文件 → 逐个编辑为最终内容并删除标记 → 编译/测试验证 → `git add` 宣告解决 → 全部解决后 `git commit`。中途可 `git merge --abort` 放弃。开启 `merge.conflictstyle diff3` 可额外显示共同祖先内容辅助判断。
</details>

**7. `git diff`、`git diff --cached`、`git diff HEAD` 分别比较什么？**

<details><summary>参考答案</summary>

`git diff`：工作区 vs 暂存区（改了未 add 的部分）；`--cached`：暂存区 vs HEAD（下次提交的内容）；`HEAD`：工作区 vs HEAD（上次提交以来的全部改动，即前两者之和）。
</details>

**8. ★ 误执行 `git reset --hard` 丢掉了已提交的工作，如何恢复？reflog 的能力边界在哪里？**

<details><summary>参考答案</summary>

`git reflog` 找到 reset 前 HEAD 的位置（如 `HEAD@{1}`），`git reset --hard HEAD@{1}` 恢复；或用 `ORIG_HEAD`。边界：reflog 只能恢复进过对象库的内容（提交过、stash 过的），从未 add/commit 的工作区改动无法恢复；且 reflog 是本地的、有过期时间（默认约 90 天）。
</details>

**9. 仓库里曾提交过 500MB 的固件包，现在 `git rm` 了体积依然巨大，为什么？如何彻底清除？**

<details><summary>参考答案</summary>

`git rm` 只让新快照不含该文件，历史提交中的 blob 仍在对象库并随 clone 传播。彻底清除需改写全部相关历史：用 git-filter-repo（如 `--invert-paths --path 文件` 或 `--strip-blobs-bigger-than 10M`），随后 force push、全员重新 clone（所有哈希已变）。若涉密钥，必须先吊销密钥再清历史。
</details>

**10. ★ 描述 git bisect 的原理和自动化用法。自动脚本的退出码约定是什么？**

<details><summary>参考答案</summary>

在已知 good 和 bad 的提交区间内二分查找：每轮 checkout 中点提交由用户（或脚本）判定 good/bad，范围折半，log₂N 轮后定位"第一个坏提交"。自动化：`git bisect run ./脚本`，脚本退出码 0=good，1~127（除 125）=bad，125=该提交无法测试（跳过）。前提是提交粒度小且各提交可构建。
</details>

**11. 轻量 tag 与附注 tag 的区别？为什么正式发布必须用附注 tag？tag 如何推送到远程？**

<details><summary>参考答案</summary>

轻量 tag 仅是 refs/tags 下的指针文件；附注 tag 是独立 tag 对象，含打 tag 者、时间、说明，可 GPG 签名，`git describe` 默认只认附注 tag。发布需要可追溯的元数据与说明，故用 `tag -a`。tag 不随普通 push 上传，需 `git push origin <tag>` 或 `git push --follow-tags`（可配 `push.followTags` 为默认）。
</details>

**12. `git commit --amend` 的本质是什么？什么情况下不能用？**

<details><summary>参考答案</summary>

本质是用一个新提交对象替换最近一次提交（哈希必变），等价于"软撤销 + 重新提交"。凡已推送到公共分支、可能已被他人拉取的提交不能 amend（与 rebase 黄金法则同理）；私有分支 amend 后需 `push --force-with-lease`。
</details>

---

> **下一步**：按第九章把本仓库 `git init` 起来，用第二章的 feature 流程开发 `10_应用项目实战` 的下一个项目，并在项目里实践第八章的固件版本注入。命令忘了随时回来查，但"三棵树 + 对象/指针"这套模型，请确保已经长在脑子里。
