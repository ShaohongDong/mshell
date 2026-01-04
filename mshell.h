/**
 * @file mshell.h
 * @brief MShell - A Lightweight Embedded Shell System with Hash-optimized Command Lookup
 * 
 * @details
 * MShell is a powerful, lightweight shell system designed for embedded systems.
 * It provides a feature-rich command-line interface with the following capabilities:
 * 
 * Core Features:
 * - Hash table optimized command lookup (O(1) average performance)
 * - Tab completion with case-insensitive matching
 * - Command history with up/down arrow navigation
 * - Environment variable support with expansion
 * - System variable management with type safety
 * - Memory dump and write utilities
 * - Command timing measurement
 * - Hotkey support (F1-F4)
 * - Cursor navigation (left/right arrows)
 * - Static memory pool allocation (no malloc dependency)
 * 
 * Performance Optimizations:
 * - 17-slot hash table for command lookup
 * - 7-slot hash table for environment variables
 * - Static memory pools prevent fragmentation
 * - Fallback to linear search if hash tables fail
 * 
 * Compiler Support:
 * - ARM Compiler 5/6 (Keil MDK)
 * - IAR EWARM
 * - GCC (ARM-GCC, etc.)
 * 
 * Memory Usage:
 * - Command hash nodes: 64 nodes maximum
 * - Environment hash nodes: 32 nodes maximum
 * - Environment variables: 16 variables maximum
 * - Command history: 5 commands, 64 chars each
 * - Total static memory: ~2-4KB (depending on configuration)
 * 
 * @version 2.0.0
 * @date 2024
 * @author MShell Development Team
 * 
 * @note This library requires the user to provide porting callbacks via
 *       mshell_init() for output, delay, and tick access.
 * 
 * @example
 * @code
 * // Initialize the shell
 * mshell_port_ops_t ops = { 0 };
 * ops.vprintk = platform_vprintk;
 * ops.msleep = platform_msleep;
 * ops.get_tick_ms = platform_get_tick_ms;
 * mshell_init(&ops);
 * 
 * // Process input characters (typically called from UART interrupt)
 * void uart_rx_handler(char c) {
 *     mshell_process_input(c);
 * }
 * 
 * // Define a custom command
 * MSHELL_CMD(hello, "print hello message")
 * {
 *     mshell_printk("Hello, World!\r\n");
 * }
 * @endcode
 */

/* Include guard for mshell.h. */
#ifndef __LIB_MSHELL_H__
#define __LIB_MSHELL_H__ /* Include guard. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>

/**
 * @defgroup MSHELL_CONFIG MShell Configuration Macros
 * @brief Configuration flags to enable/disable specific features
 * @{
 */

/** @brief Enable tab completion functionality (1=enabled, 0=disabled) */
#define MSHELL_AUTOCOMPLETE_ENABLE    1

/** @brief Enable command history with up/down arrows (1=enabled, 0=disabled) */
#define MSHELL_CMD_HISTORY_ENABLE    1

/** @brief Enable cursor navigation with left/right arrows (1=enabled, 0=disabled) */
#define MSHELL_CURSOR_SEEK_ENABLE    1

/** @brief Enable startup banner display (1=enabled, 0=disabled) */
#define MSHELL_BANNAR_PRINT_ENABLE    1

/** @brief Enable 'while' command for command loops (1=enabled, 0=disabled) */
#define MSHELL_CMD_WHILE_ENABLE        1

/** @brief Enable hotkey support F1-F4 (1=enabled, 0=disabled) */
#define MSHELL_HOTKEY_ENABLE        1

/** @brief Enable environment variables (1=enabled, 0=disabled) */
#define MSHELL_ENV_VARIABLE_ENABLE    0

/** @brief Enable 'time' command for execution timing (1=enabled, 0=disabled) */
#define MSHELL_CMD_TIME_ENABLE        1

/** @brief Enable 'version' command for firmware version display (1=enabled, 0=disabled) */
#define MSHELL_CMD_VERSION_ENABLE        1

/** @brief Enable 'uptime' command for system uptime display (1=enabled, 0=disabled) */
#define MSHELL_CMD_UPTIME_ENABLE        1

/** @brief Enable 'mdump' command for memory dumping (1=enabled, 0=disabled) */ 
#define MSHELL_CMD_DUMP_ENABLE        1

/** @brief Enable 'mwrite' command for memory writing (1=enabled, 0=disabled) */
#define MSHELL_CMD_MWRITE_ENABLE    1

