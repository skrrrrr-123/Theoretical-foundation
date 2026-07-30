# Task Plan: linux_text 前六例学习文档

## Goal

确认 `linux_text` 下按目录命名/课程顺序排列的前六个示例，阅读每个目录中的 C 源码，并在对应目录新增详细中文 Markdown：说明程序目标、正常执行路径、异常处理路径、关键函数、资源生命周期、易错点和复习提纲。

## Phases

| Phase | Status | Notes |
| --- | --- | --- |
| 1. 确认前六目录与源码范围 | complete | 实际目录为 `linux-text`；前六例为 `01_hello` 至 `06_shared_memory`。 |
| 2. 逐例分析源码 | complete | 已分析六例的控制流、系统调用、错误处理和资源清理。 |
| 3. 编写六份 Markdown | complete | 六个目录均已新增 `代码流程详解.md`。 |
| 4. 交叉核对与验收 | complete | 六份文档结构与函数覆盖通过；六例在 WSL 中无警告编译且主要路径运行成功，产物已清理。 |

## Decisions

- 文档采用中文，面向“隔一段时间后复习”的场景，不只做逐行注释。
- 不修改示例 C 代码；若发现源码缺陷，在文档中明确区分“源码当前行为”和“更稳妥写法”。
- “前六个”优先按目录显式编号/自然排序解释。

## Errors Encountered

| Error | Attempt | Resolution |
| --- | --- | --- |
| 项目根目录不存在精确路径 `linux_text`。 | 直接枚举该路径 | 搜索工作区内名称相近的目录并确认真实位置。 |
| 首次 WSL 验证命令被 PowerShell 预先解析，`trap` 中 Bash 循环触发 `Missing statement body`。 | 组合编译、运行、清理命令 | 改为不含嵌套循环和 trap 的固定 Bash 命令，并在验证后单独清理。 |
| 文档函数覆盖检查的 PowerShell `foreach {...} | Format-List` 语法产生空管道元素错误。 | 自动提取函数名并核对文档 | 先把 `foreach` 输出赋给 `$results`，再单独传入管道格式化。 |
| 首轮最终结构检查发现 `06_shared_memory` 标题使用“资源和失败路径”，未命中统一的“资源生命周期”检查项。 | 六份文档统一结构校验 | 将标题改为“资源生命周期和失败路径”，内容无需改动。 |
