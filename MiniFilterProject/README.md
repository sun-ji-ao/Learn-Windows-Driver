# MiniFilterProject

一个基于 Visual Studio 2022 的 Windows 微过滤驱动示例项目，包含：
- 内核态微过滤驱动 `MinifilterDrv`
- 用户态控制程序 `MiniFilterApp`

项目当前重点演示：
- 用户态与内核态通过 `FltCreateCommunicationPort` / `FilterSendMessage` 进行通信
- 用户态下发简单命令（如 `CMD_GET_INFO`、`CMD_SET_OPTION`）
- 驱动在 `IRP_MJ_CREATE` 预处理回调中执行基础拦截逻辑

---

## 目录

- [项目结构](#项目结构)
- [环境要求](#环境要求)
- [快速开始](#快速开始)
- [通信与处理流程](#通信与处理流程)
- [当前能力与限制](#当前能力与限制)
- [后续扩展建议](#后续扩展建议)
- [常见问题faq](#常见问题faq)
- [维护建议](#维护建议)

---

## 项目结构

```text
MiniFilterProject/
├─ MiniFilterApp.sln                 # VS2022 解决方案
├─ MinifilterDrv/                    # 微过滤驱动工程
│  ├─ minifilterEntry.c              # DriverEntry、回调注册、通信端口、预处理逻辑
│  ├─ minifilter.h                   # 命令与消息结构定义
│  └─ MinifilterDrv.vcxproj
└─ MiniFilterApp/                    # 用户态控制程序工程
   ├─ Filter_main.cpp                # 主流程：安装/启动/通信/停止/卸载
   ├─ DriverManage.*                 # 驱动安装、启动、停止、删除管理
   ├─ FilterCommClient.*             # 与驱动通信的客户端封装
   └─ MiniFilterApp.vcxproj
```

---

## 环境要求

- Windows 10/11（建议开启测试环境）
- Visual Studio 2022（C++ 桌面开发）
- Windows Driver Kit（WDK，与 VS2022 匹配）
- 管理员权限（加载/启动驱动时必需）

> 提示：若涉及未签名驱动加载，请根据本机策略配置测试签名模式或使用有效签名证书。

---

## 快速开始

### 1) 打开解决方案

使用 VS2022 打开 `MiniFilterApp.sln`。

### 2) 编译项目

- 先编译 `MinifilterDrv`（得到 `.sys`）
- 再编译 `MiniFilterApp`
- 建议使用 `x64` 配置进行调试与验证

### 3) 准备驱动文件

当前示例程序中默认使用：
- 服务名：`MyMiniFilter`
- 驱动文件名：`MinifilterDrv.sys`

请确保可执行程序运行目录下能找到 `MinifilterDrv.sys`，或按你的路径组织方式调整用户态代码中的参数。

### 4) 以管理员运行用户态程序

程序主流程（在 `Filter_main.cpp`）会依次执行：
- `InstallDriver("MyMiniFilter", "MinifilterDrv.sys")`
- `RegisterDriverInstances("MyMiniFilter", "370050")`
- `StartDriver("MyMiniFilter")`
- 连接端口 `\\MiniFltPort`

### 5) 菜单交互测试

可选命令（以当前实现为准）：
- `CMD_GET_INFO`：读取驱动基础信息
- `CMD_SET_OPTION`：下发简单策略（示例中使用 `notepad.exe`）

### 6) 退出清理

程序退出时会尝试：
- `StopDriver("MyMiniFilter")`
- `DeleteDriver("MyMiniFilter")`

---

## 通信与处理流程

```mermaid
flowchart LR
    app[MiniFilterApp] -->|"FilterSendMessage"| port[MiniFltPort]
    port --> drv[MinifilterDrv]
    drv --> preCreate[FltPreCreate]
    preCreate --> decision{RuleMatched}
    decision -->|Yes| deny[STATUS_ACCESS_DENIED]
    decision -->|No| pass[ContinueIO]
    drv -->|"Reply(KERNEL_REPLY)"| app
```

说明：
- 命令与消息结构定义在 `Minifilter.h`
- 驱动入口注册过滤器并启动过滤，在创建通信端口后接收用户态命令
- 当前示例将 `CMD_SET_OPTION` 的消息内容作为简单匹配目标参与预创建判断

---

## 当前能力与限制

当前能力：
- 完整的驱动加载、实例注册、启动与基础通信闭环
- 在 `IRP_MJ_CREATE` 路径上进行基础拦截演示

当前限制（后续可改进）：
- 规则模型较简单（单一字符串目标）
- 缺少持久化配置与细粒度规则管理
- 观测能力主要依赖调试输出（`DbgPrint`）
- 安全边界和访问控制可进一步收敛

---

## 后续扩展建议

### 命令与协议扩展
- 增加命令类型：规则增删改查、批量下发、版本协商
- 为消息体增加长度校验、版本字段、错误码分层

### 规则与策略系统
- 由“单规则”演进为“多规则集合”
- 支持按进程名、路径、操作类型等维度匹配
- 支持规则优先级与冲突处理

### 稳定性与性能
- 引入更严格的内存生命周期管理
- 降低热路径开销，减少不必要的文件名解析
- 增加异常场景与压力场景测试

### 安全与运维
- 强化通信端口访问控制策略
- 增加结构化日志与关键事件审计
- 完善部署文档（签名、安装、回滚、排障）

---

## 常见问题（FAQ）

### 1. 应用提示连接端口失败
- 确认驱动已成功加载并启动
- 确认端口名一致（当前为 `\\MiniFltPort`）
- 以管理员身份运行应用

### 2. 驱动安装或启动失败
- 检查是否具备管理员权限
- 检查驱动签名/测试模式配置
- 检查 `MinifilterDrv.sys` 路径是否正确

### 3. 未观察到拦截效果
- 确认已发送 `CMD_SET_OPTION`
- 确认目标名与当前匹配逻辑一致（示例常用 `notepad.exe`）
- 查看调试输出定位执行路径

---

## 维护建议

- 每次新增命令时，同步更新：
  - `MinifilterDrv/minifilter.h`（命令和结构）
  - `MinifilterDrv/minifilterEntry.c`（驱动处理逻辑）
  - `MiniFilterApp/FilterCommClient.*` 与 `Filter_main.cpp`（用户态调用）
- 为 README 增加“变更记录”小节，持续记录功能演进与兼容性说明。

---

## 参考资料
1.https://cloud.tencent.com/developer/article/2337823?policyId=20240001&frompage=seopage
2.https://cloud.tencent.com/developer/article/2366841?policyId=1004
3.https://cloud.tencent.com/developer/article/1395241?policyId=1004

