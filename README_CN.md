# MShell

轻量级、高性能的嵌入式Shell系统，专为资源受限的嵌入式环境设计。

![Screenshot](ScreenShot.png)

## 特性

- **哈希优化命令查找** - 使用BKDR哈希算法实现O(1)平均查找性能
- **Tab补全** - 大小写不敏感的命令补全与建议
- **命令历史** - 上下方向键浏览历史命令
- **系统变量** - 类型安全的变量访问 (uint8/16/32, int8/16/32)
- **内存工具** - 直接内存读写命令
- **命令计时** - 测量命令执行时间
- **热键支持** - F1-F4功能键绑定
- **光标导航** - 左右方向键编辑命令行
- **静态内存分配** - 无malloc依赖，零内存碎片

## 环境要求

### 终端工具
- 仅在Xshell串口终端下测试开发
- 使用其他串口工具可能存在兼容性问题（转义序列、按键映射等）

### 编译器支持
- ARM Compiler 5/6 (Keil MDK)
- IAR EWARM
- GCC (ARM-GCC等)

### 内存占用
- RAM: ~2-4KB (取决于配置)
- Flash: ~8-12KB (取决于启用的功能)

## 快速开始

### 1. 添加文件

将 `mshell.h` 和 `mshell.c` 复制到你的工程中。

### 2. 实现平台回调函数

```c
#include "mshell.h"

// 根据你的平台实现以下函数
static void platform_vprintk(const char *fmt, va_list args) {
    // 你的UART printf实现
}

static void platform_msleep(uint32_t ms) {
    // 你的延时函数
}

static uint32_t platform_get_tick_ms(void) {
    // 你的系统滴答计数器
}
```

### 3. 初始化Shell

```c
mshell_port_ops_t ops = {
    .vprintk = platform_vprintk,
    .msleep = platform_msleep,
    .get_tick_ms = platform_get_tick_ms
};
mshell_init(&ops);
```

### 4. 输入字符处理

```c
// 在UART接收中断或轮询循环中调用
void uart_rx_handler(char c) {
    mshell_process_input(c);
}
```

## 定义命令

```c
// 简单命令
MSHELL_CMD(hello, "print hello message")
{
    mshell_printk("Hello, World!\r\n");
}

// 带参数的命令
MSHELL_CMD(add, "add two numbers")
{
    if (argc != 3) {
        mshell_printk("Usage: add <num1> <num2>\r\n");
        return;
    }
    int a = atoi(argv[1]);
    int b = atoi(argv[2]);
    mshell_printk("Result: %d\r\n", a + b);
}
```

## 定义系统变量

```c
// 可读写变量
static int32_t frequency = 100;
MSHELL_VAR_RW(MSHELL_VAR_INT32, frequency);

// 只读变量
static uint32_t device_id = 0x12345678;
MSHELL_VAR_RO(MSHELL_VAR_UINT32, device_id);
```

## 配置选项

在 `mshell.h` 中启用/禁用功能:

| 宏定义 | 描述 | 默认值 |
|-------|------|--------|
| `MSHELL_AUTOCOMPLETE_ENABLE` | Tab补全 | 1 |
| `MSHELL_CMD_HISTORY_ENABLE` | 命令历史 | 1 |
| `MSHELL_CURSOR_SEEK_ENABLE` | 光标导航 | 1 |
| `MSHELL_HOTKEY_ENABLE` | F1-F4热键 | 1 |
| `MSHELL_CMD_TIME_ENABLE` | time命令 | 1 |
| `MSHELL_CMD_DUMP_ENABLE` | 内存转储 | 1 |
| `MSHELL_CMD_MWRITE_ENABLE` | 内存写入 | 1 |
| `MSHELL_SYS_VARIABLE_ENABLE` | 系统变量 | 1 |
| `MSHELL_ENV_VARIABLE_ENABLE` | 环境变量 | 0 |

## 内置命令

| 命令 | 描述 |
|------|------|
| `clean` | 清屏 |
| `version` | 显示固件版本 |
| `uptime` | 显示系统运行时间 |
| `time <cmd>` | 测量命令执行时间 |
| `mdump <addr> [len]` | 转储内存内容 |
| `mwrite <addr> <val>` | 写入内存 |
| `vget <name>` | 获取系统变量 |
| `vset <name> <val>` | 设置系统变量 |
| `vlist` | 列出所有系统变量 |
| `while <n> <cmd>` | 循环执行命令n次 |

## 许可证

MIT License
