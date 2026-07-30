# SQLite3 数据存储与掉电安全

> **本文定位**：承接《06_Linux系统编程/linux_system_programming.md》第一章（已覆盖 open/read/write/lseek/stat 等文件 IO 基础）与《04_通信协议/RS485_ModbusRTU_MQTT.md》（已覆盖 MQTT QoS 语义、libmosquitto 客户端、温度监控项目的 topic 规划）。本文**不再重复**文件 IO 系统调用的用法与 MQTT 协议本身，直接解决两个真实问题：
> 1. **设备本地怎么存数据**——温度采样、运行日志、配置，掉电后还能读回来，这是 SQLite 的主场；
> 2. **断网期间的数据怎么补传**——本地缓存表 + 已上传标记 + MQTT 重连补传，与 MQTT 篇第七章的温度监控上云设计直接衔接。
>
> 中间穿插一整章**通用掉电安全**（write 不等于落盘、fsync、原子 rename），它不只服务 SQLite——`06_Linux系统编程/linux-text/10_inotify_config` 里"编辑器原子替换触发 IN_MOVED_TO"的另一半真相（写入方为什么要这样保存）在本文补齐。标注"面试高频"的小节是嵌入式应用岗面试官必追问的原理层。

## 目录

1. [选型：为什么嵌入式几乎都用 SQLite](#一选型为什么嵌入式几乎都用-sqlite)
2. [环境准备与命令行速览](#二环境准备与命令行速览)
3. [C API 完整教学](#三c-api-完整教学)
4. [实战贯穿：温度采样数据库](#四实战贯穿温度采样数据库)
5. [事务与性能](#五事务与性能)
6. [WAL 模式 vs 回滚日志](#六wal-模式-vs-回滚日志)
7. [synchronous 级别与掉电安全权衡](#七synchronous-级别与掉电安全权衡)
8. [多线程使用](#八多线程使用)
9. [维护与可靠性](#九维护与可靠性)
10. [通用掉电安全篇（不只 SQLite）](#十通用掉电安全篇不只-sqlite)
11. [断网续传设计](#十一断网续传设计)
12. [交叉编译 SQLite3](#十二交叉编译-sqlite3)
13. [自测题](#十三自测题)
14. [自测题参考答案](#十四自测题参考答案)

---

## 一、选型：为什么嵌入式几乎都用 SQLite

### 1.1 三条路线对比（面试高频）

设备上要存温度历史、报警记录、运行参数，摆在面前的三条路：

| 维度 | 自己写文件（fprintf/write） | SQLite | 服务端数据库（MySQL/PostgreSQL） |
|------|------|------|------|
| 部署形态 | 无依赖 | **单个 .c/.h 编进程序**，库文件就是一个普通文件 | 独立服务进程 + 配置 + 账号体系 |
| 资源占用 | 最小 | 代码约 750KB，运行内存可压到几百 KB | 几十 MB 起步，嵌入式板上通常装不起 |
| 崩溃/掉电一致性 | **全部自己实现**（见第十章有多难） | 事务 + 日志，ACID 内建 | ACID 内建 |
| 查询能力 | 自己遍历解析 | 完整 SQL：索引、聚合、JOIN | 完整 SQL |
| 并发 | 自己加锁（flock/记录锁） | 库内建（WAL 下多读一写） | 服务端调度，高并发强 |
| 网络访问 | 无 | 无（本地库，不是 C/S 架构） | 天生多客户端远程访问 |
| 典型场景 | 纯追加日志、裸数据流 | **单机结构化数据**（嵌入式设备 99% 的场景） | 云端多设备汇聚 |

**面试标准答案**（为什么嵌入式几乎都选 SQLite）：

1. **零配置零进程**：没有 server，没有 daemon，`sqlite3_open` 就能用。板子上少一个常驻进程就少一份内存、少一个崩溃点、少一套运维。
2. **单文件数据库**：整库就是一个文件，备份 = 拷文件（配合备份 API），迁移 = scp，符合嵌入式"简单可运维"哲学。
3. **事务与崩溃一致性是白送的**：自己写文件想做到"要么全写进去、要么完全没写"（掉电原子性），需要 journal/双缓冲 + fsync 时序控制，等于重新发明 SQLite 的日志系统，而且大概率发明错（第十章展开）。
4. **SQL 换来的开发效率**：按时间范围查、每小时统计 max/avg、删 30 天前的旧数据——用文件是几十行解析代码加全文件扫描，用 SQL 是一行语句加索引。
5. **公有领域授权（Public Domain）**：商用无任何许可证负担，这也是它出现在几乎所有手机、机顶盒、车机里的原因之一。

**反向追问：什么时候不用 SQLite？**
- 纯流水追加、只按行回放的日志（如 printf 调试日志）——文本文件 + logrotate 更轻（但要懂第十章的 O_APPEND 掉电语义）；
- 多台设备的数据要集中查询——那是云端 MySQL/TimescaleDB 的活，设备端 SQLite 只做**本地缓存与断网续传**（第十一章），两者是配合不是竞争；
- 高频裸采样（如 10kHz ADC 波形）——先写二进制环形文件，抽稀后的特征值再进 SQLite。

体积与内存：编译宏可裁剪代码体积（第十二章），运行内存通过 `sqlite3_soft_heap_limit64` 与 `PRAGMA cache_size` 控制。

---

## 二、环境准备与命令行速览

WSL2 下安装（开发库 + 命令行工具）：

```bash
sudo apt update
sudo apt install -y sqlite3 libsqlite3-dev && sqlite3 --version
```

命令行是调试利器——C 程序写的库，随时用 CLI 打开验证：

```bash
sqlite3 /tmp/temp.db     # 打开(不存在则创建)

sqlite> .headers on      -- 查询结果显示列名
sqlite> .mode column     -- 对齐输出
sqlite> .tables          -- 列出所有表
sqlite> .schema samples  -- 查看建表语句
sqlite> PRAGMA journal_mode;      -- 查看当前日志模式
sqlite> PRAGMA integrity_check;   -- 完整性检查, 期望输出 ok
sqlite> .quit
```

编译链接：PC 上 `gcc app.c -lsqlite3`；交叉编译见第十二章（amalgamation 单文件直接编进工程，不需要板子上预装任何东西）。

---

## 三、C API 完整教学

### 3.1 最小完整程序：先跑起来

```c
/* sqlite_hello.c —— SQLite C API 最小闭环:
 * 打开 → 建表 → 参数绑定插入 → 查询 → 释放
 * 编译: gcc -Wall -o sqlite_hello sqlite_hello.c -lsqlite3
 */
#include <sqlite3.h>
#include <stdio.h>
#include <time.h>

int main(void)
{
    sqlite3 *db = NULL;
    sqlite3_stmt *stmt = NULL;
    int rc;

    /* 1. 打开数据库: open_v2 比 open 多了 flags, 生产代码一律用 v2 */
    rc = sqlite3_open_v2("/tmp/hello.db", &db,
                         SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    if (rc != SQLITE_OK) {
        /* 注意: open 失败时 db 也可能非 NULL(用于取错误信息), 仍需 close */
        fprintf(stderr, "open: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return 1;
    }

    /* 2. 建表: DDL 无返回数据、无外部输入, 用 exec 最合适 */
    char *errmsg = NULL;
    rc = sqlite3_exec(db,
        "CREATE TABLE IF NOT EXISTS samples ("
        "  id   INTEGER PRIMARY KEY,"   /* rowid 别名, 自动分配 */
        "  ts   INTEGER NOT NULL,"      /* Unix 时间戳(秒) */
        "  temp REAL    NOT NULL);",
        NULL, NULL, &errmsg);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "create: %s\n", errmsg);
        sqlite3_free(errmsg);           /* exec 的错误串必须用 sqlite3_free 释放 */
        goto out;
    }

    /* 3. 插入: prepare → bind → step → finalize (带外部数据一律走这条路) */
    rc = sqlite3_prepare_v2(db,
        "INSERT INTO samples(ts, temp) VALUES(?1, ?2);", -1, &stmt, NULL);
    if (rc != SQLITE_OK) { fprintf(stderr, "prepare: %s\n", sqlite3_errmsg(db)); goto out; }

    sqlite3_bind_int64(stmt, 1, (sqlite3_int64)time(NULL)); /* 绑定序号从 1 开始! */
    sqlite3_bind_double(stmt, 2, 26.5);

    rc = sqlite3_step(stmt);            /* INSERT 执行成功返回 SQLITE_DONE */
    if (rc != SQLITE_DONE)
        fprintf(stderr, "step: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(stmt);             /* 释放语句对象 */
    stmt = NULL;

    /* 4. 查询: step 每返回一次 SQLITE_ROW 就是一行, 用 column 系列取列 */
    rc = sqlite3_prepare_v2(db,
        "SELECT id, ts, temp FROM samples ORDER BY id DESC LIMIT 5;",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) goto out;

    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        /* 取列序号从 0 开始! (bind 从 1, column 从 0, 经典易错点) */
        printf("id=%lld ts=%lld temp=%.1f\n",
               (long long)sqlite3_column_int64(stmt, 0),
               (long long)sqlite3_column_int64(stmt, 1),
               sqlite3_column_double(stmt, 2));
    }
    if (rc != SQLITE_DONE)              /* 正常遍历完返回 DONE, 否则出错 */
        fprintf(stderr, "select: %s\n", sqlite3_errmsg(db));

out:
    sqlite3_finalize(stmt);             /* finalize(NULL) 是无害的空操作 */
    sqlite3_close(db);                  /* 关闭前必须 finalize 掉所有语句 */
    return 0;
}
```

### 3.2 核心对象与生命周期

SQLite C API 只有两个核心对象：

```
sqlite3       —— 一条"数据库连接"(打开的库文件 + 事务状态 + 锁状态)
sqlite3_stmt  —— 一条"预编译语句"(SQL 编译成的字节码 + 绑定的参数 + 当前游标)

生命周期:
sqlite3_open_v2 ──────────────────────────────────────► sqlite3_close
        │                                                   ▲
        └─► sqlite3_prepare_v2 ─► bind ─► step(×N) ─┬─► finalize
                                    ▲               │
                                    └── reset ◄─────┘ (复用: 回到可执行状态)
```

`sqlite3_step` 是一个**状态机推进器**：对 SELECT，每调一次吐一行（`SQLITE_ROW`），吐完返回 `SQLITE_DONE`；对 INSERT/UPDATE/DELETE，调一次干完活直接 `SQLITE_DONE`。`sqlite3_reset` 让语句回到"可再次执行"状态但**保留绑定值**，`sqlite3_clear_bindings` 才清空绑定——循环复用时通常两个一起调。

常用 API 速查：

| 函数 | 作用 | 关键点 |
|------|------|--------|
| `sqlite3_open_v2(path, &db, flags, vfs)` | 打开连接 | flags 常用 `READWRITE\|CREATE`；只读用 `READONLY`；失败也要 close |
| `sqlite3_exec(db, sql, cb, arg, &err)` | 一步执行 | 适合 DDL/PRAGMA/无参数语句；err 用 `sqlite3_free` 释放 |
| `sqlite3_prepare_v2(db, sql, len, &stmt, tail)` | 编译 SQL | len 传 -1 表示读到 `\0`；tail 指向未编译的剩余 SQL |
| `sqlite3_bind_int64/double/text(...)` | 绑定参数 | **序号从 1 开始**；text 最后参数见 3.4 |
| `sqlite3_step(stmt)` | 执行/取下一行 | `SQLITE_ROW`=有一行数据，`SQLITE_DONE`=执行完 |
| `sqlite3_column_int64/double/text(stmt, i)` | 取当前行的列 | **序号从 0 开始**；text 返回的指针在下次 step/reset 后失效 |
| `sqlite3_reset` / `sqlite3_clear_bindings` | 复用语句 | reset 不清绑定值 |
| `sqlite3_finalize(stmt)` | 销毁语句 | close 前必须全部 finalize |
| `sqlite3_close(db)` | 关闭连接 | 有未 finalize 的语句时返回 `SQLITE_BUSY` |
| `sqlite3_errmsg(db)` | 最近错误描述 | 配合任何失败的返回码用 |
| `sqlite3_changes(db)` | 上条语句影响行数 | DELETE/UPDATE 后判断删/改了几行 |
| `sqlite3_last_insert_rowid(db)` | 刚插入行的 rowid | 断网续传里拿队列 id 用 |

### 3.3 错误码处理

返回码分三类，处理策略完全不同：

```c
rc = sqlite3_step(stmt);
switch (rc) {
case SQLITE_ROW:    /* 数据: 继续取列 */
case SQLITE_DONE:   /* 正常结束 */
    break;
case SQLITE_BUSY:   /* 别的连接持锁 —— 可重试(见第八章 busy_timeout) */
    break;
case SQLITE_CORRUPT:/* 库损坏 —— 走恢复流程(见第九章), 重试无意义 */
case SQLITE_FULL:   /* 磁盘满 —— 触发清理旧数据 */
case SQLITE_MISUSE: /* API 用法错误(如 finalize 后又 step) —— 修代码 */
default:
    fprintf(stderr, "step failed(%d): %s\n", rc, sqlite3_errmsg(db));
}
```

两个实用习惯：

```c
/* 1. 打开扩展错误码: SQLITE_IOERR 会细化成 SQLITE_IOERR_FSYNC 等, 定位 IO 问题快得多 */
sqlite3_extended_result_codes(db, 1);

/* 2. 封装一个必查宏, 让每个调用点都不漏检查 */
#define SQL_CHECK(db, rc, what) \
    do { if ((rc) != SQLITE_OK) { \
        fprintf(stderr, "%s:%d %s failed(%d): %s\n", \
                __FILE__, __LINE__, (what), (rc), sqlite3_errmsg(db)); \
    } } while (0)
```

### 3.4 为什么必须用参数绑定（面试高频）

新手最常写的错误代码：

```c
/* 错误示范: sprintf 拼 SQL */
char sql[256];
sprintf(sql, "INSERT INTO users(name) VALUES('%s');", name);
sqlite3_exec(db, sql, NULL, NULL, NULL);
```

三个致命问题：

1. **SQL 注入**。若 `name` 来自 MQTT 下行命令或网络输入，内容是 `x'); DROP TABLE users; --`，拼出来的 SQL 就变成两条语句，表被删掉。嵌入式设备接了云端命令通道后（MQTT 篇的 `cmd/` topic），**外部输入进 SQL 就是攻击面**，不是只有 Web 才有注入。
2. **正确性**。`name` 里哪怕只是合法地含一个单引号（`O'Brien`），拼接 SQL 就语法错误；浮点数经 `%f` 转字符串再被 SQLite 解析回浮点，还有精度损失。绑定是**二进制直达**，不经过文本层。
3. **性能**。`sqlite3_prepare_v2` 要把 SQL 编译成字节码（解析、查 schema、生成执行计划）。拼字符串意味着每条 INSERT 都重新编译；参数绑定让你**编译一次、绑定 N 次**，高频插入场景差一个量级（第五章有实测）。

`sqlite3_bind_text` 的最后一个参数是绑定值的内存管理约定，必须理解：

```c
/* SQLITE_STATIC:    承诺该指针在 step 完成前一直有效(常量串/长生命周期缓冲) */
sqlite3_bind_text(stmt, 1, "fixed", -1, SQLITE_STATIC);

/* SQLITE_TRANSIENT: 让 SQLite 立即拷贝一份(局部 buf、马上要复用的缓冲必须用它) */
char buf[64];
snprintf(buf, sizeof buf, "dev-%d", id);
sqlite3_bind_text(stmt, 1, buf, -1, SQLITE_TRANSIENT);
/* 用 STATIC 传局部数组 + 延迟 step ⇒ 悬空指针, 是隐蔽的经典 bug */
```

### 3.5 常见坑与排错表（C API）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| bind 后数据总落在错误的列 | 绑定序号从 1 开始、取列从 0 开始记混了 | 用命名参数 `?1 ?2` 或 `:name`（`sqlite3_bind_parameter_index` 反查） |
| `sqlite3_close` 返回 SQLITE_BUSY | 有语句没 finalize | 每个 prepare 配对 finalize；封装到结构体统一释放 |
| `column_text` 拿到的字符串变乱码 | 指针在下次 step/reset/finalize 后失效 | 立即 `strdup`/拷贝到自己的缓冲 |
| 偶发插入内容错乱 | `SQLITE_STATIC` 绑了局部/复用缓冲 | 换 `SQLITE_TRANSIENT` |
| exec 的 errmsg 内存泄漏 | 忘了 `sqlite3_free(errmsg)` | 出错分支统一释放 |
| 中文条件查不到数据 | 库内是 UTF-8，程序传了 GBK | 全链路统一 UTF-8（WSL2 默认即是） |
| `SQLITE_MISUSE(21)` | 对已 finalize 的 stmt 操作 / 跨线程乱用连接 | 检查对象生命周期；见第八章线程规则 |
| open 成功但第一条语句报 `unable to open database file` | 目录无写权限（要创建 journal/wal 临时文件） | 数据库**所在目录**也要可写 |

---

## 四、实战贯穿：温度采样数据库

本章把 `10_应用项目实战/01_temperature_monitor` 的采样数据落地成库，后续章节（事务、WAL、断网续传）都基于这套表结构。

### 4.1 建表与索引设计

```sql
-- schema.sql
PRAGMA journal_mode = WAL;          -- 第六章解释; 库级持久属性, 设一次即可
PRAGMA synchronous  = NORMAL;       -- 第七章解释; 连接级属性, 每次打开都要设

CREATE TABLE IF NOT EXISTS samples (
    id   INTEGER PRIMARY KEY,       -- rowid 的别名: 最快的主键, 自动分配递增
    ts   INTEGER NOT NULL,          -- Unix 时间戳(秒)。存整数, 不存字符串!
    ch   INTEGER NOT NULL DEFAULT 0,-- 通道号(多路传感器)
    temp REAL    NOT NULL
);
-- 所有查询/清理都按时间过滤 ⇒ ts 必须有索引, 否则全表扫描
CREATE INDEX IF NOT EXISTS idx_samples_ts ON samples(ts);

PRAGMA user_version = 1;            -- schema 版本号, 留给将来升级迁移用
```

设计要点（面试可展开）：

- **`INTEGER PRIMARY KEY` 就是 rowid**，B 树按它物理组织，插入/查找最快。**不要顺手加 `AUTOINCREMENT`**：它额外维护 `sqlite_sequence` 表保证 id 永不复用，多数场景是纯开销；只有"删除后的 id 绝不允许被新行复用"（如审计流水）才需要。
- **时间戳存 INTEGER（Unix 秒）**而不是 `'2026-07-26 10:00:00'` 字符串：8 字节 vs 19+ 字节，比较是整数比较，索引更小更快；显示时用 `datetime(ts,'unixepoch','localtime')` 转换。
- **`user_version`** 是库文件头里免费的 4 字节整数，程序启动时读它判断 schema 版本，低了就执行 `ALTER TABLE` 迁移——设备 OTA 升级后老库平滑演进的标准做法。

### 4.2 存储层封装（temp_store.c）

```c
/* temp_store.c —— 温度采样存储层
 * 编译: gcc -Wall -c temp_store.c
 * 设计: 打开时一次性 prepare 所有热点语句, 之后只 bind/step/reset (复用, 不重复编译)
 */
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    sqlite3      *db;
    sqlite3_stmt *st_insert;   /* 插入一条采样 */
    sqlite3_stmt *st_page;     /* 分页查询 */
    sqlite3_stmt *st_purge;    /* 分批清理旧数据 */
} temp_store;

static const char *SCHEMA =
    "CREATE TABLE IF NOT EXISTS samples("
    " id INTEGER PRIMARY KEY, ts INTEGER NOT NULL,"
    " ch INTEGER NOT NULL DEFAULT 0, temp REAL NOT NULL);"
    "CREATE INDEX IF NOT EXISTS idx_samples_ts ON samples(ts);";

int temp_store_open(temp_store *s, const char *path)
{
    memset(s, 0, sizeof *s);
    int rc = sqlite3_open_v2(path, &s->db,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    if (rc != SQLITE_OK) goto fail;

    sqlite3_extended_result_codes(s->db, 1);
    sqlite3_busy_timeout(s->db, 3000);              /* 第八章: 抢锁最多等 3s */

    /* journal_mode 持久, synchronous 不持久 —— 每次打开都设一遍最稳妥 */
    rc = sqlite3_exec(s->db,
        "PRAGMA journal_mode=WAL;"
        "PRAGMA synchronous=NORMAL;", NULL, NULL, NULL);
    if (rc != SQLITE_OK) goto fail;

    rc = sqlite3_exec(s->db, SCHEMA, NULL, NULL, NULL);
    if (rc != SQLITE_OK) goto fail;

    rc = sqlite3_prepare_v2(s->db,
        "INSERT INTO samples(ts,ch,temp) VALUES(?1,?2,?3);",
        -1, &s->st_insert, NULL);
    if (rc != SQLITE_OK) goto fail;

    /* 分页: seek 法(键集分页), 不用 OFFSET —— 理由见 4.3 */
    rc = sqlite3_prepare_v2(s->db,
        "SELECT id,ts,ch,temp FROM samples"
        " WHERE id < ?1 ORDER BY id DESC LIMIT ?2;",
        -1, &s->st_page, NULL);
    if (rc != SQLITE_OK) goto fail;

    /* 分批删: 一次最多删 500 行, 避免长事务长时间持写锁 —— 理由见 4.4 */
    rc = sqlite3_prepare_v2(s->db,
        "DELETE FROM samples WHERE id IN"
        " (SELECT id FROM samples WHERE ts < ?1 LIMIT 500);",
        -1, &s->st_purge, NULL);
    if (rc != SQLITE_OK) goto fail;
    return 0;

fail:
    fprintf(stderr, "temp_store_open: %s\n", sqlite3_errmsg(s->db));
    sqlite3_close(s->db);
    s->db = NULL;
    return -1;
}

/* 插入一条采样。返回 0 成功 */
int temp_store_insert(temp_store *s, long long ts, int ch, double temp)
{
    sqlite3_bind_int64 (s->st_insert, 1, ts);
    sqlite3_bind_int   (s->st_insert, 2, ch);
    sqlite3_bind_double(s->st_insert, 3, temp);
    int rc = sqlite3_step(s->st_insert);
    sqlite3_reset(s->st_insert);        /* 无论成败都要 reset 才能复用 */
    return rc == SQLITE_DONE ? 0 : -1;
}

/* 分页查询: 从 before_id 往前取 n 条(首页传 INT64_MAX)。
 * 回调逐行交给上层, 存储层不攒大数组 */
typedef void (*row_cb)(long long id, long long ts, int ch, double temp, void *arg);

int temp_store_page(temp_store *s, long long before_id, int n,
                    row_cb cb, void *arg)
{
    sqlite3_bind_int64(s->st_page, 1, before_id);
    sqlite3_bind_int  (s->st_page, 2, n);
    int rc;
    while ((rc = sqlite3_step(s->st_page)) == SQLITE_ROW) {
        cb(sqlite3_column_int64 (s->st_page, 0),
           sqlite3_column_int64 (s->st_page, 1),
           sqlite3_column_int   (s->st_page, 2),
           sqlite3_column_double(s->st_page, 3), arg);
    }
    sqlite3_reset(s->st_page);
    return rc == SQLITE_DONE ? 0 : -1;
}

/* 清理 cutoff_ts 之前的旧数据, 分批循环直到删完。返回总删除行数 */
long temp_store_purge(temp_store *s, long long cutoff_ts)
{
    long total = 0;
    for (;;) {
        sqlite3_bind_int64(s->st_purge, 1, cutoff_ts);
        int rc = sqlite3_step(s->st_purge);
        sqlite3_reset(s->st_purge);
        if (rc != SQLITE_DONE) return -1;
        int n = sqlite3_changes(s->db);   /* 本批实际删除行数 */
        total += n;
        if (n == 0) break;                /* 删完了 */
    }
    return total;
}

void temp_store_close(temp_store *s)
{
    sqlite3_finalize(s->st_insert);
    sqlite3_finalize(s->st_page);
    sqlite3_finalize(s->st_purge);
    sqlite3_close(s->db);
    memset(s, 0, sizeof *s);
}
```

### 4.3 分页为什么用 seek 法而不是 OFFSET

```sql
-- OFFSET 法(教科书写法, 大数据量下是性能陷阱):
SELECT * FROM samples ORDER BY id DESC LIMIT 20 OFFSET 100000;
-- SQLite 必须实际遍历并丢弃前 100000 行, 页码越深越慢, O(offset+limit)

-- seek 法(键集分页): 记住上一页最后一行的 id, 从那里继续
SELECT * FROM samples WHERE id < :last_id ORDER BY id DESC LIMIT 20;
-- 索引直接定位到 last_id, O(limit), 第 1 页和第 1 万页一样快
```

设备上翻历史曲线（串口屏/Web 后台）都是"下一页"式访问，seek 法天然契合；只有"随机跳到第 N 页"才必须 OFFSET，而这个需求嵌入式场景几乎不存在。

### 4.4 清理旧数据的三个细节

1. **分批删**（上面代码的 `LIMIT 500` 循环）：一条 `DELETE FROM samples WHERE ts < ?` 删几十万行会形成一个大事务——写锁持续数秒、WAL 暴涨、期间采样线程全部 `SQLITE_BUSY`。分批 + 每批间隙让出锁，写入线程几乎无感。
2. **删除不缩文件**：DELETE 只把页标成空闲（进 freelist）复用，文件大小不变。需要真正还给文件系统时用 `VACUUM;`（重建整库，耗时且要一倍临时空间，放在凌晨维护窗口做），或建库时 `PRAGMA auto_vacuum=INCREMENTAL` + 定期 `PRAGMA incremental_vacuum(N)`。
3. **靠保留策略而不是磁盘满兜底**：每天定时删 30 天前数据，别等 `SQLITE_FULL` 才被动清理——磁盘满时连删除都可能失败（journal 没地方写）。

### 4.5 统计查询

```sql
-- 最近 24 小时, 每小时的样本数/最低/最高/平均温度(走 idx_samples_ts 索引过滤)
SELECT strftime('%Y-%m-%d %H:00', ts, 'unixepoch', 'localtime') AS hour,
       COUNT(*)             AS n,
       ROUND(MIN(temp), 1)  AS t_min,
       ROUND(MAX(temp), 1)  AS t_max,
       ROUND(AVG(temp), 2)  AS t_avg
FROM samples
WHERE ts >= strftime('%s', 'now', '-1 day')
GROUP BY hour
ORDER BY hour;
```

验证索引是否生效用 `EXPLAIN QUERY PLAN`：

```
sqlite> EXPLAIN QUERY PLAN SELECT * FROM samples WHERE ts >= 1753500000;
QUERY PLAN
`--SEARCH samples USING INDEX idx_samples_ts (ts>?)   ← SEARCH+索引名 = 走索引
-- 若显示 SCAN samples 则是全表扫描, 该加索引了
```

### 4.6 常见坑与排错表（表设计与查询）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 数据量到几十万后按时间查询明显变慢 | ts 无索引，全表扫描 | `EXPLAIN QUERY PLAN` 验证；补 `CREATE INDEX` |
| 删了一半数据文件一点没小 | DELETE 只回收页不缩文件 | 需要时 `VACUUM` 或 incremental_vacuum |
| 深页码翻页越来越慢 | `LIMIT/OFFSET` 线性丢弃 | 改 seek 分页（WHERE id < last_id） |
| 大批量 DELETE 期间插入全失败 | 长事务持写锁 | 分批删（LIMIT + 循环）+ busy_timeout |
| 按日统计结果差 8 小时 | strftime 默认 UTC | 加 `'localtime'` 修饰符 |
| id 出现跳号 | 正常现象（回滚/复用策略） | 业务不要假设 id 连续；需要序号自己维护 seq |
| 插入浮点后查出来多了小数尾巴 | 二进制浮点固有精度 | 显示层 ROUND；或存放大 100 倍的整数（centi-degree） |

---

## 五、事务与性能

### 5.1 逐条插入为什么慢出一个数量级（面试高频）

SQLite 默认**自动提交**：没有显式 `BEGIN` 时，每条 INSERT 都是一个独立事务。而一个持久事务的提交在 `journal=DELETE, synchronous=FULL` 下至少要 **2 次 fsync**（journal 一次、主库一次）。fsync 是真实等待磁盘落盘的操作：

```
每秒最大事务数 ≈ 1 / (2 × fsync 耗时)
机械盘 fsync ≈ 10ms   ⇒ 约 50 事务/s
SD/eMMC     ≈ 2~10ms  ⇒ 约 50~250 事务/s
NVMe SSD    ≈ 0.1~1ms ⇒ 数百~数千事务/s
```

**瓶颈是 fsync 次数，不是数据量。** 把 1 万条 INSERT 包进一个事务，就是 1 万条共享 2 次 fsync，吞吐立刻提升 2~3 个数量级。

### 5.2 基准测试程序

```c
/* bench_insert.c —— 三种插入方式的吞吐对比
 * 编译: gcc -O2 -Wall -o bench_insert bench_insert.c -lsqlite3
 * 运行: ./bench_insert /tmp/bench.db 10000
 */
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double now_sec(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

/* mode 0: 逐条自动提交   mode 1: 单事务批量   mode 2: 单事务+复用 stmt */
static void bench(sqlite3 *db, int n, int mode, const char *name)
{
    sqlite3_exec(db, "DELETE FROM t;", NULL, NULL, NULL);
    double t0 = now_sec();

    if (mode >= 1) sqlite3_exec(db, "BEGIN;", NULL, NULL, NULL);

    if (mode == 2) {                      /* prepare 一次, 循环内只 bind/step/reset */
        sqlite3_stmt *st;
        sqlite3_prepare_v2(db, "INSERT INTO t(ts,v) VALUES(?1,?2);", -1, &st, NULL);
        for (int i = 0; i < n; i++) {
            sqlite3_bind_int64(st, 1, i);
            sqlite3_bind_double(st, 2, i * 0.5);
            sqlite3_step(st);
            sqlite3_reset(st);
        }
        sqlite3_finalize(st);
    } else {                              /* 每条都重新拼 SQL + 重新编译 */
        char sql[128];
        for (int i = 0; i < n; i++) {
            snprintf(sql, sizeof sql,
                     "INSERT INTO t(ts,v) VALUES(%d,%f);", i, i * 0.5);
            sqlite3_exec(db, sql, NULL, NULL, NULL);
        }
    }

    if (mode >= 1) sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);

    double dt = now_sec() - t0;
    printf("%-28s %6d 条  %8.3f s  %10.0f 条/s\n", name, n, dt, n / dt);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "/tmp/bench.db";
    int n = argc > 2 ? atoi(argv[2]) : 10000;

    sqlite3 *db;
    sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    sqlite3_exec(db,
        "PRAGMA journal_mode=DELETE; PRAGMA synchronous=FULL;"
        "CREATE TABLE IF NOT EXISTS t(id INTEGER PRIMARY KEY, ts INT, v REAL);",
        NULL, NULL, NULL);

    bench(db, n, 0, "逐条自动提交(FULL)");
    bench(db, n, 1, "单事务批量");
    bench(db, n, 2, "单事务+复用stmt");
    sqlite3_close(db);
    return 0;
}
```

实测参考（**量级是重点，绝对值随硬件浮动**）：

| 方式（1 万条 INSERT） | WSL2 / NVMe | aarch64 板 / eMMC | 结论 |
|------|------|------|------|
| 逐条自动提交，DELETE+FULL | ≈ 11 s（900 条/s） | ≈ 80 s（125 条/s） | 每条 2 次 fsync，被磁盘拖死 |
| 逐条自动提交，WAL+NORMAL | ≈ 1.5 s（6千/s） | ≈ 9 s（1.1千/s） | WAL 减少 fsync（见第六章） |
| 单事务批量（exec 拼 SQL） | ≈ 0.35 s（2.9万/s） | ≈ 1.6 s（6千/s） | fsync 只剩 2 次，剩下是 SQL 编译开销 |
| 单事务 + 复用 stmt | ≈ 0.06 s（17万/s） | ≈ 0.4 s（2.5万/s） | 编译开销也消掉，纯 B 树插入 |

**面试标准表述**：逐条插入慢是因为每条一个事务、每个事务两次 fsync，受磁盘 fsync 延迟硬上限约束；批量事务把 N 条的 fsync 摊薄成 2 次，再配合 prepared statement 复用消掉重复编译，总提升 2~3 个数量级。

### 5.3 工程上的批量策略

采样是持续到来的，不能无限攒批（掉电丢一批）。通用做法是**按条数与时间双阈值刷批**：

```c
/* 攒批提交: 满 64 条 或 距上次提交超 2s, 先到者触发 COMMIT */
#define BATCH_MAX_ROWS 64
#define BATCH_MAX_MS   2000
/* 伪代码骨架:
 *   if (!in_txn) { exec("BEGIN"); in_txn = 1; t_begin = now; }
 *   bind/step/reset(insert_stmt);
 *   if (++pending >= BATCH_MAX_ROWS || now - t_begin > BATCH_MAX_MS) {
 *       exec("COMMIT"); in_txn = 0; pending = 0;
 *   }
 * 掉电最多丢一批(64 条/2 秒) —— 这是性能与丢数据量的显式权衡, 参数按业务定 */
```

### 5.4 常见坑与排错表（事务与性能）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 插入吞吐只有几十条/s | 逐条自动提交 + 磁盘 fsync 慢 | 批量事务；WAL+NORMAL |
| 用了 BEGIN 还是慢 | 循环里每条都 prepare | prepare 一次，循环内 bind/step/reset |
| COMMIT 偶发失败后数据全没了 | BEGIN 后出错没处理，后续语句都在废事务里 | COMMIT 失败要 ROLLBACK 并重做该批 |
| 长时间运行后内存缓慢上涨 | 语句 prepare 了不 finalize（每次都新 prepare） | 热点语句常驻复用；或用 `sqlite3_prepare_v3`+`SQLITE_PREPARE_PERSISTENT` |
| 攒批期间程序被 kill，丢了整批 | 批量窗口过大 | 缩小双阈值；关键数据（报警）单独立即提交 |
| `cannot start a transaction within a transaction` | BEGIN 嵌套 | 用 in_txn 标志管理状态；或 SAVEPOINT 实现嵌套 |

---

## 六、WAL 模式 vs 回滚日志

### 6.1 两种日志的原理（面试高频）

SQLite 保证原子提交的手段是**先写日志**，两种模式方向相反：

```
rollback journal (journal_mode=DELETE, 默认):
  ┌─ 1. 把即将修改的页的【旧内容】拷到 xxx.db-journal, fsync
  ├─ 2. 直接改主库 xxx.db 的页
  ├─ 3. fsync 主库
  └─ 4. 删除 journal  ← 删除这一刻 = 提交点
  崩溃恢复: 发现 journal 存在 ⇒ 用旧页写回主库 ⇒ 回滚(UNDO 日志)

WAL (journal_mode=WAL):
  ┌─ 1. 把修改后的【新页】追加写到 xxx.db-wal
  └─ 2. 在 wal 末尾写 commit 记录  ← 这一刻 = 提交点(主库文件根本没动!)
  读取: 先查 wal 里有没有该页的新版本, 没有才读主库(借助 -shm 共享内存索引)
  checkpoint: 把 wal 里的页批量合并回主库, 之后 wal 可复用/截断(REDO 日志)
```

由此推出所有行为差异：

| 维度 | rollback journal | WAL |
|------|------|------|
| 提交时写哪 | 改主库本体（改前备份旧页） | 只追加 wal，主库不动 |
| 写入方式 | 随机写主库 | **顺序追加**（对 flash/SD 更友好） |
| 读写并发 | 写者独占，**写时读者全被挡**（反之亦然） | **读写互不阻塞**：读者看提交快照，写者继续追加 |
| 写写并发 | 都是单写者，第二个写者 SQLITE_BUSY | 同左（WAL 不解决多写） |
| 每次提交 fsync | 2 次（journal+主库） | ~1 次（仅 wal；NORMAL 下更少，见第七章） |
| 附属文件 | `-journal`（提交后即删） | `-wal` + `-shm` 常驻 |
| 限制 | — | 需要共享内存 ⇒ **所有访问进程必须同机，网络文件系统(NFS)不可用** |

### 6.2 checkpoint：WAL 的另一半

wal 文件只增不减，直到 checkpoint 把页搬回主库。默认 `wal_autocheckpoint=1000`（wal 超 1000 页≈4MB 时，提交者顺手做 PASSIVE checkpoint）。

```c
/* 手动 checkpoint 的四种模式 */
int nLog, nCkpt;
sqlite3_wal_checkpoint_v2(db, NULL, SQLITE_CHECKPOINT_TRUNCATE, &nLog, &nCkpt);
/* PASSIVE : 能搬多少搬多少, 不等任何人 —— 后台闲时用
 * FULL    : 等当前读者结束, 保证 wal 全部搬完
 * RESTART : FULL + 保证下个写者从 wal 头部重写
 * TRUNCATE: RESTART + 把 wal 文件截断为 0 —— 控制 wal 体积用 */
```

**关键陷阱**：长事务读者会卡住 checkpoint（它还需要 wal 里的旧快照），wal 于是越长越大。设备端读操作要短平快，别开着游标睡大觉。

### 6.3 选型结论

| 场景 | 选择 | 理由 |
|------|------|------|
| 嵌入式默认（采样写入 + 界面/上传读取） | **WAL + synchronous=NORMAL** | 读写不互挡；提交只追加+少 fsync，快且掉电不坏库 |
| 库放在 NFS/网络盘 | DELETE | WAL 的 shm 依赖同机 mmap，网络文件系统语义不满足 |
| 几乎只读、极偶尔写 | DELETE 也可 | WAL 优势用不上，还省 -wal/-shm 两个文件 |
| 只读介质/只读挂载 | 只读打开即可 | `SQLITE_OPEN_READONLY`，注意 WAL 库需先 checkpoint 干净 |

切换命令：`PRAGMA journal_mode=WAL;`——**它是库文件的持久属性**（写进文件头），设置一次以后每次打开都是 WAL；而 `synchronous` 是连接属性，每次打开都要重设。

### 6.4 常见坑与排错表（WAL）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| -wal 文件涨到几百 MB | 长读事务卡住 checkpoint / 自动 checkpoint 被关 | 缩短读事务；定期 `TRUNCATE` checkpoint |
| 用 cp 备份的库缺最新数据 | 只拷了 .db 没拷 -wal | 用备份 API / `VACUUM INTO`（第九章），别裸 cp |
| NFS 上开 WAL 各种 IOERR/损坏 | shm 需要同机共享内存 | 网络盘退回 DELETE 模式 |
| `PRAGMA journal_mode=WAL` 返回还是 delete | 有其他连接持锁 / 文件系统不支持 | 独占时设置；检查返回值确认生效 |
| 掉电重启后多了 -wal 文件，担心是残留 | 正常：未 checkpoint 的已提交数据在 wal 里 | **千万别删！** 打开库会自动恢复合并 |
| 只读方式打不开 WAL 库 | 恢复 wal 需要写 shm | 先在可写环境 checkpoint 后再只读部署；或 immutable 参数（确保无写者） |

---

## 七、synchronous 级别与掉电安全权衡

### 7.1 四个级别的精确语义（面试高频）

`PRAGMA synchronous` 控制 SQLite 在提交路径上调 fsync 的频度：

| 级别 | fsync 策略 | 进程崩溃(kill -9) | OS 崩溃/掉电（DELETE 模式） | OS 崩溃/掉电（WAL 模式） |
|------|------|------|------|------|
| OFF (0) | 从不主动 fsync，交给 OS 何时刷 | **安全**（数据已在内核页缓存，SQLite 逻辑一致） | **可能损坏库** | 可能丢近期事务；**checkpoint 中掉电可能损坏库** |
| NORMAL (1) | 关键时刻 fsync（WAL：checkpoint 时；提交时不 fsync） | 安全 | 理论上极小概率损坏 | **不损坏**；最近的已提交事务可能丢（回滚到上个 checkpoint 后状态） |
| FULL (2)（DELETE 模式默认） | 每次提交都 fsync | 安全 | 安全且持久 | 安全且持久（每次 COMMIT fsync wal） |
| EXTRA (3) | FULL 基础上，DELETE 模式下删 journal 后还 fsync 目录 | 安全 | 最保险 | 同 FULL |

必须分清两个概念——**这是面试区分度所在**：

- **一致性/完整性（不坏库）**：掉电后库能打开、integrity_check 通过、数据是某个完整事务边界的状态；
- **持久性（不丢数据）**：`COMMIT` 返回成功的事务，掉电后一定还在。

`WAL + NORMAL` 牺牲的**只是持久性**（最后几个事务可能丢），**换来的是提交路径几乎不用 fsync**；库本身绝不因掉电损坏。对温度采样这类数据，"掉电丢最近几秒的样本"完全可接受，所以：

> **嵌入式推荐配置：`journal_mode=WAL` + `synchronous=NORMAL`。**
> 真正不能丢的单条数据（如计费记录、报警事件），在该条提交后手动补一刀：临时 `PRAGMA synchronous=FULL` 提交，或提交后调 `sqlite3_wal_checkpoint_v2(FULL)` 强制落盘。

### 7.2 一个必须知道的坑：synchronous=OFF 不等于"仅进程崩溃安全"的自由午餐

`OFF` 快得惊人（提交纯内存速度），常被拿来做"反正掉电概率低"的赌博。但注意表格里：**DELETE 模式 + OFF 掉电可能直接坏库**（journal 和主库的落盘顺序失去保证，恢复时可能用错误数据回滚）。设备产品线上千台跑几年，"极小概率"就是必然事件。OFF 只适合可再生数据（如可重建的缓存库）。

### 7.3 掉电测试怎么做

代码写完不算完，掉电安全要靠**暴力测试**验证（对齐《00_环境与测试指南/WSL与虚拟机测试指南.md》的思路：WSL2 里先仿真，板子上再实测）：

```bash
# 板子上: 循环插入的测试程序跑着, 物理拔电 50 次, 每次上电后:
sqlite3 /data/temp.db "PRAGMA integrity_check;"   # 必须输出 ok
sqlite3 /data/temp.db "SELECT COUNT(*), MAX(ts) FROM samples;"  # 数据是否停在事务边界

# WSL2/虚拟机里没法拔电, 用 kill -9 验证"进程崩溃"级别:
while true; do ./sampler & sleep $((RANDOM % 5)); kill -9 $!; \
  sqlite3 /tmp/temp.db "PRAGMA integrity_check;" | grep -q ok || break; done
# 注意: kill -9 测不出 fsync 层的问题(页缓存还在), 只能测逻辑一致性;
# 真掉电/断电测试无法被进程级测试替代 —— 面试可以主动讲这个区别
```

### 7.4 常见坑与排错表（synchronous）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 设了 NORMAL 重启后又变 FULL | synchronous 是连接属性不持久 | 每次 open 后都执行 PRAGMA |
| WAL+NORMAL 掉电丢了几秒数据，被当成 bug | 这是 NORMAL 的定义（丢持久性不丢一致性） | 关键数据单独 FULL 提交；向产品侧讲清权衡 |
| 掉电后库损坏（明明用了 FULL） | 存储设备写缓存对 fsync 撒谎 / SD 卡断电损坏 FTL | 选带掉电保护的工业级 eMMC/SD；驱动关写缓存 |
| OFF 模式压测很好看，量产偶发坏库 | OFF 掉电本就可能坏库 | 只对可重建数据用 OFF |
| 每次提交 20ms+，吞吐上不去 | FULL + 慢介质 | 评估改 WAL+NORMAL；或批量事务摊薄 |

---

## 八、多线程使用

### 8.1 threading mode：三种线程模式

| 模式 | 编译宏 | 含义 |
|------|--------|------|
| single-thread | `SQLITE_THREADSAFE=0` | 库内部完全不加锁，**任何** API 都不能并发调 |
| multi-thread | `SQLITE_THREADSAFE=2` | 库全局结构有锁，但**一条连接同一时刻只能被一个线程用** |
| serialized（默认） | `SQLITE_THREADSAFE=1` | 连接内部也加锁，多线程可安全共用同一连接（串行化） |

Ubuntu/Debian 的 libsqlite3 默认 serialized，可运行期确认与调整：

```c
printf("threadsafe=%d\n", sqlite3_threadsafe());  /* 0 表示编译期就没开锁 */

/* open 时也可按连接指定: */
sqlite3_open_v2(path, &db,
    SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE |
    SQLITE_OPEN_NOMUTEX,      /* 该连接按 multi-thread 处理(自己保证不跨线程并发) */
    NULL);
/* SQLITE_OPEN_FULLMUTEX 则强制 serialized */
```

**工程建议：每个线程一条自己的连接。** serialized 虽然"安全"，但共享连接意味着共享事务状态——A 线程 BEGIN 了一半，B 线程的 INSERT 会莫名进入 A 的事务。每线程一连接 + WAL 模式，读写线程互不阻塞，事务边界清晰，是最不容易出诡异 bug 的结构。（这与 MQTT 篇 6.2 的单线程 epoll 架构不冲突：sqlite 操作快，直接在主循环做即可；只有 VACUUM 等慢操作才值得挪去工作线程。）

### 8.2 SQLITE_BUSY 与 busy_timeout（面试高频）

即使 WAL 也只允许**一个写者**。第二个写者抢锁失败得到 `SQLITE_BUSY`。默认行为是**立即返回**，所以标配是设置忙等待：

```c
sqlite3_busy_timeout(db, 3000);   /* 抢不到锁时内部自动重试, 最多等 3000ms */
/* 等价 PRAGMA busy_timeout=3000; 本质是注册了一个默认 busy handler */
```

但 busy_timeout **救不了这个死锁场景**（面试高频追问点）：

```
连接 A: BEGIN;(默认 DEFERRED, 先不拿锁) SELECT...(拿到读锁) → UPDATE...(要升级写锁)
连接 B: 同时已持有写锁未提交
⇒ A 的升级请求直接返回 SQLITE_BUSY, busy handler 根本不被调用!
   因为等下去可能死锁(B 可能也在等 A 的读锁释放), SQLite 选择立刻报错
```

**解法**：写事务开头就声明写意图，用 `BEGIN IMMEDIATE`：

```c
/* 正确的写事务模板: IMMEDIATE 在 BEGIN 时就抢写锁,
 * 抢不到会走 busy_timeout 等待, 拿到后事务内不存在锁升级, 不会中途 BUSY */
int rc = sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL);
if (rc == SQLITE_BUSY) {
    /* 等了 3s 还拿不到: 记录日志, 本批数据留待下轮 —— 别在这死循环 */
    return -1;
}
/* ... 批量 bind/step ... */
rc = sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
if (rc != SQLITE_OK) sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
```

`SQLITE_BUSY` vs `SQLITE_LOCKED`：BUSY 是**跨连接**（多为跨进程/跨线程各自连接）的文件级锁冲突，可等待重试；LOCKED 是同一连接（或共享缓存）内部的表锁冲突，重试通常无意义，得改代码逻辑。

### 8.3 常见坑与排错表（多线程）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 偶发 `database is locked` | 没设 busy_timeout | 每条连接 open 后设 3~5s |
| 设了 busy_timeout 还是立刻 BUSY | DEFERRED 事务中途锁升级（死锁保护） | 写事务一律 `BEGIN IMMEDIATE` |
| 一个线程的查询混进了别的线程的事务 | 多线程共享一条连接 | 每线程一条连接 |
| 崩溃在 sqlite 内部，栈里两个线程同一 stmt | stmt 跨线程并发使用（任何模式都不允许） | stmt 归属创建它的线程 |
| 写吞吐随线程数增加不升反降 | 多写者排队 + 锁竞争（SQLite 单写者） | 汇聚到单一写线程（队列喂给它） |
| 进程 fork 后子进程操作库出错 | 连接不能跨 fork 使用 | 子进程重新 open |

---

## 九、维护与可靠性

### 9.1 完整性检查

```bash
sqlite3 temp.db "PRAGMA integrity_check;"   # 全面检查, 输出 ok 或错误列表
sqlite3 temp.db "PRAGMA quick_check;"       # 快速版(跳过索引与内容一致性核对)
```

设备端策略：**启动时跑一次 `quick_check`**（大库 integrity_check 可能秒级到分钟级，quick_check 便宜得多），失败进入恢复流程；`integrity_check` 放到维护窗口或收到告警后手动触发。

### 9.2 在线备份 API：为什么不能直接 cp

正在被写入的库直接 `cp`，拷出来的可能是**页级撕裂**的混合状态（前半文件是旧版本、后半是新版本），WAL 模式还会漏掉 -wal 里未 checkpoint 的数据。正确姿势是备份 API——它按页拷贝且感知锁与写入：

```c
/* db_backup.c —— 在线热备份: 源库正常读写的同时安全拷出快照
 * 编译: gcc -Wall -o db_backup db_backup.c -lsqlite3
 * 用法: ./db_backup 源.db 目标.db
 */
#include <sqlite3.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "用法: %s <src> <dst>\n", argv[0]); return 1; }

    sqlite3 *src = NULL, *dst = NULL;
    int rc = -1;

    if (sqlite3_open_v2(argv[1], &src, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK ||
        sqlite3_open_v2(argv[2], &dst,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL) != SQLITE_OK) {
        fprintf(stderr, "open 失败\n");
        goto out;
    }

    sqlite3_backup *bk = sqlite3_backup_init(dst, "main", src, "main");
    if (!bk) { fprintf(stderr, "backup_init: %s\n", sqlite3_errmsg(dst)); goto out; }

    do {
        rc = sqlite3_backup_step(bk, 100);      /* 每次拷 100 页, 中间让出锁 */
        if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED)
            usleep(50 * 1000);                  /* 源库正忙, 歇 50ms 再试 */
        /* 若源库在备份期间被写, backup 会自动从头重拷, 保证快照一致性 */
    } while (rc == SQLITE_OK || rc == SQLITE_BUSY || rc == SQLITE_LOCKED);

    sqlite3_backup_finish(bk);
    rc = sqlite3_errcode(dst);                  /* 最终成败以目标连接错误码为准 */
    printf("backup %s\n", rc == SQLITE_OK ? "完成" : "失败");
out:
    sqlite3_close(src);
    sqlite3_close(dst);
    return rc == SQLITE_OK ? 0 : 1;
}
```

更简的离线快照（3.27+）：`VACUUM INTO '/data/backup/temp-20260726.db';`——顺便完成碎片整理，适合定时任务。

### 9.3 损坏是怎么发生的（预防清单）

SQLite 官方 howtocorrupt 文档的嵌入式高发项：

1. **删除"热"日志文件**：崩溃后重启脚本"清理临时文件"把 `-journal`/`-wal` 删了——它们正是恢复依据，删掉等于亲手损坏数据库。**任何清理脚本都不得碰 `*.db-journal` / `*.db-wal` / `*.db-shm`**。
2. **写入过程中裸 cp / rsync**：见 9.2。
3. **存储设备对 fsync 撒谎**：便宜 SD 卡/U 盘声称落盘实际在缓存，掉电即坏。工业产品选带掉电保护的 eMMC，或至少实测（7.3 的拔电测试）。
4. **NFS 等锁语义不完整的文件系统**：锁失效 ⇒ 两个写者同时改库。库文件放本地文件系统。
5. **多个进程用不同方式访问**：一个进程正常打开，另一个绕过 SQLite 直接 write 文件；或容器内外通过不同挂载路径同时写。
6. **文件描述符串号**：close 掉库的 fd 后又被 `open` 复用，野指针写到库文件——应用自身内存/fd 纪律问题。

### 9.4 损坏后的恢复策略

```bash
# 1. 尽量导出还能读的数据(.recover 是 3.29+ 专用恢复命令, 比 .dump 更能抢救)
sqlite3 broken.db ".recover" | sqlite3 rebuilt.db

# 2. 老版本 CLI 用 .dump(遇损坏页会中断, 抢救能力弱一些)
sqlite3 broken.db ".dump" | sqlite3 rebuilt.db
```

设备端自动恢复流程（写进启动脚本/看门狗逻辑）：

```
启动 → quick_check 通过? ── 是 → 正常运行
        │否
        ├→ 有最近备份? ── 是 → 备份顶上, 损坏库改名留证(broken-时间戳.db)
        │否
        └→ .recover 到新库 → 成功则用之; 失败则重建空库
            (采样类数据: 丢历史可接受, 服务必须起来 —— 可用性优先于旧数据)
```

### 9.5 常见坑与排错表（维护）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 重启后报 `database disk image is malformed` | 热 journal 被清理脚本删了 / 介质掉电撒谎 | 清理脚本加白名单；换可靠介质；走恢复流程 |
| cp 出来的备份打不开或缺数据 | 写入中裸拷贝 / 漏 -wal | 备份 API 或 VACUUM INTO |
| 备份程序一直循环不结束 | 源库持续高频写，backup 反复重拷 | 写入低峰期备份；或加大 step 页数 |
| integrity_check 卡住设备几十秒 | 大库全量检查很贵 | 启动用 quick_check；全量检查放维护窗口 |
| 库文件比数据本身大很多 | 大量删除后的空闲页 | VACUUM / auto_vacuum（4.4） |
| 两个容器同时写一个挂载卷里的库偶发坏 | 跨挂载锁语义不可靠 | 单写者架构：一个进程管库，其他进程走 IPC |

---

## 十、通用掉电安全篇（不只 SQLite）

SQLite 已把这些做对了，但你自己写配置文件、日志文件时必须亲手处理。这也是 `linux_system_programming.md` 文件 IO 章之后最重要的进阶课。

### 10.1 write() 成功 ≠ 数据落盘（面试高频)

```
用户缓冲区 ──write()──► 内核页缓存(page cache) ──内核回写──► 磁盘缓存 ──► 介质
              ▲                    ▲                            ▲
        write 返回成功        默认几秒~几十秒后才刷         fsync 才要求刷到这里
```

`write()` 返回成功只表示数据进了**内核页缓存**。此刻掉电，数据没了；进程崩溃（kill -9）则**不丢**——页缓存属于内核，不随进程死亡消失。这个区别（7.3 里 kill 测试测不出掉电问题）就是根因。

```c
/* 三种把数据真正推向磁盘的方式 */
fsync(fd);      /* 刷该文件的数据 + 元数据(大小/mtime等), 阻塞到设备确认 */
fdatasync(fd);  /* 只刷数据 + "读回数据所必需"的元数据(如文件大小);
                   不刷 mtime 之类 ⇒ 常比 fsync 少一次日志写, 高频日志场景选它 */
open(path, O_WRONLY | O_SYNC);  /* 每次 write 隐含同步, 等价 write+fsync, 一般太慢 */

/* fsync 也会失败(EIO: 底层写错误), 必须检查返回值 —— 忽略它 = 假装数据安全 */
if (fsync(fd) < 0) { perror("fsync"); /* 上报/重试/降级, 不能当没发生 */ }
```

### 10.2 目录也要 fsync

创建新文件后，**文件名→inode 的目录项**存在目录文件里，它也在页缓存里。只 fsync 文件本身，掉电后可能出现"数据都落盘了，但目录里没有这个文件名"的诡异状态：

```c
/* 让"新文件的存在"这件事本身持久化 */
int dfd = open("/data/cfg", O_RDONLY | O_DIRECTORY);
if (dfd >= 0) {
    fsync(dfd);     /* 刷目录项(创建/rename/unlink 都属于目录内容的修改) */
    close(dfd);
}
```

### 10.3 配置写入的标准姿势：临时文件 + fsync + 原子 rename（面试高频）

直接 `open(cfg, O_TRUNC) + write` 改配置的致命窗口：truncate 之后、write 完成之前掉电 ⇒ **配置文件变成空文件或半个文件**，设备下次启动起不来。正确模式：

```c
/* atomic_save.c —— 原子写配置: 任何时刻掉电, path 上要么是完整旧版, 要么是完整新版
 * 这正是 10_inotify_config 篇里"编辑器原子替换"的写入方实现:
 * rename 会让监听目录的 inotify 收到 IN_MOVED_TO —— 两篇在此闭环
 */
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int save_file_atomic(const char *path, const void *data, size_t len)
{
    char tmp[512], dir[512];
    snprintf(tmp, sizeof tmp, "%s.tmp.XXXXXX", path);

    /* 1. 同目录建临时文件(必须同目录: rename 跨文件系统不原子且会失败) */
    int fd = mkstemp(tmp);
    if (fd < 0) { perror("mkstemp"); return -1; }

    /* 2. 写全部内容(处理短写) */
    const char *p = data;
    size_t left = len;
    while (left > 0) {
        ssize_t n = write(fd, p, left);
        if (n < 0) { perror("write"); goto fail; }
        p += n; left -= (size_t)n;
    }

    /* 3. fsync 临时文件 —— 没有这步, rename 可能先于数据落盘被持久化,
     *    掉电后 path 指向一个"空壳"新文件(名字换了, 内容没到) —— 最隐蔽的坑 */
    if (fsync(fd) < 0) { perror("fsync"); goto fail; }
    close(fd);

    /* 4. 原子替换: rename 在同一文件系统内是原子操作,
     *    读者(以及 inotify 监听者)看到的只会是完整旧文件或完整新文件 */
    if (rename(tmp, path) < 0) { perror("rename"); unlink(tmp); return -1; }

    /* 5. fsync 目录, 把"替换"这个事实也钉进磁盘 */
    snprintf(dir, sizeof dir, "%s", path);
    int dfd = open(dirname(dir), O_RDONLY | O_DIRECTORY);
    if (dfd >= 0) { fsync(dfd); close(dfd); }
    return 0;

fail:
    close(fd);
    unlink(tmp);
    return -1;
}
```

五步缺一不可，面试时能按"少了哪步、掉电后是什么现场"逐条讲清就是加分项：

| 少了哪步 | 掉电现场 |
|------|------|
| 不用临时文件（直接 O_TRUNC 原文件） | 空文件/半文件，旧版也没了 |
| 不 fsync 临时文件就 rename | rename 先持久化 ⇒ 新名字指向没内容的文件（旧版也没了，最坑） |
| rename 换成 unlink+link/两次拷贝 | 存在"文件不存在"的时间窗口 |
| 不 fsync 目录 | 重启后可能还是旧文件（业务已确认"保存成功"，实际没成） |

### 10.4 O_APPEND 日志的掉电语义

追加日志（报警记录、审计流水）用 `open(path, O_WRONLY|O_APPEND|O_CREAT, 0644)`：

- `O_APPEND` 保证**定位到文件尾 + 写入**是原子的（多进程/多线程同写一个日志文件不会互相覆盖偏移）——这是对**并发**的保证；
- 但对**掉电**没有承诺：最后一条记录可能只落了一半（甚至在某些文件系统上表现为一段补零的块）。ext4 默认 `data=ordered` 保证你不会读到别人文件的旧数据（垃圾），但**半条记录是正常预期**。

因此追加日志的掉电协议是**写入端自描述 + 恢复端截尾**：

```c
/* 方案A(文本日志): 每条以 '\n' 结尾。恢复时从尾部找最后一个 '\n',
 *   其后的残缺部分 truncate 掉 —— syslog/大多数日志系统都是这个语义 */

/* 方案B(二进制记录): 每条 = [长度][载荷][CRC32]。
 *   恢复时顺序扫描, CRC 不对的那条即掉电断点, 从那截断 */

/* 刷盘节奏: 每条 fdatasync 则回到"每秒几十条"的 fsync 天花板(5.1 节);
 * 工程折中: 普通日志攒批/定时刷, 报警等关键条目单独立即 fdatasync */
```

对照一下就能看懂 SQLite：rollback journal/WAL 本质就是"方案B + 精心设计的 fsync 时序"。**理解了本章，第六七章不再是背诵，而是推导。**

### 10.5 常见坑与排错表（掉电安全）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| kill -9 测试全过，现场掉电就丢数据 | write 只到页缓存；kill 测不出落盘问题 | 关键路径补 fsync；真机拔电测试 |
| 掉电后配置文件变 0 字节 | O_TRUNC 直写 | 临时文件+fsync+rename 五步法 |
| 用了 rename 还是偶发空配置 | rename 前没 fsync 临时文件 | 补第 3 步 |
| 新写的文件重启后消失（数据似乎写过） | 没 fsync 目录 | 创建/rename 后 fsync 父目录 |
| 日志文件尾部有半行/乱码 | O_APPEND 掉电语义如此 | 恢复时截尾；每条自带定界或 CRC |
| fsync 后依然掉电丢数据 | 设备写缓存对 fsync 撒谎 | 换可靠介质；挂载/驱动层关写缓存 |
| 加了 fsync 后性能崩了 | 每条记录都刷 | 分级：关键数据同步刷，普通数据攒批 |

---

## 十一、断网续传设计

与《04_通信协议/RS485_ModbusRTU_MQTT.md》第七章的温度上云直接衔接：那里解决了"在线时怎么发"（topic 规划、QoS 1、LWT），这里解决"**断网时数据存哪、恢复后怎么补**"。

### 11.1 总体架构

```
采样(timerfd 1s)                      MQTT 连接状态(libmosquitto 回调)
      │                                        │
      ▼                                        ▼
┌─────────────────────── SQLite (WAL + NORMAL) ───────────────────────┐
│  samples 表(第四章, 本地历史, 保留30天)                                 │
│  uplink  表(发送队列): 每条待上报 JSON + 状态机 state                   │
└──────────────────────────────────────────────────────────────────────┘
      │ 入队: 采样后组 JSON 写 uplink(state=0)      ▲
      ▼                                            │ on_publish(mid): state→2
  发送泵 pump(主循环驱动):                          │ on_connect: 在途重置 state1→0
  取 state=0 的一批 → mosquitto_publish(QoS1)      │
  → 记录返回的 mid, state→1(在途) ─────────────────┘
  定期清理: state=2 且超龄的行删除; 队列超上限丢最旧
```

**状态机是核心**（0=待传，1=在途，2=已确认）：

- `state=0 → 1`：`mosquitto_publish` 成功返回（只代表进了本地发送缓冲），记下返回的 `mid`；
- `state=1 → 2`：`on_publish(mid)` 回调触发——QoS 1 下这表示 **broker 已回 PUBACK**，消息真正到达，才能打"已上传"标记；
- `state=1 → 0`：重连成功时把所有在途行打回待传（断线时在途消息的 PUBACK 可能永远不来了）。配合 payload 里的 `seq` 字段，服务端按 seq 去重，重复补传无害——这正是 MQTT 篇"QoS 1 + 业务幂等"的落地。

### 11.2 队列表结构

```sql
CREATE TABLE IF NOT EXISTS uplink (
    id      INTEGER PRIMARY KEY,          -- 队列序号, 兼作补传顺序(先进先出)
    ts      INTEGER NOT NULL,             -- 采样时间戳(掉电重启后判断超龄用)
    payload TEXT    NOT NULL,             -- 组好的 JSON(含 ts/temp/seq)
    state   INTEGER NOT NULL DEFAULT 0,   -- 0待传 1在途 2已确认
    mid     INTEGER,                      -- libmosquitto 消息 id(仅在途期间有效)
    retry   INTEGER NOT NULL DEFAULT 0    -- 补传次数(观测/告警用)
);
-- 发送泵按 (state, id) 取待传批 —— 复合索引精确匹配这个访问路径
CREATE INDEX IF NOT EXISTS idx_uplink_state ON uplink(state, id);
```

为什么用**独立队列表**而不是在 samples 表加 uploaded 列：samples 是"按时间查询"的历史库（保留 30 天、供曲线与统计），uplink 是"按状态出队"的队列（确认即删、常态近乎空表）。合表则每次出队都在 30 天大表上过滤，索引与清理策略互相打架；分表后各自的索引、清理节奏、甚至库文件都可独立（进一步隔离可拆成两个 .db，队列库损坏不伤历史库）。

### 11.3 队列存储层关键代码

```c
/* uplink_store.c —— 断网续传队列(节选核心函数, 错误处理套用第三章模板)
 * 依赖: temp_store 同款的 open/prepare 骨架, 此处展示队列特有逻辑
 */
#include <sqlite3.h>
#include <string.h>

#define UPLINK_MAX_ROWS  50000   /* 队列上限: 约 3 天的 5s 遥测, 按 flash 容量定 */

/* 采样后入队: 组好的 JSON 进队列, 返回队列 id(<0 失败) */
long long uplink_enqueue(sqlite3 *db, long long ts, const char *json)
{
    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "INSERT INTO uplink(ts,payload) VALUES(?1,?2);", -1, &st, NULL);
    sqlite3_bind_int64(st, 1, ts);
    sqlite3_bind_text (st, 2, json, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) return -1;
    return sqlite3_last_insert_rowid(db);
}

/* 重连成功时调用: 所有"在途"打回"待传"(它们的 PUBACK 已随旧连接丢失) */
int uplink_requeue_inflight(sqlite3 *db)
{
    return sqlite3_exec(db,
        "UPDATE uplink SET state=0, mid=NULL, retry=retry+1 WHERE state=1;",
        NULL, NULL, NULL) == SQLITE_OK ? 0 : -1;
}

/* 发送泵: 取一批待传消息交给 publish_fn 发布。
 * publish_fn 内部调 mosquitto_publish(QoS1) 并返回 mid(<0 表示发送失败, 停止本批) */
typedef int (*publish_fn)(const char *payload, void *arg);

int uplink_pump(sqlite3 *db, int batch, publish_fn pub, void *arg)
{
    sqlite3_stmt *sel, *upd;
    int sent = 0;

    sqlite3_prepare_v2(db,
        "SELECT id, payload FROM uplink WHERE state=0 ORDER BY id LIMIT ?1;",
        -1, &sel, NULL);
    sqlite3_prepare_v2(db,
        "UPDATE uplink SET state=1, mid=?2 WHERE id=?1;", -1, &upd, NULL);
    sqlite3_bind_int(sel, 1, batch);

    while (sqlite3_step(sel) == SQLITE_ROW) {
        long long id = sqlite3_column_int64(sel, 0);
        const char *payload = (const char *)sqlite3_column_text(sel, 1);

        int mid = pub(payload, arg);        /* → mosquitto_publish(&mid,...) */
        if (mid < 0) break;                 /* 发送缓冲满/未连接: 下轮再试 */

        sqlite3_bind_int64(upd, 1, id);     /* 标记在途, 记住 mid 等 PUBACK */
        sqlite3_bind_int  (upd, 2, mid);
        sqlite3_step(upd);
        sqlite3_reset(upd);
        sent++;
    }
    sqlite3_finalize(sel);
    sqlite3_finalize(upd);
    return sent;
}

/* on_publish(mid) 回调里调用: PUBACK 到了, 打"已上传"标记 */
int uplink_ack(sqlite3 *db, int mid)
{
    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "UPDATE uplink SET state=2 WHERE mid=?1 AND state=1;", -1, &st, NULL);
    sqlite3_bind_int(st, 1, mid);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE ? 0 : -1;
}

/* 定期维护: 删已确认行; 队列超上限时丢最旧的待传数据(宁丢旧数据, 保新数据与磁盘) */
int uplink_maintain(sqlite3 *db)
{
    sqlite3_exec(db, "DELETE FROM uplink WHERE state=2;", NULL, NULL, NULL);
    char sql[256];
    snprintf(sql, sizeof sql,
        "DELETE FROM uplink WHERE id IN (SELECT id FROM uplink"
        " ORDER BY id LIMIT max(0, (SELECT COUNT(*) FROM uplink) - %d));",
        UPLINK_MAX_ROWS);
    return sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK ? 0 : -1;
}
```

### 11.4 与 libmosquitto 主循环的接线

对照 MQTT 篇 6.1/6.2 的框架，只需加四个接点：

```c
/* 1. 采样 timerfd 到期: 无论在不在线, 一律先入队(队列是唯一真相源) */
snprintf(json, sizeof json,
         "{\"ts\":%lld,\"temp\":%.1f,\"seq\":%lld}", ts, temp, seq++);
uplink_enqueue(db, ts, json);

/* 2. on_connect 回调: 先复位在途, 随后泵会自动开始补传(按 id 升序=时间序) */
void on_connect(struct mosquitto *m, void *ud, int rc) {
    if (rc == 0) uplink_requeue_inflight(db);
}

/* 3. 泵的驱动: 挂在 1s timerfd 上(与 mosquitto_loop_misc 同源), 每次最多 20 条,
 *    未连接时 publish_fn 直接返回 -1, 泵空转开销可忽略 */
uplink_pump(db, 20, do_publish, mosq);

static int do_publish(const char *payload, void *arg) {
    int mid = 0;
    int rc = mosquitto_publish((struct mosquitto *)arg, &mid,
                               topic_telemetry, (int)strlen(payload), payload,
                               1 /*QoS1: 必须≥1, 否则没有 PUBACK, 状态机走不到"已确认"*/,
                               false);
    return rc == MOSQ_ERR_SUCCESS ? mid : -1;
}

/* 4. on_publish 回调: QoS1 的 PUBACK 已收到 → 确认 */
void on_publish(struct mosquitto *m, void *ud, int mid) {
    uplink_ack(db, mid);
}
```

### 11.5 设计取舍答辩（面试可展开）

- **为什么不用 mosquitto 内置的离线队列**？libmosquitto 断线时确实会缓存待发消息，但只在**内存**里——进程重启/设备掉电全丢。SQLite 队列把"未送达"状态持久化，掉电重启后 `state=0/1` 的行都在，补传逻辑照常走。
- **掉电与重复投递**：`state→2` 写库之前掉电，重启后该条会再发一遍——所以 payload 必带 `seq`，服务端幂等去重。**"至少一次 + 幂等"是全链路设计**（MQTT QoS1 层一份，队列状态机层一份），而不是某一层的功能。
- **背压**：`UPLINK_MAX_ROWS` 上限 + 丢最旧，保证断网一个月也不会写爆 flash；丢弃动作要打日志/计数上报，让云端知道有数据缺口（配合 samples 表，历史仍可事后手动导出）。

### 11.6 常见坑与排错表（断网续传）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 重连后不补传 | 在途行没复位，state=1 永久滞留 | on_connect 里 requeue_inflight |
| publish 返回成功就标已上传，掉线丢数据 | 把"入发送缓冲"当成"已送达" | 必须等 on_publish(PUBACK) 才 state=2 |
| QoS0 下状态机卡在"在途" | QoS0 没有 PUBACK，on_publish 语义弱 | 续传通道必须 QoS≥1 |
| 服务端出现重复数据 | 至少一次语义的正常现象 | payload 带 seq，服务端幂等 |
| 断网久了 flash 写满 | 队列无上限 | UPLINK_MAX_ROWS + 丢最旧 + 告警 |
| 补传把新实时数据挤到最后 | 单队列严格 FIFO | 可接受（时序数据库按 ts 落库不看到达序）；或双队列实时优先 |
| 每次采样入队一次 fsync 拖慢主循环 | 队列库用了 FULL | WAL+NORMAL（队列丢最后一条无所谓，反正有 seq） |

---

## 十二、交叉编译 SQLite3（amalgamation）

SQLite 是练手交叉编译第三方库的最佳起点——因为它把"库"简化成了**两个文件**。

### 12.1 amalgamation 是什么

官方把全部源码合并成一个 `sqlite3.c`（约 25 万行）+ 一个 `sqlite3.h`，这就是 amalgamation（合并版）。它不是阉割版：**就是完整的 SQLite**，官方推荐的集成方式。对交叉编译意味着：不需要 configure、不需要处理 host/target 三元组、不需要安装到 sysroot——**当成自己工程里的一个 .c 文件编译即可**。

```bash
# 官网 Download 页取 amalgamation 包(版本号以官网为准)
wget https://sqlite.org/2026/sqlite-amalgamation-3500100.zip
unzip sqlite-amalgamation-3500100.zip
ls sqlite-amalgamation-3500100/
#   sqlite3.c  sqlite3.h  shell.c(命令行工具源码)  sqlite3ext.h
# 把 sqlite3.c/sqlite3.h 拷进工程 third_party/sqlite/ 即完成"移植"
```

### 12.2 Makefile 交叉编译

```makefile
# Makefile —— 温度记录器 + 内嵌 SQLite, 一条命令切换 PC/板子
# PC 调试:   make
# 交叉编译:  make CROSS=aarch64-linux-gnu-
CROSS   ?=
CC      := $(CROSS)gcc

CFLAGS  := -O2 -Wall -Ithird_party/sqlite
# SQLite 编译期裁剪(只作用于 sqlite3.o):
#   THREADSAFE=1          serialized 线程模式(见第八章)
#   OMIT_LOAD_EXTENSION   去掉动态加载扩展 ⇒ 不再依赖 -ldl
#   DEFAULT_WAL_SYNCHRONOUS=1  WAL 库默认 synchronous=NORMAL(第七章推荐值)
SQLITE_CFLAGS := -DSQLITE_THREADSAFE=1 \
                 -DSQLITE_OMIT_LOAD_EXTENSION \
                 -DSQLITE_DEFAULT_WAL_SYNCHRONOUS=1

LDLIBS  := -lpthread -lm          # sqlite 需要 pthread 与数学库

OBJS := main.o temp_store.o uplink_store.o third_party/sqlite/sqlite3.o

temp_logger: $(OBJS)
	$(CC) -o $@ $^ $(LDLIBS)

# sqlite3.c 单独一条规则挂裁剪宏; 25万行编译约 30~60s, 好在只编一次
third_party/sqlite/sqlite3.o: third_party/sqlite/sqlite3.c
	$(CC) $(CFLAGS) $(SQLITE_CFLAGS) -c -o $@ $<

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f temp_logger $(OBJS)
```

验证与部署：

```bash
make CROSS=aarch64-linux-gnu-
file temp_logger
# temp_logger: ELF 64-bit LSB executable, ARM aarch64, dynamically linked ...
scp temp_logger root@<板子IP>:/root/ && ssh root@<板子IP> /root/temp_logger
# 板子上无需安装任何 sqlite 包 —— 库已静态编进可执行文件
```

CMake 工程（对齐《05_Linux基础与工具链/CMake与单元测试.md》的结构）只需：

```cmake
add_library(sqlite3 STATIC third_party/sqlite/sqlite3.c)
target_include_directories(sqlite3 PUBLIC third_party/sqlite)
target_compile_definitions(sqlite3 PRIVATE
    SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION SQLITE_DEFAULT_WAL_SYNCHRONOUS=1)
find_package(Threads REQUIRED)
target_link_libraries(sqlite3 PUBLIC Threads::Threads m)
# 业务目标: target_link_libraries(temp_logger PRIVATE sqlite3)
# 交叉编译沿用 CMake 篇的 toolchain 文件: cmake -DCMAKE_TOOLCHAIN_FILE=aarch64.cmake ..
```

### 12.3 也想要板子上的 sqlite3 命令行？

```bash
# shell.c + sqlite3.c 一起编就是 CLI 工具(调试板上数据库文件用)
aarch64-linux-gnu-gcc -O2 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION \
    sqlite3.c shell.c -o sqlite3-arm -lpthread -lm
# 传统 autotools 方式(仅当要生成共享库给多个程序共用):
#   ./configure --host=aarch64-linux-gnu --prefix=$PWD/out && make && make install
```

### 12.4 常见坑与排错表（交叉编译）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 链接报 `undefined reference to dlopen` | 没裁掉扩展加载又没链 -ldl | 加 `-DSQLITE_OMIT_LOAD_EXTENSION`，或补 `-ldl` |
| 链接报 `undefined reference to pthread_*`/`log` | 缺系统库 | `-lpthread -lm` |
| 板子上运行报找不到 libsqlite3.so | 混用了 PC 的动态链接习惯 | amalgamation 直编（本节方案）天然无此问题 |
| sqlite3.c 每次全量重编，构建奇慢 | 依赖关系写错导致缓存失效 | 独立目标编译一次；CMake 用独立 static library |
| 板子跑起来 `database is locked` 频发而 PC 正常 | 板子存储慢，锁窗口被拉长 | busy_timeout 加大；WAL；批量事务 |
| PC 上 gcc 编译告警比交叉工具链多/少 | 两条工具链版本差异 | 以交叉工具链的告警为准清零（那才是产物） |

---

## 十三、自测题

1. 面试官问："设备上存历史数据，为什么用 SQLite 而不是自己 fprintf 写 CSV？"请给出至少四个维度的对比，并说明什么场景下 CSV/纯文件反而是对的。
2. `sqlite3_prepare_v2 / bind / step / column / finalize` 各自的职责是什么？bind 与 column 的序号起点分别是多少？`sqlite3_bind_text` 的 `SQLITE_STATIC` 与 `SQLITE_TRANSIENT` 差在哪，用错会出什么 bug？
3. 为什么"sprintf 拼 SQL"在嵌入式设备上同样是安全问题？除了注入，参数绑定还有哪两类好处？
4. 1 万条 INSERT，逐条自动提交要 80 秒、包进一个事务只要 0.4 秒。请从 fsync 的角度解释这个量级差异，并给出持续采样场景下"攒批提交"的工程参数设计思路。
5. 画出 rollback journal 与 WAL 各自的提交流程，指出两者的"提交点"分别是哪个动作，并解释为什么 WAL 能做到读写互不阻塞而写写仍互斥。
6. `PRAGMA synchronous` 的 OFF/NORMAL/FULL 在"进程崩溃"与"整机掉电"两种故障下各是什么后果？为什么嵌入式推荐 WAL+NORMAL？这个组合牺牲了什么、如何为个别关键数据补回来？
7. 什么情况下 `busy_timeout` 对 `SQLITE_BUSY` 无效？`BEGIN IMMEDIATE` 为什么能解决？`SQLITE_BUSY` 与 `SQLITE_LOCKED` 有何区别？
8. 为什么不能用 `cp` 备份一个正在写入的 SQLite 库？给出两种正确的在线备份方法。崩溃重启后发现库旁边有 `-wal` 文件，能删吗？
9. 写出"原子写配置文件"的完整五个步骤，并逐条说明省略某一步后掉电会留下什么现场。这个写入模式与 inotify 热加载篇的哪个事件对应？
10. `write()` 返回成功后立刻掉电，数据还在吗？立刻 `kill -9` 呢？两者差异的根源是什么？`fsync` 与 `fdatasync` 怎么选？
11. 设计断网续传：给出队列表结构、三态状态机的每条迁移边及其触发时机，并解释为什么 `mosquitto_publish` 返回成功不能作为"已上传"依据、为什么必须 QoS≥1、重复投递靠什么兜底。
12. amalgamation 交叉编译：为什么它比 autotools 方式简单？`SQLITE_OMIT_LOAD_EXTENSION` 解决什么链接问题？如何验证产物是 aarch64 的？

---

## 十四、自测题参考答案

**1.** 对比维度：(a) 崩溃/掉电一致性——SQLite 事务日志保证任意时刻掉电库仍处于事务边界，CSV 半行截断需自己处理；(b) 查询——按时间范围/聚合统计，SQL+索引 O(logN)，CSV 全文件扫描且要手写解析；(c) 并发——SQLite 内建锁与 WAL 并发读写，文件方案要自己 flock；(d) 演进——加字段 SQLite 用 ALTER TABLE+user_version，CSV 要处理新旧格式共存；(e) 运维——单文件备份迁移。CSV/纯文件更优的场景：纯追加、只顺序回放、不查询的流水（调试日志、原始波形），配合 logrotate 更轻，但仍要懂 O_APPEND 截尾恢复。

**2.** prepare_v2 把 SQL 编译成字节码语句对象；bind 把参数二进制绑定到 `?N` 占位（**序号从 1 起**）；step 推进执行（SELECT 每行返回 SQLITE_ROW，结束/写语句完成返回 SQLITE_DONE）；column 从当前行取列（**序号从 0 起**）；finalize 销毁语句（close 前必须全部完成）。STATIC 承诺指针到 step 完成前有效、SQLite 不拷贝；TRANSIENT 让 SQLite 立即拷贝。用 STATIC 绑局部数组/复用缓冲会悬空——症状是插入内容偶发错乱。

**3.** 设备接了云端命令通道（MQTT cmd topic）后外部输入就会进 SQL，拼接可被 `'); DROP TABLE--` 类载荷注入，攻击面与 Web 相同。另两类好处：正确性（含引号的字符串不会破坏语法、数值不经文本转换无精度损失）；性能（编译一次绑定 N 次，省去每条语句的解析编译，配合事务差一个量级以上）。

**4.** 无显式事务时每条 INSERT 独立提交，DELETE+FULL 下每次提交约 2 次 fsync；fsync 是等待介质确认的硬延迟（eMMC 数 ms），故上限≈1/(2×fsync 延迟)≈百余条/s。批量事务把 N 条摊到一次提交的 2 次 fsync 上，瓶颈转为内存中 B 树操作。工程上按"条数 + 时间"双阈值刷批（如 64 条/2 秒先到先触发），阈值=可接受的掉电最大丢失量；关键记录（报警）绕过攒批单独立即提交。

**5.** journal：旧页拷入 -journal→fsync→改主库→fsync→**删 journal（提交点）**；恢复=发现 journal 就回滚（UNDO）。WAL：新页追加 -wal→**写入 commit 记录（提交点）**，主库不动；checkpoint 再合并回主库（REDO）。读写不阻塞：读者读"打开时刻的提交快照"（wal 中已提交部分+主库），写者只在 wal 尾部追加，二者无共享的被修改页。写写互斥：wal 追加必须串行（单一写锁），WAL 不改变单写者本质。

**6.** OFF：进程崩溃安全（数据在内核页缓存）；掉电——DELETE 模式可能损坏库，WAL 模式可能丢事务且 checkpoint 中掉电可能损坏。NORMAL：进程崩溃安全；掉电——WAL 下**库必不损坏**但可能丢最近已提交事务，DELETE 下理论上有极小损坏概率。FULL：每次提交 fsync，掉电既不坏也不丢。推荐 WAL+NORMAL 因为它以"丢最近几秒可再生数据"换取提交路径几乎零 fsync，而一致性无损。补救：关键事务临时切 FULL 提交，或提交后强制 checkpoint(FULL) 落盘。

**7.** DEFERRED 事务先持读锁、中途升级写锁时，若另一连接已持写锁，等待可能互相死锁，SQLite 直接返回 BUSY 不调 busy handler——timeout 无效。BEGIN IMMEDIATE 在事务开头就申请写锁，此时等待是安全的（会走 busy_timeout），拿到后事务内无锁升级。BUSY 是跨连接的文件级锁冲突（可重试）；LOCKED 是同一连接/共享缓存内的表锁冲突（重试无意义，改逻辑）。

**8.** cp 与写入并发时拷出页级撕裂的混合版本，WAL 下还漏 -wal 里未 checkpoint 的数据。正确：sqlite3_backup_init/step/finish 在线备份（感知锁、被写时自动重拷保证快照一致）；或 `VACUUM INTO 'file'`（3.27+，顺带整理碎片）。`-wal` 绝不能删：里面是已提交未合并的数据，删除等于人为损坏；下次正常打开会自动恢复合并。

**9.** ①同目录 mkstemp 建临时文件；②写全部内容（处理短写）；③fsync 临时文件；④rename 原子替换；⑤fsync 父目录。省略后果：无① 直接 O_TRUNC——掉电得到空/半文件且旧版已毁；无③ rename 可能先于数据持久化——新文件名指向无内容文件（最隐蔽）；rename 换成非原子替换——存在文件不存在的窗口；无⑤ 重启后目录项可能还是旧文件——"保存成功"实际未生效。对应 inotify 篇监听目录收到的 `IN_MOVED_TO` 事件（监听目录而非文件正是为兼容此模式）。

**10.** 掉电：数据大概率丢（只在内核页缓存，未到介质）。kill -9：不丢（页缓存属内核，不随进程消亡，内核稍后回写）。根源：write 的终点是 page cache，fsync 才把数据推到存储设备并等待确认。fdatasync 只刷数据及读回所需元数据（如文件大小），跳过 mtime 等，高频追加日志用它省一次元数据日志写；需要完整元数据持久（如权限变更）用 fsync。

**11.** 表：`uplink(id PK, ts, payload TEXT, state INT 默认0, mid INT, retry INT)` + `(state,id)` 复合索引。迁移边：0→1 在 mosquitto_publish 成功返回时（记录 mid）；1→2 在 on_publish(mid) 即收到 PUBACK 时；1→0 在 on_connect 重连成功时（旧连接在途消息的 PUBACK 不会再来）。publish 返回成功只表示消息进入本地发送缓冲，断线即丢，不能当送达。QoS0 无 PUBACK，on_publish 不代表对端收到，状态机的"确认"边失去依据，故必须 QoS≥1。重复投递（QoS1 重传、ack 写库前掉电重发）由 payload 的 seq + 服务端幂等去重兜底——"至少一次+幂等"的全链路设计。

**12.** amalgamation 就是完整 SQLite 合并成 sqlite3.c/sqlite3.h 两个文件，当作工程内普通源文件用交叉 gcc 直接编译，跳过 configure 的 host 三元组、sysroot 安装、库搜索路径全部环节；产物静态编入可执行文件，板子零依赖。OMIT_LOAD_EXTENSION 去掉动态加载扩展的代码，从而不需要链接 -ldl。验证：`file temp_logger` 输出应含 "ARM aarch64"；上板运行并用板端 CLI（shell.c 同法编译）打开库文件复核。
