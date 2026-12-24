# omp-KOOK-Bridge 项目规则

## 铁律

- **搜索/查看文件只用内置工具**：grep 用 grep 工具、读文件用 read 工具、找文件用 find_file_by_name 工具。**禁止**在 exec 里跑 `grep`/`rg`/`find`/`cat`/`sed`/`head` 做搜索查看——用户已多次纠正，exec 只用于构建、cmake、git 等操作命令。
- **先查文档再写代码**：任何 KOOK endpoint、字段、事件结构、参数名必须先核对 `E:\omp-kook-bridge\api-docs-main` 本地文档，禁止凭记忆/推断盲写。
- **KOOK 原生设计**：不复刻 Discord 概念（无 interaction/modal/embed），按 KOOK 自己的对象和语义设计。
- 机器只有 PowerShell，不用 bash 语法（`&&`、`2>nul`、`ls -la` 等），串行命令用 `;`。

## 构建

```powershell
cd E:\omp-kook-bridge\omp-KOOK-Bridge; cmake --build --preset windows-x86 *> build.log; Write-Output "EXIT: $LASTEXITCODE"
```

产物：`build\windows-x86\Release\kook-bridge.dll` + `build\windows-x86\pawno\include\kook-bridge.inc`

## 测试

```powershell
cd E:\omp-kook-bridge\omp-KOOK-Bridge\build\windows-x86; ctest -C Release --output-on-failure
```

测试在 `tests/` 下，CMake 按文件存在性逐个启用（无测试框架，纯 CHECK 宏 + main 返回值）。
注意：测试文件必须保存为**无 BOM 的 UTF-8**（有 BOM 会让 MSVC 把中文字面量转成 GBK，破坏 JSON 里的 UTF-8 假设）；不要用 PowerShell 的 `Get-Content/Set-Content` 往返改写含中文的源文件，会损坏编码。

版本号在 CMakeLists.txt 顶部 `KOOK_BRIDGE_VERSION`（普通变量，不要用 CACHE——缓存会让版本号修改静默失效）。新增 native = minor bump。

## 写 Pawn 代码的约定

- 自定义回调（字符串传给 native 的完成回调）**必须写 forward 声明**，否则 pawn 报 warning 235。`KBR_` 开头的回调 inc 里已有 forward，不用重复。
- inc 文档用 doxygen 风格中文注释，**每个 native/forward 独立注释块**，不共享。
- 句柄（KookChannel: 等）≠ ID；KOOK 的 ID 超出 32 位整数，必须用字符串。

## 编码

字符串自动转码已内置：脚本 GBK/ANSI ↔ KOOK UTF-8，不要手动处理。
