# MShell

A lightweight, high-performance embedded shell system designed for resource-constrained environments.

![Screenshot](ScreenShot.png)

## Features

- **Hash-optimized Command Lookup** - O(1) average performance using BKDR hash algorithm
- **Tab Completion** - Case-insensitive command completion with suggestions
- **Command History** - Up/down arrow navigation through recent commands
- **System Variables** - Type-safe variable access (uint8/16/32, int8/16/32)
- **Memory Utilities** - Direct memory dump and write commands
- **Command Timing** - Measure execution time of commands
- **Hotkey Support** - F1-F4 function key bindings
- **Cursor Navigation** - Left/right arrow keys for line editing
- **Static Memory Allocation** - No malloc() dependency, zero fragmentation

## Requirements

### Terminal Tool
- Tested and developed with Xshell serial terminal
- Other serial tools may have compatibility issues (escape sequences, key mappings, etc.)

### Compiler Support
- ARM Compiler 5/6 (Keil MDK)
- IAR EWARM
- GCC (ARM-GCC, etc.)

### Memory Usage
- RAM: ~2-4KB (depending on configuration)
- Flash: ~8-12KB (depending on enabled features)

## Quick Start

### 1. Include Files

Copy `mshell.h` and `mshell.c` to your project.

### 2. Implement Platform Callbacks

```c
#include "mshell.h"

// Implement these functions for your platform
static void platform_vprintk(const char *fmt, va_list args) {
    // Your UART printf implementation
}

static void platform_msleep(uint32_t ms) {
    // Your delay function
}

static uint32_t platform_get_tick_ms(void) {
    // Your system tick counter
}
```

### 3. Initialize Shell

```c
mshell_port_ops_t ops = {
    .vprintk = platform_vprintk,
    .msleep = platform_msleep,
    .get_tick_ms = platform_get_tick_ms
};
mshell_init(&ops);
```

### 4. Feed Input Characters

```c
// Call from UART RX interrupt or polling loop
void uart_rx_handler(char c) {
    mshell_process_input(c);
}
```

## Defining Commands

```c
// Simple command
MSHELL_CMD(hello, "print hello message")
{
    mshell_printk("Hello, World!\r\n");
}

// Command with arguments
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

## Defining System Variables

```c
// Read-write variable
static int32_t frequency = 100;
MSHELL_VAR_RW(MSHELL_VAR_INT32, frequency);

// Read-only variable
static uint32_t device_id = 0x12345678;
MSHELL_VAR_RO(MSHELL_VAR_UINT32, device_id);
```

## Configuration

Enable/disable features in `mshell.h`:

| Macro | Description | Default |
|-------|-------------|---------|
| `MSHELL_AUTOCOMPLETE_ENABLE` | Tab completion | 1 |
| `MSHELL_CMD_HISTORY_ENABLE` | Command history | 1 |
| `MSHELL_CURSOR_SEEK_ENABLE` | Cursor navigation | 1 |
| `MSHELL_HOTKEY_ENABLE` | F1-F4 hotkeys | 1 |
| `MSHELL_CMD_TIME_ENABLE` | Time command | 1 |
| `MSHELL_CMD_DUMP_ENABLE` | Memory dump | 1 |
| `MSHELL_CMD_MWRITE_ENABLE` | Memory write | 1 |
| `MSHELL_SYS_VARIABLE_ENABLE` | System variables | 1 |
| `MSHELL_ENV_VARIABLE_ENABLE` | Environment variables | 0 |

## Built-in Commands

| Command | Description |
|---------|-------------|
| `clean` | Clear screen |
| `version` | Show firmware version |
| `uptime` | Show system uptime |
| `time <cmd>` | Measure command execution time |
| `mdump <addr> [len]` | Dump memory contents |
| `mwrite <addr> <val>` | Write to memory |
| `vget <name>` | Get system variable |
| `vset <name> <val>` | Set system variable |
| `vlist` | List all system variables |
| `while <n> <cmd>` | Execute command n times |

## License

MIT License