/** @brief Enable system variable management (1=enabled, 0=disabled) */
#define MSHELL_SYS_VARIABLE_ENABLE    1

/** @brief Firmware version string for 'version' command output. */
#ifndef MSHELL_FIRMWARE_VERSION
#define MSHELL_FIRMWARE_VERSION "0.1.0"
#endif

/** @} */

/**
 * @defgroup MSHELL_TYPES MShell Type Definitions
 * @brief Core data types and structures used by MShell
 * @{
 */

/**
 * @brief Command handler function pointer type
 * @param argc Number of arguments (including command name)
 * @param argv Array of argument strings
 * 
 * @details This function pointer type defines the signature for command handler functions.
 *          The first argument (argv[0]) is always the command name itself.
 */
typedef void (*cmd_handle_t)(int argc, char** argv);

/**
 * @brief Command definition structure
 * 
 * @details This structure defines a shell command with its name, help text, and handler function.
 *          Commands are automatically registered using the MSHELL_CMD macro and stored in a 
 *          special linker section for efficient access.
 */
typedef struct {
    char *name;           /**< Command name (null-terminated string) */
    char *help;           /**< Help text describing the command */
    cmd_handle_t handle;  /**< Function pointer to command handler */
} mshell_command_t;

/**
 * @brief Porting callback for formatted output
 * @param format Printf-style format string
 * @param args Variable argument list
 *
 * @details This callback is used by MShell for all formatted output.
 */
typedef void (*mshell_vprintk_t)(const char *format, va_list args);

/**
 * @brief Porting callback for millisecond sleep
 * @param ms Delay time in milliseconds
 *
 * @details Used by the MShell "while" command for timed loops.
 */
typedef bool (*mshell_msleep_t)(uint32_t ms);

/**
 * @brief Porting callback for millisecond tick
 * @return Current system time in milliseconds
 *
 * @details Used by the MShell "time" and "uptime" commands.
 */
typedef uint32_t (*mshell_get_tick_ms_t)(void);

/**
 * @brief Porting operations table for MShell
 *
 * @details Provide callbacks for output, delay, and tick access.
 */
typedef struct {
    mshell_vprintk_t vprintk;          /**< Formatted output callback */
    mshell_msleep_t msleep;            /**< Millisecond sleep callback */
    mshell_get_tick_ms_t get_tick_ms;  /**< Millisecond tick callback */
} mshell_port_ops_t;

/** @brief Attribute to ensure symbol is not optimized away */
#define MSHELL_USED                __attribute__((used))

/** @brief Attribute to place symbol in specific linker section with alignment */
#define MSHELL_SECTION(x)        __attribute__((section(x), aligned(4)))

/**
 * @brief Define a shell command with inline handler code
 * 
 * @param _name Command name (identifier, not string)
 * @param _help Help text string describing the command
 * 
 * @details This macro creates a command handler function and registers it in the
 *          shell's command table. The command is automatically available after
 *          mshell_init() is called.
 * 
 * @note IAR compiler cannot define functions inside other functions, so this macro
 *       creates the handler at global scope. Works with GCC, MDK, and IAR.
 * 
 * @example
 * @code
 * MSHELL_CMD(hello, "print hello message")
 * {
 *     mshell_printk("Hello, World!\r\n");
 * }
 * 
 * MSHELL_CMD(add, "add two numbers")
 * {
 *     if (argc != 3) {
 *         mshell_printk("Usage: add <num1> <num2>\r\n");
 *         return;
 *     }
 *     int a = atoi(argv[1]);
 *     int b = atoi(argv[2]);
 *     mshell_printk("Result: %d\r\n", a + b);
 * }
 * @endcode
 */
/**
 * @brief Declare and register a shell command with a strong handler symbol.
 * @param _name Command name used for lookup and symbol naming.
 * @param _help Help text displayed in the command list.
 */
#define MSHELL_CMD(_name, _help) \
    void mshell_handle_##_name(int argc, char **argv); \
            MSHELL_USED const mshell_command_t \
            mshell_command_##_name MSHELL_SECTION("mshellCommand") = { \
                .name = #_name, \
                    .help = _help, \
                .handle = mshell_handle_##_name \
            }; \
    void mshell_handle_##_name(int argc, char **argv)

/**
 * @brief Declare and register a shell command with weak symbols.
 * @param _name Command name used for lookup and symbol naming.
 * @param _help Help text displayed in the command list.
 */
