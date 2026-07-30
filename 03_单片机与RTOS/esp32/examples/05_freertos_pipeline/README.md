# 05_freertos_pipeline

不需要额外硬件。示例用模拟数据演示三阶段流水线：

```text
producer（周期采样）→ sample queue → processor（滑动平均）
                    → result queue → logger（输出与诊断）
```

## 运行

```powershell
idf.py set-target esp32
idf.py menuconfig
idf.py -p COM5 flash monitor
```

每 10 条结果会打印一次空闲堆和三个任务的栈高水位。

## 为什么这样拆

- producer 只负责按固定周期得到样本。
- processor 不知道数据来自真实 ADC 还是模拟器，便于测试。
- logger 是唯一日志输出者，未来可以替换成 MQTT/文件存储。
- 两个有界队列明确了背压：消费者跟不上时，生产者不能无限占内存。

## 故障实验

1. 把采样周期改为 10 ms。
2. 在 processor 中临时增加 50 ms 处理延时。
3. 把队列长度改为 2。
4. 观察何时开始丢样，思考应该“丢最新、丢最旧、阻塞还是降采样”。

真实项目应根据业务语义选择策略，不要简单把队列改得无限大。
