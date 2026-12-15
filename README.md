<img src=".github/cover.png" width="100%" alt="Robotics-Motor-Bench">

# Robotics Motor Bench · 关节电机离线测试

[![Host tests](https://github.com/magixx259/Robotics-Motor-Bench/actions/workflows/test.yml/badge.svg)](https://github.com/magixx259/Robotics-Motor-Bench/actions/workflows/test.yml)　[协议层](Src/ht_protocol.c) · [状态机](Src/bench.c) · [测试夹具](tests/bench_test.c)

Host-side CAN protocol and state-machine tests for three HighTorque motor profiles. No CAN adapter, firmware flashing or physical motor required.

如果总线上有两个设备同时回复，程序该选哪一个？这个测试项目把板级接口换成模拟函数，让程序在电脑上遇到错误型号、重复应答和反馈中断，检查状态变化及发出的命令。

## 数据流

```mermaid
flowchart LR
  A["模拟时钟与 CAN 应答"] --> B["板级接口"]
  B --> C["协议解析"]
  C --> D["台架状态机"]
  D --> E["检查状态与发送记录"]
```

## 运行

安装 Python 3.9+ 和 GCC，在仓库根目录执行以下命令。Windows 使用 MinGW 时，请将其 bin 目录加入 PATH。

```sh
python run_tests.py
```

脚本为每份配置单独编译并执行一套 C11 断言，任一编译或测试失败即返回非零状态。临时文件在运行结束后清理。

| 设备配置 | 模拟场景 |
| --- | --- |
| [3532](Motors/HTDW-3532-02-DNE.c) | 节点发现、多节点应答、握手和故障处理 |
| [4530](Motors/HTDW-4530-02-CNE.c) | 单击运行分支及停止条件 |
| [5036](Motors/HTDW-5036-02-CNE.c) | 节点发现、多节点应答、握手和故障处理 |

## 跟踪一次错误应答

1. 从[测试夹具](tests/bench_test.c)中的 `wrong_model = true` 开始。这里模拟的设备型号与预期不符。
2. [协议层](Src/ht_protocol.c)处理帧，[台架状态机](Src/bench.c)检查回复。
3. 测试要求状态进入 `BENCH_LOCKED`，原因为 `BENCH_WRONG_MODEL`，并检查调零与运动写入次数均为零。

[板级接口](Core/Inc/board.h)只声明时钟、按键、CAN 和看门狗操作。此版本仅提供主机模拟实现，未包含上板工程、厂商 SDK 或可烧录固件。测试结果只描述模拟设备行为，无法证明物理总线时序或实际停机性能。

协议参考 [HighTorque CAN FD 示例](https://github.com/HighTorque-Robotics/motor_fdcan_h730)。本项目为独立学习记录，开发和文档整理使用了 AI 辅助。

---

[← magixx259 · 更多嵌入式项目](https://github.com/magixx259)