#define MSHELL_CMD_WEAK(_name, _help) \
    __attribute__((__weak__)) \
    void mshell_handle_##_name(int argc, char **argv); \
            MSHELL_USED const mshell_command_t \
            __attribute__((__weak__)) \
                mshell_command_##_name MSHELL_SECTION("mshellCommand") = { \
                .name = #_name, \
                    .help = _help, \
                .handle = mshell_handle_##_name \
            }; \
    __attribute__((__weak__)) \
    void mshell_handle_##_name(int argc, char **argv)

/* Log an informational message with the MShell prefix. */
#define MSHELL_LOG_INF(fmt, ...) \
    mshell_printk("[INF] " fmt "\r\n", ##__VA_ARGS__)

/* Log a warning message with a highlighted prefix. */
#define MSHELL_LOG_WRN(fmt, ...) \
    mshell_printk("\033[33m[WRN] " fmt "\033[39m\r\n", ##__VA_ARGS__)

/* Log an error message with a highlighted prefix. */
#define MSHELL_LOG_ERR(fmt, ...) \
    mshell_printk("\033[31m[ERR] " fmt "\033[39m\r\n", ##__VA_ARGS__)
        
/* Emit a hex dump at info level. */
#define MSHELL_HEXDUMP_INF(buf, len) \
do { \
    mshell_printk("[INF] hex dump:"); \
    int line; \
    for(line = 0 ; line < len / 8; ++line){ \
        mshell_printk("\r\n%02X: %02X %02X %02X %02X %02X %02X %02X %02X", line, \
            ((uint8_t*)buf)[line*8+0], ((uint8_t*)buf)[line*8+1], \
            ((uint8_t*)buf)[line*8+2], ((uint8_t*)buf)[line*8+3], \
            ((uint8_t*)buf)[line*8+4], ((uint8_t*)buf)[line*8+5], \
            ((uint8_t*)buf)[line*8+6], ((uint8_t*)buf)[line*8+7]); \
    } \
    for(int j = 0; j < len - line * 8; ++j){ \
        if(j == 0) mshell_printk("\r\n%02X: ", line); \
        mshell_printk("%02X ",((uint8_t*)buf)[line*8+j]); \
    } \
    mshell_printk("\r\n> "); \
} while(0)

/* Emit a hex dump at warning level. */
#define MSHELL_HEXDUMP_WRN(buf, len) \
do { \
    mshell_printk("\033[33m[WRN] hex dump:"); \
    int line; \
    for(line = 0 ; line < len / 8; ++line){ \
        mshell_printk("\r\n%02X: %02X %02X %02X %02X %02X %02X %02X %02X", line, \
            ((uint8_t*)buf)[line*8+0], ((uint8_t*)buf)[line*8+1], \
            ((uint8_t*)buf)[line*8+2], ((uint8_t*)buf)[line*8+3], \
            ((uint8_t*)buf)[line*8+4], ((uint8_t*)buf)[line*8+5], \
            ((uint8_t*)buf)[line*8+6], ((uint8_t*)buf)[line*8+7]); \
    } \
    for(int j = 0; j < len - line * 8; ++j){ \
        if(j == 0) mshell_printk("\r\n%02X: ", line); \
        mshell_printk("%02X ",((uint8_t*)buf)[line*8+j]); \
    } \
    mshell_printk("\033[39m\r\n> "); \
} while(0)

/* Emit a hex dump at error level. */
#define MSHELL_HEXDUMP_ERR(buf, len) \
do { \
    mshell_printk("\033[31m[WRN] hex dump:"); \
    int line; \
    for(line = 0 ; line < len / 8; ++line){ \
        mshell_printk("\r\n%02X: %02X %02X %02X %02X %02X %02X %02X %02X", line, \
            ((uint8_t*)buf)[line*8+0], ((uint8_t*)buf)[line*8+1], \
            ((uint8_t*)buf)[line*8+2], ((uint8_t*)buf)[line*8+3], \
            ((uint8_t*)buf)[line*8+4], ((uint8_t*)buf)[line*8+5], \
            ((uint8_t*)buf)[line*8+6], ((uint8_t*)buf)[line*8+7]); \
    } \
    for(int j = 0; j < len - line * 8; ++j){ \
        if(j == 0) mshell_printk("\r\n%02X: ", line); \
        mshell_printk("%02X ",((uint8_t*)buf)[line*8+j]); \
    } \
    mshell_printk("\033[39m\r\n> "); \
} while(0)

/** @} */

/**
 * @defgroup MSHELL_FUNCTIONS MShell Public Functions
 * @brief Public API functions for MShell
 * @{
 */

/**
 * @brief Convert string to 32-bit signed integer
 * 
 * @param str Input string to convert
 * @return Converted integer value, or 0 if conversion fails
 * 
 * @details Converts a decimal string to int32_t. Handles leading whitespace,
 *          optional sign (+/-), and validates that the entire string is consumed.
 *          Returns 0 if any non-digit characters are found after the number.
 */
int32_t mshell_str2int32(const char *str);

/**
 * @brief Convert string to unsigned long with error checking
 * 
 * @param str Input string to convert
 * @param err Pointer to error code (output parameter)
 * @param base Number base (0=auto, 10=decimal, 16=hexadecimal)
 * @return Converted value, or ULONG_MAX on overflow
 * 
 * @details Advanced string to number conversion with comprehensive error checking.
 *          Supports automatic base detection (0x prefix for hex), overflow detection,
 *          and detailed error reporting.
 * 
 * Error codes:
 * - 0: Success
 * - -1: Empty string
 * - -2: Hexadecimal overflow
 * - -3: Decimal overflow  
 * - -4: Unsupported base
 * - -5: Invalid characters in string
 */
uint32_t mshell_strtoul(const char *str, int *err, int base);

/**
 * @brief Print formatted output through the MShell port layer
 * @param format Printf-style format string
 * @param ... Variable arguments for format string
 *
 * @details This function forwards output to the porting vprintk callback.
 */
void mshell_printk(const char *format, ...);

/**
 * @brief Process a single input character
 * 
 * @param c Character received from input source (typically UART)
 * 
 * @details This is the main input processing function. Call this function for each
 *          character received from the user interface. It handles:
 *          - Regular character input and editing
 *          - Special key sequences (arrows, function keys, etc.)
 *          - Command execution when Enter is pressed
 *          - Tab completion
 *          - Command history navigation
 * 
 * @note This function should be called from your UART receive interrupt or
 *       main loop character processing routine.
 */
void mshell_process_input(char c);

/**
 * @brief Initialize the MShell system
 * @param ops Porting callbacks for output, delay, and tick access
 *
 * @details Performs complete shell initialization including:
 *          - Hash table construction for fast command lookup
 *          - Environment variable hash table setup
 *          - Memory pool initialization
 *          - Banner display (if enabled)
 *          - Terminal setup and cursor positioning
 * 
 * @note Call this function once at system startup before processing any input. 
 *       Must be called after all MSHELL_CMD definitions are complete.
 */
void mshell_init(const mshell_port_ops_t *ops);

#if MSHELL_ENV_VARIABLE_ENABLE
/**
 * @brief Set an environment variable value in the MShell store.
 *
 * @param name Variable name to create or update.
 * @param value Null-terminated string value to store.
 */
void mshell_set_variable(const char *name, const char *value);

/**
 * @brief Get the value of an environment variable by name.
 *
 * @param name Variable name to look up.
 * @return Pointer to the stored value string, or NULL if not found.
 */
const char *mshell_get_variable(const char *name);
#endif

typedef enum {
    MSHELL_VAR_UINT8,
    MSHELL_VAR_UINT16,
    MSHELL_VAR_UINT32,
    MSHELL_VAR_INT8,
    MSHELL_VAR_INT16,
    MSHELL_VAR_INT32,
} mshell_var_type_t;

typedef struct {
    const char *name;
    void *address;
    mshell_var_type_t type;
    uint32_t readonly;
} mshell_variable_t;

/* Define a system variable descriptor in the mshell_vars linker section. */
#define MSHELL_VAR_DEF(_type, _var, _readonly) \
    static mshell_variable_t __mshell_var_##_var \
    __attribute__((used, section("mshell_vars"))) = { \
        .name = #_var, \
        .address = &_var, \
        .type = _type, \
        .readonly = _readonly \
    };

/* Declare a read-only MShell variable. */
#define MSHELL_VAR_RO(type, var) MSHELL_VAR_DEF(type, var, true)
/* Declare a read-write MShell variable. */
#define MSHELL_VAR_RW(type, var) MSHELL_VAR_DEF(type, var, false)

#endif // __LIB_MSHELL_H__
