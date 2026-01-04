/**
 * @file mshell.c
 * @brief MShell - Implementation of Lightweight Embedded Shell System
 * 
 * @details
 * This file contains the complete implementation of the MShell embedded shell system.
 * It provides a high-performance command-line interface optimized for resource-constrained
 * embedded systems.
 * 
 * Key Implementation Features:
 * 
 * Hash Table Optimization:
 * - 17-slot BKDR hash table for command lookup (average O(1) performance)
 * - 7-slot hash table for environment variables
 * - Static memory pools prevent fragmentation
 * - Automatic fallback to linear search if hash tables fail
 * 
 * Memory Management:
 * - Zero malloc() usage - all memory statically allocated
 * - Command hash nodes: 64 maximum
 * - Environment hash nodes: 32 maximum  
 * - Environment variables: 16 maximum
 * - Command history: 5 commands × 64 characters each
 * 
 * Input Processing:
 * - State machine for handling escape sequences
 * - Multi-byte key sequence detection (arrows, function keys)
 * - Real-time character echo and cursor management
 * - Buffer overflow protection
 * 
 * Command System:
 * - Automatic command registration via linker sections
 * - Cross-compiler support (GCC, ARM Compiler, IAR)
 * - Argument parsing with whitespace handling
 * - Built-in commands: clean, hashtest, memstat, while, time, version, uptime,
 *   mdump, mwrite
 * 
 * Performance Characteristics:
 * - Command lookup: O(1) average, O(n) worst case
 * - Environment variable lookup: O(1) average
 * - Memory usage: ~2-4KB static RAM
 * - Code size: ~8-12KB flash (depending on enabled features)
 * 
 * @version 2.0.0
 * @date 2024
 * @author MShell Development Team
 * 
 * @note This implementation requires porting callbacks to be provided via
 *       mshell_init() for output, delay, and tick access.
 *       中文说明: 通过 mshell_init() 传入移植层回调以完成适配。
 */

#include "mshell.h"
#include <ctype.h>
#include <limits.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================*/
/*                             PORTING INTERFACE                             */
/*============================================================================*/

/**
 * @brief Default formatted output callback (no output)
 * @param format Printf-style format string
 * @param args Variable argument list
 *
 * @details Used when no porting callback is provided.
 * @note 中文说明: 未绑定输出回调时直接丢弃输出。
 */
static void mshell_port_vprintk_stub(const char *format, va_list args)
{
    (void)format;
    (void)args;
}

/**
 * @brief Default millisecond sleep callback (no delay)
 * @param ms Delay time in milliseconds
 *
 * @details Used when no porting callback is provided.
 * @note 中文说明: 未绑定延时回调时直接返回。
 */
static bool mshell_port_msleep_stub(uint32_t ms)
{
    (void)ms;
	return true;
}

/**
 * @brief Default millisecond tick callback (always zero)
 * @return Current system time in milliseconds
 *
 * @details Used when no porting callback is provided.
 * @note 中文说明: 未绑定时返回 0。
 */
static uint32_t mshell_port_get_tick_ms_stub(void)
{
    return 0U;
}

/* Porting operations bound at initialization. */
static mshell_port_ops_t mshell_port_ops = {
    .vprintk = mshell_port_vprintk_stub,
    .msleep = mshell_port_msleep_stub,
    .get_tick_ms = mshell_port_get_tick_ms_stub
};

/**
 * @brief Bind porting callbacks for MShell
 * @param ops Porting callbacks for output, delay, and tick
 *
 * @details Missing callbacks fall back to default stubs.
 * @note 中文说明: 允许部分回调为空，内部会回退到空实现。
 */
static void mshell_port_bind(const mshell_port_ops_t *ops)
{
    if (ops == NULL) {
        mshell_port_ops.vprintk = mshell_port_vprintk_stub;
        mshell_port_ops.msleep = mshell_port_msleep_stub;
        mshell_port_ops.get_tick_ms = mshell_port_get_tick_ms_stub;
        return;
    }

    mshell_port_ops.vprintk = (ops->vprintk != NULL) ?
                              ops->vprintk :
                              mshell_port_vprintk_stub;
    mshell_port_ops.msleep = (ops->msleep != NULL) ?
                             ops->msleep :
                             mshell_port_msleep_stub;
    mshell_port_ops.get_tick_ms = (ops->get_tick_ms != NULL) ?
                                  ops->get_tick_ms :
                                  mshell_port_get_tick_ms_stub;
}

/**
 * @brief Print formatted output through the MShell port layer
 * @param format Printf-style format string
 * @param ... Variable arguments for format string
 *
 * @details Forwards output to the porting vprintk callback.
 * @note 中文说明: 输出通过移植层回调转发。
 */
void mshell_printk(const char *format, ...)
{
    if (format == NULL) {
        return;
    }

    va_list args;
    va_start(args, format);
    mshell_port_ops.vprintk(format, args);
    va_end(args);
}

/**
 * @brief Delay for milliseconds through the port layer
 * @param ms Delay time in milliseconds
 *
 * @details Calls the porting msleep callback.
 * @note 中文说明: 通过移植层进行阻塞延时。
 */
static void mshell_msleep(uint32_t ms)
{
    mshell_port_ops.msleep(ms);
}

/**
 * @brief Get millisecond tick through the port layer
 * @return Current system time in milliseconds
 *
 * @details Calls the porting get_tick_ms callback.
 * @note 中文说明: 通过移植层获取毫秒计数。
 */
static uint32_t mshell_get_tick_ms(void)
{
    return mshell_port_ops.get_tick_ms();
}

/* Redirect legacy printk calls to mshell_printk. */
#define printk(...) mshell_printk(__VA_ARGS__)

/*============================================================================*/
/*                        COMPILER-SPECIFIC SECTION HANDLING                 */
/*============================================================================*/

/* ARM Compiler 5/6 (Keil MDK) linker section symbols */
#if defined(__CC_ARM) || (defined(__ARMCC_VERSION) && __ARMCC_VERSION >= 6000000)
    extern const unsigned int mshellCommand$$Base;  /* Start of mshellCommand section */
    extern const unsigned int mshellCommand$$Limit; /* End of mshellCommand section */
    mshell_command_t* _mshell_section_b = (mshell_command_t *)(&mshellCommand$$Base);
    mshell_command_t* _mshell_section_e = (mshell_command_t *)(&mshellCommand$$Limit);

/* IAR EWARM compiler section symbols */
#elif defined(__ICCARM__) || defined(__ICCRX__)
    #pragma section = "mshellCommand"    /* Define custom section */
    mshell_command_t* _mshell_section_b = (mshell_command_t *)(__section_begin("mshellCommand"));
    mshell_command_t* _mshell_section_e = (mshell_command_t *)(__section_end("mshellCommand"));

/* GCC (ARM-GCC, etc.) linker section symbols */
#elif defined(__GNUC__)
    extern const unsigned int __start_mshellCommand; /* GCC section start symbol */
    extern const unsigned int __stop_mshellCommand;  /* GCC section end symbol */
    mshell_command_t* _mshell_section_b = (mshell_command_t *)(&__start_mshellCommand);
    mshell_command_t* _mshell_section_e = (mshell_command_t *)(&__stop_mshellCommand);
#endif

/**
 * @brief Iterate through all registered commands in linker section
 * @param command_ptr Iterator variable name (mshell_command_t*)
 * @param _body Code block to execute for each command
 * 
 * @details This macro provides a safe way to iterate through all commands stored
 *          in the special linker section. Commands are automatically registered
 *          when defined with MSHELL_CMD macro.
 */
#define MSHELL_COMMAND_FOREACH(command_ptr, _body) \
    for (mshell_command_t *command_ptr = _mshell_section_b; \
        command_ptr < _mshell_section_e; command_ptr++){ \
        _body; }

/*============================================================================*/
/*                            HASH TABLE CONFIGURATION                       */
/*============================================================================*/

/** @brief Number of slots in command hash table (prime number for better distribution) */
#define HASH_TABLE_SIZE 17

/** @brief Maximum number of command hash nodes in static pool */
#define MAX_HASH_NODES 64

/** @brief Number of slots in environment variable hash table (prime number) */
#define ENV_HASH_TABLE_SIZE 7

/** @brief Maximum number of environment variable hash nodes in static pool */
#define MAX_ENV_HASH_NODES 32

/*============================================================================*/
/*                              DATA STRUCTURES                              */
/*============================================================================*/

#if MSHELL_ENV_VARIABLE_ENABLE
/**
 * @brief Environment variable storage structure
 * 
 * @details Simple key-value pair structure for storing shell environment variables.
 *          Both name and value are fixed-size to avoid dynamic allocation.
 */
typedef struct {
    char name[32];   /**< Variable name (null-terminated) */
    char value[64];  /**< Variable value (null-terminated) */
} mshell_env_variable_t;
#endif

/**
 * @brief Hash table node for command lookup
 * 
 * @details Single node in command hash table chain. Uses separate chaining
 *          to handle hash collisions. Points to command structure in linker section.
 */
typedef struct hash_node {
    mshell_command_t *command;  /**< Pointer to command structure */
    struct hash_node *next;     /**< Next node in collision chain */
} hash_node_t;

#if MSHELL_ENV_VARIABLE_ENABLE
/**
 * @brief Hash table node for environment variable lookup
 * 
 * @details Single node in environment variable hash table chain. Uses separate
 *          chaining to handle hash collisions.
 */
typedef struct env_hash_node {
    mshell_env_variable_t *env_var;  /**< Pointer to environment variable */
    struct env_hash_node *next;      /**< Next node in collision chain */
} env_hash_node_t;
#endif

/*============================================================================*/
/*                             STATIC VARIABLES                              */
/*============================================================================*/

/** @brief Command hash table array (17 slots) */
static hash_node_t *command_hash_table[HASH_TABLE_SIZE];

/** @brief Static memory pool for command hash nodes */
static hash_node_t hash_node_pool[MAX_HASH_NODES];

/** @brief Usage tracking array for command hash node pool */
static bool hash_node_used[MAX_HASH_NODES];

/** @brief Flag indicating if command hash table has been initialized */
static bool hash_table_initialized = false;

#if MSHELL_ENV_VARIABLE_ENABLE
/** @brief Environment variable hash table array (7 slots) */
static env_hash_node_t *env_hash_table[ENV_HASH_TABLE_SIZE];

/** @brief Static memory pool for environment variable hash nodes */
static env_hash_node_t env_hash_node_pool[MAX_ENV_HASH_NODES];

/** @brief Usage tracking array for environment variable hash node pool */
static bool env_hash_node_used[MAX_ENV_HASH_NODES];

/** @brief Flag indicating if environment variable hash table has been initialized */
static bool env_hash_table_initialized = false;

/*============================================================================*/
/*                           FORWARD DECLARATIONS                            */
/*============================================================================*/

static void env_hash_table_init(void);
static mshell_env_variable_t* env_hash_table_find(const char *name);
static env_hash_node_t* allocate_env_hash_node(void);
static uint32_t env_hash_bkdr(const char *str);
#endif

/*============================================================================*/
/*                           MEMORY POOL MANAGEMENT                          */
/*============================================================================*/

/**
 * @brief Allocate a command hash node from static pool
 * @return Pointer to allocated node, or NULL if pool is exhausted
 * 
 * @details Searches through the static hash node pool to find an unused node.
 *          Marks the node as used and returns a pointer to it. This provides
 *          malloc-free dynamic allocation for hash table nodes.
 * 
 * @note This function is O(n) but typically fast since pool size is small (64 nodes).
 */
static hash_node_t* allocate_hash_node(void)
{
    for (int i = 0; i < MAX_HASH_NODES; i++) {
        if (!hash_node_used[i]) {
            hash_node_used[i] = true;
            return &hash_node_pool[i];
        }
    }
    return NULL;  /* Pool exhausted */
}

#if MSHELL_ENV_VARIABLE_ENABLE
/* Allocate env hash node. */
static env_hash_node_t* allocate_env_hash_node(void)
{
    for (int i = 0; i < MAX_ENV_HASH_NODES; i++) {
        if (!env_hash_node_used[i]) {
            env_hash_node_used[i] = true;
            return &env_hash_node_pool[i];
        }
    }
    return NULL;
}

/* Handle env hash bkdr. */
static uint32_t env_hash_bkdr(const char *str)
{
    if (str == NULL) {
        return 0;
    }
    
    uint32_t seed = 131;
    uint32_t hash = 0;
    while (*str) {
        hash = hash * seed + (*str++);
    }
    return hash % ENV_HASH_TABLE_SIZE;
}
#endif

/*============================================================================*/
/*                              HASH FUNCTIONS                               */
/*============================================================================*/

/**
 * @brief BKDR hash function for command names
 * @param str Input string to hash (command name)
 * @return Hash value modulo HASH_TABLE_SIZE (0-16)
 * 
 * @details Implements the BKDR (Brian Kernighan & Dennis Ritchie) hash algorithm
 *          with seed value 131. This provides good distribution for typical command
 *          names and is fast to compute.
 * 
 * Algorithm: hash = hash * 131 + char
 * 
 * @note Returns 0 for NULL input to provide safe fallback behavior.
 *       The result is always in range [0, HASH_TABLE_SIZE-1].
 */
static uint32_t hash_bkdr(const char *str)
{
    if (str == NULL) {
        return 0;  /* Safe fallback for NULL input */
    }
    
    uint32_t seed = 131;  /* BKDR hash seed (empirically good) */
    uint32_t hash = 0;
    while (*str) {
        hash = hash * seed + (*str++);
    }
    return hash % HASH_TABLE_SIZE;  /* Constrain to table size */
}

/**
 * @brief Initialize command hash table and populate with registered commands
 * 
 * @details Performs complete hash table initialization in three phases:
 *          1. Clear hash table slots and memory pool usage flags
 *          2. Iterate through linker section to find all commands
 *          3. Hash each command name and insert into appropriate table slot
 * 
 * Hash Table Structure:
 * - 17 slots for even distribution (prime number reduces collisions)
 * - Separate chaining for collision resolution
 * - Static memory pool prevents dynamic allocation
 * 
 * @note This function includes protection against repeated initialization.
 *       It's safe to call multiple times.
 * 
 * @see MSHELL_COMMAND_FOREACH() - Macro for iterating through linker section
 * @see hash_bkdr() - Hash function used for command name mapping
 */
static void hash_table_init(void)
{
    if (hash_table_initialized) {
        return;  /* Prevent repeated initialization */
    }
    
    /* Initialize all hash table slots to NULL */
    for (int i = 0; i < HASH_TABLE_SIZE; i++) {
        command_hash_table[i] = NULL;
    }
    
    /* Initialize memory pool usage tracking */
    for (int i = 0; i < MAX_HASH_NODES; i++) {
        hash_node_used[i] = false;
    }
    
    /* Build command hash table from linker section */
    MSHELL_COMMAND_FOREACH(command_ptr, {
        uint32_t index = hash_bkdr(command_ptr->name);
        
        hash_node_t *new_node = allocate_hash_node();
        if (new_node != NULL) {
            new_node->command = command_ptr;
            new_node->next = command_hash_table[index];
            command_hash_table[index] = new_node;
        }
    });
    
    hash_table_initialized = true;
}

/**
 * @brief Find command by name using hash table lookup
 * @param name Command name to search for (null-terminated string)
 * @return Pointer to command structure if found, NULL otherwise
 * 
 * @details High-performance command lookup with automatic fallback:
 * 
 * Primary Path (Hash Table):
 * 1. Calculate hash index using BKDR algorithm
 * 2. Traverse collision chain at that index
 * 3. Compare command names for exact match
 * 
 * Fallback Path (Linear Search):
 * - Used when hash table is not initialized
 * - Iterates through entire linker section
 * - Ensures commands are always accessible
 * 
 * Performance:
 * - Hash table: O(1) average, O(k) worst case (k = chain length)
 * - Linear fallback: O(n) where n = total commands
 * 
 * @note NULL input returns NULL immediately for safety.
 */
static mshell_command_t* hash_table_find(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    
    /* Fallback to linear search if hash table not initialized */
    if (!hash_table_initialized) {
        mshell_command_t *found = NULL;
        MSHELL_COMMAND_FOREACH(command_ptr, {
            if (strcmp(command_ptr->name, name) == 0) {
                found = command_ptr;
                break;
            }
        });
        return found;
    }
    
    /* Hash table lookup path */
    uint32_t index = hash_bkdr(name);
    hash_node_t *node = command_hash_table[index];
    
    /* Traverse collision chain */
    while (node != NULL) {
        if (node->command != NULL && strcmp(node->command->name, name) == 0) {
            return node->command;
        }
        node = node->next;
    }
    return NULL;
}

#if MSHELL_BANNAR_PRINT_ENABLE
    #if 0
    static const char shell_banner_a[] = { // 分段打印可以降低printk的内存分配
        " ___ _  _ ___ _    _\r\n"
        "/ __| || | __| |  | |\r\n"
        "\\__ \\ __ | _|| |__| |__\r\n"
    };
    static const char shell_banner_b[] = { // 分段打印可以降低printk的内存分配
        "\r\n|___/_||_|___|____|____|\r\n"
        "\r\n"
        "Build: "__DATE__"\r\n"
        "\r\n"
        "> "
    };
    #else
    static const char shell_banner_a[] = { // 分段打印可以降低printk的内存分配
        "            __  _            _  _\r\n"
        " _ __ ___  / _\\| |__    ___ | || |\r\n"
        "| '_ ` _ \\ \\ \\ | '_ \\  / _ \\| || |\r\n"
    };
    static const char shell_banner_b[] = { // 分段打印可以降低printk的内存分配
        "| | | | | |_\\ \\| | | ||  __/| || |\r\n"
        "|_| |_| |_|\\__/|_| |_| \\___||_||_|\r\n"
        "\r\n"
        "A small footprint shell and powerful\r\n"
        "\r\n"
        "> "
    };
    #endif
#endif

#if MSHELL_ENV_VARIABLE_ENABLE

/* Maximum number of environment variables supported. */
#define MAX_VARIABLES 16
static mshell_env_variable_t mshell_variables[MAX_VARIABLES];
static int mshell_variable_count = 0;

/**
 * @brief Initialize environment variable hash table
 * 
 * @details Sets up 7-slot hash table for environment variables:
 *          1. Clear all hash table slots
 *          2. Initialize memory pool usage tracking  
 *          3. Hash existing environment variables into table
 * 
 * @note Includes protection against repeated initialization.
 *       Safe to call multiple times.
 */
static void env_hash_table_init(void)
{
    if (env_hash_table_initialized) {
        return;  /* Prevent repeated initialization */
    }
    
    /* Initialize environment variable hash table slots */
    for (int i = 0; i < ENV_HASH_TABLE_SIZE; i++) {
        env_hash_table[i] = NULL;
    }
    
    /* Initialize environment variable memory pool usage tracking */
    for (int i = 0; i < MAX_ENV_HASH_NODES; i++) {
        env_hash_node_used[i] = false;
    }
    
    /* Add existing environment variables to hash table */
    for (int i = 0; i < mshell_variable_count; i++) {
        uint32_t index = env_hash_bkdr(mshell_variables[i].name);
        
        env_hash_node_t *new_node = allocate_env_hash_node();
        if (new_node != NULL) {
            new_node->env_var = &mshell_variables[i];
            new_node->next = env_hash_table[index];
            env_hash_table[index] = new_node;
        }
    }
    
    env_hash_table_initialized = true;
}

/**
 * @brief Find environment variable by name using hash table lookup
 * @param name Variable name to search for
 * @return Pointer to environment variable structure if found, NULL otherwise
 * 
 * @details Optimized environment variable lookup with fallback:
 * 
 * Primary Path: Hash table lookup (O(1) average)
 * Fallback Path: Linear array search (O(n))
 * 
 * @note Automatic fallback ensures variables are always accessible
 *       even if hash table initialization fails.
 */
static mshell_env_variable_t* env_hash_table_find(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    
    /* Fallback to linear search if hash table not initialized */
    if (!env_hash_table_initialized) {
        for (int i = 0; i < mshell_variable_count; i++) {
            if (strcmp(mshell_variables[i].name, name) == 0) {
                return &mshell_variables[i];
            }
        }
        return NULL;
    }
    
    /* Hash table lookup path */
    uint32_t index = env_hash_bkdr(name);
    env_hash_node_t *node = env_hash_table[index];
    
    /* Traverse collision chain */
    while (node != NULL) {
        if (node->env_var != NULL && strcmp(node->env_var->name, name) == 0) {
            return node->env_var;
        }
        node = node->next;
    }
    return NULL;
}

/* Set mshell variable. */
void mshell_set_variable(const char *name, const char *value)
{
    if (name == NULL || value == NULL) {
        return;
    }

    /* Allow updating existing entries even when the pool is full */
    mshell_env_variable_t *existing = env_hash_table_find(name);
    if (existing != NULL) {
        strncpy(existing->value, value, sizeof(existing->value) - 1);
        existing->value[sizeof(existing->value) - 1] = '\0';
        return;
    }
    
    if (mshell_variable_count >= MAX_VARIABLES) {
        printk("error: too many variables\r\n");
        return;
    }

    /* 添加新变量 */
    strncpy(mshell_variables[mshell_variable_count].name, name, sizeof(mshell_variables[mshell_variable_count].name) - 1);
    mshell_variables[mshell_variable_count].name[sizeof(mshell_variables[mshell_variable_count].name) - 1] = '\0';
    strncpy(mshell_variables[mshell_variable_count].value, value, sizeof(mshell_variables[mshell_variable_count].value) - 1);
    mshell_variables[mshell_variable_count].value[sizeof(mshell_variables[mshell_variable_count].value) - 1] = '\0';
    
    /* 如果环境变量哈希表已初始化，将新变量加入哈希表 */
    if (env_hash_table_initialized) {
        uint32_t index = env_hash_bkdr(name);
        env_hash_node_t *new_node = allocate_env_hash_node();
        if (new_node != NULL) {
            new_node->env_var = &mshell_variables[mshell_variable_count];
            new_node->next = env_hash_table[index];
            env_hash_table[index] = new_node;
        }
    }
    
    mshell_variable_count++;
}

/* Get mshell variable. */
const char *mshell_get_variable(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    
    mshell_env_variable_t *var = env_hash_table_find(name);
    if (var != NULL) {
        return var->value;
    }
    return NULL;
}

/* Shell command handler for setenv. */
MSHELL_CMD(setenv, "set env variable")
{
    if (argc != 2) {
        printk("usage: set VAR=value\r\n");
        return;
    }

    char *eq = strchr(argv[1], '=');
    if (eq == NULL) {
        printk("error: invalid variable assignment\r\n");
        return;
    }

    *eq = '\0';
    mshell_set_variable(argv[1], eq + 1);
}

/* Shell command handler for echo. */
MSHELL_CMD(echo, "display text")
{
    for (int i = 1; i < argc; i++) {
        printk("%s", argv[i]);
        if (i < argc - 1) {
            printk(" ");
        }
    }
    printk("\r\n");
}

#endif

#define MAX_CMD_LEN 64        // 单条命令最长字符数
#define MAX_HISTORY 5        // 历史命令最多记录个数
#define MAX_ARGS 10            // 命令最多参数个数

#if MSHELL_CMD_HISTORY_ENABLE

static char cmd_history[MAX_HISTORY][MAX_CMD_LEN];     // 历史命令记录buffer
static int cmd_history_count  = 0;                     // 历史命令记录数量
static int cmd_history_windex = 0;
static int cmd_history_rindex = 0;                     // 历史命令回滚记录index

/* Add to history. */
static void add_to_history(const char *cmd)
{
    strncpy(cmd_history[cmd_history_windex], cmd, MAX_CMD_LEN - 1);
    cmd_history[cmd_history_windex][MAX_CMD_LEN - 1] = '\0';
    cmd_history_rindex = cmd_history_windex;
    
    cmd_history_windex = (cmd_history_windex + 1) % MAX_HISTORY;
    if (cmd_history_count < MAX_HISTORY) {
        cmd_history_count++;
    }
}

/* Handle history count. */
static int history_count()
{
    return cmd_history_count;
}

/* Handle history reset. */
static void history_reset()
{
    cmd_history_rindex = cmd_history_windex - 1;
    if(cmd_history_rindex < 0){
        cmd_history_rindex = cmd_history_count - 1;
    }
}

/* Handle history get prev cmd. */
static char* history_get_prev_cmd()
{
    char* cmd = cmd_history[cmd_history_rindex];
    cmd_history_rindex--;
    if(cmd_history_rindex < 0){
        cmd_history_rindex = cmd_history_count - 1;
    }
    return cmd;
}

/* Handle history get next cmd. */
static char* history_get_next_cmd()
{
    cmd_history_rindex++;
    if(cmd_history_rindex >= cmd_history_count){
        cmd_history_rindex = 0;
    }
    return cmd_history[cmd_history_rindex];
}

#endif

// 非循环命令记录模式的时候用
//static void clear_input_buffer(char *buffer, int *pos) {
//    memset(buffer, 0, MAX_CMD_LEN);
//    *pos = 0;
//}

/**
 * @brief Execute command from input string with argument parsing and variable expansion
 * @param input Input command string (will be modified during parsing)
 * 
 * @details Complete command execution pipeline:
 * 
 * 1. Variable Expansion (if enabled):
 *    - Replaces $VARNAME with environment variable values
 *    - Handles undefined variables with error messages
 *    - Prevents buffer overflow during expansion
 * 
 * 2. History Management (if enabled):
 *    - Adds non-empty commands to circular history buffer
 *    - Maintains up to MAX_HISTORY previous commands
 * 
 * 3. Argument Parsing:
 *    - Tokenizes input string by whitespace
 *    - Builds argc/argv array for command function
 *    - Limits to MAX_ARGS arguments
 * 
 * 4. Command Lookup and Execution:
 *    - Uses hash table for O(1) command lookup
 *    - Calls command's handler function with parsed arguments
 *    - Displays error for unknown commands
 * 
 * @note Input string is modified during strtok() parsing.
 * @see hash_table_find() - Used for command lookup
 */
static void command_exec(char *input)
{
    char *argv[MAX_ARGS] = {0};
    int argc = 0;
    
    #if MSHELL_ENV_VARIABLE_ENABLE
    char expanded_input[MAX_CMD_LEN] = {0};
    int expanded_pos = 0;
    
    /* === VARIABLE EXPANSION PHASE === */
    for (int i = 0; input[i] != '\0'; i++) {
        if (input[i] == '$') {
            /* Find end of variable name */
            int j = i + 1;
            while (isalnum((unsigned char)input[j]) || input[j] == '_') {
                j++;
            }

            /* Extract variable name */
            char var_name[32] = {0};
            strncpy(var_name, input + i + 1, j - (i + 1));

            /* Get variable value */
            const char *var_value = mshell_get_variable(var_name);
            if (var_value != NULL) {
                /* Copy variable value to expanded_input */
                strncpy(expanded_input + expanded_pos, var_value, MAX_CMD_LEN - expanded_pos - 1);
                expanded_pos += strlen(var_value);
            } else {
                printk("error: undefined variable: %s\r\n", var_name);
                return;
            }
            
            if (expanded_pos >= MAX_CMD_LEN - 1){
                printk("error: too long after variable expansion.\r\n");
                return;
            }

            i = j - 1; /* Skip over variable name */
        } else {
            /* Copy regular character */
            expanded_input[expanded_pos++] = input[i];
            if (expanded_pos >= MAX_CMD_LEN -1) break;
        }
    }
    expanded_input[expanded_pos] = '\0';
    #endif

    /* === HISTORY MANAGEMENT === */
    #if MSHELL_CMD_HISTORY_ENABLE
    if(strlen(input) > 0){
        add_to_history(input);
    }
    #endif
    
    /* === ARGUMENT PARSING === */
    #if MSHELL_ENV_VARIABLE_ENABLE
    char *token = strtok(expanded_input, " ");
    #else
    char *token = strtok(input, " ");
    #endif
    if(token == NULL) {
        return;  /* Empty command */
    }
    
    /* Build argc/argv array */
    argv[argc++] = token;
    while ((token = strtok(NULL, " ")) != NULL && argc < MAX_ARGS - 1) {
        argv[argc] = token;
        argc++;
    }

    /* === COMMAND LOOKUP AND EXECUTION === */
    mshell_command_t *ptr_cmd = hash_table_find(argv[0]);
    if (ptr_cmd != NULL) {
        if (ptr_cmd->handle) {
            ptr_cmd->handle(argc, argv);  /* Execute command */
        }
    } else {
        printk("Unknow Command\r\n");
    }
}

#if MSHELL_HOTKEY_ENABLE
/* Handle command exec literal. */
static void command_exec_literal(const char *literal)
{
    if (literal == NULL) {
        return;
    }

    char buffer[MAX_CMD_LEN];
    strncpy(buffer, literal, MAX_CMD_LEN - 1);
    buffer[MAX_CMD_LEN - 1] = '\0';
    command_exec(buffer);
}
#endif

#if MSHELL_AUTOCOMPLETE_ENABLE

/* Handle mshell prefix case equal. */
static bool mshell_prefix_case_equal(const char *typed, const char *candidate, size_t typed_len)
{
    for (size_t i = 0; i < typed_len; i++) {
        if (candidate[i] == '\0') {
            return false;
        }
        if (tolower((unsigned char)typed[i]) != tolower((unsigned char)candidate[i])) {
            return false;
        }
    }
    return true;
}

/* Handle command auto complete. */
static void command_auto_complete(char *cmd, int *pos)
{
    int len = strlen(cmd);
    const char *match = NULL;
    int match_count = 0;

    // 找到尽可能最长的补全字符
    char common_prefix[MAX_CMD_LEN] = {0};
    bool prefix_set = false;

    // 匹配到多个指令时的处理,找到最多的补全字符
    MSHELL_COMMAND_FOREACH(ptr_node, {
        if (mshell_prefix_case_equal(cmd, ptr_node->name, (size_t)len)) {
            match_count++;
            if (!prefix_set) {
                strncpy(common_prefix, ptr_node->name, MAX_CMD_LEN - 1);
                common_prefix[MAX_CMD_LEN - 1] = '\0';
                prefix_set = true;
            } else {
                size_t i = 0;
                while (common_prefix[i] != '\0' &&
                       ptr_node->name[i] != '\0' &&
                       tolower((unsigned char)common_prefix[i]) ==
                           tolower((unsigned char)ptr_node->name[i]))
                        {
                    i++;
                }
                common_prefix[i] = '\0';
            }
            if (match_count == 1) {
                match = ptr_node->name;
            }
        }
    });
    
    /* === COMPLETION EXECUTION === */
    if (match_count == 1) {
        /* Single match found - complete entire command */
        strncpy(cmd, match, MAX_CMD_LEN - 1);
        cmd[MAX_CMD_LEN - 1] = '\0';
        *pos = (int)strlen(cmd);
        printk("\r> %s", cmd);
    } else if (match_count > 0) {
        // 找到多条匹配指令的时候尽可能的补全最多的字符
        int remaining_len = strlen(common_prefix) - len;
        if (remaining_len > 0) {
            strncpy(cmd, common_prefix, MAX_CMD_LEN - 1);
            cmd[MAX_CMD_LEN - 1] = '\0';
            *pos = (int)strlen(cmd);
            printk("\r> %s", cmd);
            
            // 打印出相关可用的指令
            printk("\r\n available commands:\r\n");
            MSHELL_COMMAND_FOREACH(ptr_node, {
                if (mshell_prefix_case_equal(cmd, ptr_node->name, strlen(cmd))) {
                    printk("  %s\033[15G: %s\r\n",
                        ptr_node->name,
                        ptr_node->help);
                }
            });
            printk("> %s", cmd); // Reprint prompt and current input
        } else {
            // 未匹配到命令,打印出当前系统可用的全部命令
            printk("\r\n available commands:\r\n");
            MSHELL_COMMAND_FOREACH(ptr_node, {
                if (mshell_prefix_case_equal(cmd, ptr_node->name, len)) {
                    printk("  %s\033[15G: %s\r\n",
                        ptr_node->name,
                        ptr_node->help);
                }
            });
            printk("> %s", cmd);
        }
    }
}

#endif

/**
 * @brief Process single character input and handle shell interactions
 * @param c Input character from user terminal
 * 
 * @details Main input processing function that implements a complete terminal interface:
 * 
 * State Machine Features:
 * - Multi-byte escape sequence detection (arrow keys, function keys)
 * - 24-bit history buffer for key combination tracking
 * - Real-time character echo and cursor management
 * - Command buffer with overflow protection
 * 
 * Supported Key Sequences:
 * - Arrow Keys: Command history navigation (up/down), cursor movement (left/right)
 * - Function Keys: F1-F4 hotkey support
 * - Backspace: Character deletion with buffer management
 * - Tab: Auto-completion with command suggestion
 * - Enter: Command execution and history storage
 * 
 * Terminal Control:
 * - ANSI escape codes for cursor positioning
 * - Line clearing and redraw for seamless editing
 * - Character insertion/deletion at cursor position
 * 
 * @note This function maintains static state between calls - it should be called
 *       sequentially for each received character from the terminal.
 * 
 * @see command_exec() - Called when Enter key is pressed
 * @see command_auto_complete() - Called when Tab key is pressed  
 */
void mshell_process_input(char c)
{
    static uint32_t hist = 0;
    static char cmd_buffer[MAX_CMD_LEN];
    static int cmd_buffer_pos = 0;

    /* Maintain 24-bit key sequence history for escape sequence detection */
    hist = (hist << 8 | c) & 0x00FFFFFF;

    /* Process multi-byte key combinations (escape sequences) */
    switch (hist) {
        case (0x1B << 16 | 0x4F << 8 | 0x50):  // 快捷键-F1
            #if MSHELL_HOTKEY_ENABLE
            printk("pressed hotkey1(F1)\r\n");
            command_exec_literal("hotkey1");
            printk("> ");
            #endif
            break;

        case (0x1B << 16 | 0x4F << 8 | 0x51):  // 快捷键-F2
            #if MSHELL_HOTKEY_ENABLE
            printk("pressed hotkey2(F2)\r\n");
            command_exec_literal("hotkey2");
            printk("> ");
            #endif
            break;

        case (0x1B << 16 | 0x4F << 8 | 0x52):  // 快捷键-F3
            #if MSHELL_HOTKEY_ENABLE
            printk("pressed hotkey3(F3)\r\n");
            command_exec_literal("hotkey3");
            printk("> ");
            #endif
            break;

        case (0x1B << 16 | 0x4F << 8 | 0x53):  // 快捷键-F4
            #if MSHELL_HOTKEY_ENABLE
            printk("pressed hotkey4(F4)\r\n");
            command_exec_literal("hotkey4");
            printk("> ");
            #endif
            break;

        case (0x1B << 16 | 0x5B << 8 | 0x41):  // 方向键-上
            #if MSHELL_CMD_HISTORY_ENABLE
            if (history_count() > 0) {
                char *prev_cmd = history_get_prev_cmd();
                strncpy(cmd_buffer, prev_cmd, MAX_CMD_LEN - 1);
                cmd_buffer[MAX_CMD_LEN - 1] = '\0';
                cmd_buffer_pos = strlen(cmd_buffer);
                printk("\33[2K\r> %s", cmd_buffer);
            }
            #endif
            break;

        case (0x1B << 16 | 0x5B << 8 | 0x42):  // 方向键-下
            #if MSHELL_CMD_HISTORY_ENABLE
            if (history_count() > 0) {
                char *next_cmd = history_get_next_cmd();
                strncpy(cmd_buffer, next_cmd, MAX_CMD_LEN - 1);
                cmd_buffer[MAX_CMD_LEN - 1] = '\0';
                cmd_buffer_pos = strlen(cmd_buffer);
                printk("\33[2K\r> %s", cmd_buffer);
            }
            #endif
            break;

        case (0x1B << 16 | 0x5B << 8 | 0x44):  // 方向键-左
            #if MSHELL_CURSOR_SEEK_ENABLE
            if (cmd_buffer_pos > 0) {
                printk("\033[D");
                cmd_buffer_pos--;
            }
            #endif
            break;

        case (0x1B << 16 | 0x5B << 8 | 0x43):  // 方向键-右
            #if MSHELL_CURSOR_SEEK_ENABLE
            if (cmd_buffer_pos < strlen(cmd_buffer)) {
                printk("\033[C");
                cmd_buffer_pos++;
            }
            #endif
            break;

        default:  /* Process single character input */
            switch (hist & 0xFF) {
                case 0x09:  // Table键
                    #if MSHELL_AUTOCOMPLETE_ENABLE
                    command_auto_complete(cmd_buffer, &cmd_buffer_pos);
                    #endif
                    break;

                case 0x08:  // 退格键
                    #if MSHELL_CMD_HISTORY_ENABLE
                    if (cmd_buffer_pos < 2) {
                        history_reset();
                    }
                    #endif
                    if (cmd_buffer_pos > 0) {
                        int len = strlen(cmd_buffer);
                        for (int i = cmd_buffer_pos - 1; i < len; i++) {
                            cmd_buffer[i] = cmd_buffer[i + 1];
                        }
                        cmd_buffer[len - 1] = '\0';  // 字符结尾
                        cmd_buffer_pos--;

                        printk("\33[2K\r> %s", cmd_buffer);  // 清除显示并重显

                        for (int i = strlen(cmd_buffer); i > cmd_buffer_pos; i--) {
                            printk("\033[D");  // 光标位置重置
                        }
                    }
                    break;

                case '\r':
                case '\n': // 回车键
                    printk("\r\n");
                    if (strlen(cmd_buffer) > 0) {
                        command_exec(cmd_buffer);
                        cmd_buffer_pos = 0;
                        memset(cmd_buffer, 0, MAX_CMD_LEN);
                    }
                    printk("> ");
                    break;

                default:  // 字母回显
                    if (c >= 32 && c <= 126 && (hist & 0xFF00) != 0x1B00) {
                        if (cmd_buffer_pos < MAX_CMD_LEN - 1) {
                            for (int i = strlen(cmd_buffer); i >= cmd_buffer_pos; i--) {
                                cmd_buffer[i + 1] = cmd_buffer[i];
                            }
                            cmd_buffer[cmd_buffer_pos] = c;
                            cmd_buffer_pos++;

                            printk("\33[2K\r> %s", cmd_buffer);  // 清除显示并重显

                            for (int i = strlen(cmd_buffer); i > cmd_buffer_pos; i--) {
                                printk("\033[D");
                            }
                        }
                    }
                    break;
            }
            break;
    }
}

/* Shell command handler for clean. */
MSHELL_CMD(clean, "clean the screen")
{
        printk("\033[2J\033[H");
}

/* Shell command handler for hashtest. */
MSHELL_CMD(hashtest, "test hash table performance")
{
    printk("Command Hash table test:\r\n");
    
    // 测试几个命令的哈希值分布
    MSHELL_COMMAND_FOREACH(cmd_ptr, {
        uint32_t hash_val = hash_bkdr(cmd_ptr->name);
        printk("  %s -> hash[%u]\r\n", cmd_ptr->name, hash_val);
    });
    
    printk("Command lookup test:\r\n");
    mshell_command_t *found = hash_table_find("clean");
    printk("  clean: %s\r\n", found ? "found" : "not found");
    
    found = hash_table_find("nonexistent");
    printk("  nonexistent: %s\r\n", found ? "found" : "not found");
    
    #if MSHELL_ENV_VARIABLE_ENABLE
    printk("Environment Hash table test:\r\n");
    printk("  Hash table initialized: %s\r\n", env_hash_table_initialized ? "yes" : "no");
    
    // 测试环境变量查找
    const char *test_var = mshell_get_variable("PATH");
    printk("  PATH lookup: %s\r\n", test_var ? test_var : "not found");
    #endif
}

/* Shell command handler for memstat. */
MSHELL_CMD(memstat, "show memory pool statistics")
{
    int cmd_nodes_used = 0;
    int env_nodes_used = 0;
    
    // 统计命令哈希节点使用情况
    for (int i = 0; i < MAX_HASH_NODES; i++) {
        if (hash_node_used[i]) {
            cmd_nodes_used++;
        }
    }
    
    #if MSHELL_ENV_VARIABLE_ENABLE
    // 统计环境变量哈希节点使用情况
    for (int i = 0; i < MAX_ENV_HASH_NODES; i++) {
        if (env_hash_node_used[i]) {
            env_nodes_used++;
        }
    }
    #endif
    
    printk("Memory Pool Statistics:\r\n");
    printk("  Command nodes: %d/%d used\r\n", cmd_nodes_used, MAX_HASH_NODES);
    #if MSHELL_ENV_VARIABLE_ENABLE
    printk("  Env nodes: %d/%d used\r\n", env_nodes_used, MAX_ENV_HASH_NODES);
    printk("  Env variables: %d/%d used\r\n", mshell_variable_count, MAX_VARIABLES);
    #endif
    printk("  Hash tables initialized: cmd=%s", hash_table_initialized ? "yes" : "no");
    #if MSHELL_ENV_VARIABLE_ENABLE
    printk(", env=%s", env_hash_table_initialized ? "yes" : "no");
    #endif
    printk("\r\n");
}

#if MSHELL_CMD_WHILE_ENABLE

/* Shell command handler for while. */
MSHELL_CMD(while, "command while loop")
{
    cmd_handle_t cmd_handle = NULL;
    
    if(argc < 4){
        printk(" Usage: while <cmd> <times> <interval> [args...]\r\n");
        return;
    }

    int32_t loop_count = mshell_str2int32(argv[2]);
    int32_t interval_ms = mshell_str2int32(argv[3]);
    if (loop_count <= 0) {
        printk("error: times must be greater than 0\r\n");
        return;
    }
    if (interval_ms < 0) {
        printk("error: interval must be non-negative\r\n");
        return;
    }
    
    mshell_command_t *found_cmd = hash_table_find(argv[1]);
    if (found_cmd != NULL) {
        cmd_handle = found_cmd->handle;
    }

    if (cmd_handle == NULL) {
        printk("error: command '%s' not found\r\n", argv[1]);
        return;
    }

    char *inner_argv[MAX_ARGS];
    int inner_argc = 0;
    inner_argv[inner_argc++] = argv[1];
    for (int i = 4; i < argc && inner_argc < MAX_ARGS; i++) {
        inner_argv[inner_argc++] = argv[i];
    }
    if (inner_argc < (argc - 3)) {
        printk("error: too many arguments for looped command\r\n");
        return;
    }
    
    for(int i = 0; i < loop_count; ++i){
        cmd_handle(inner_argc, inner_argv);
        if (interval_ms > 0) {
            mshell_msleep(interval_ms);
        }
    }
}

#endif

#if MSHELL_CMD_TIME_ENABLE

/* Shell command handler for time. */
MSHELL_CMD(time, "execution time measure")
{
    if (argc < 2) {
        printk("usage: time <command> [args...]\r\n");
        return;
    }

    // 获取起始时间
    uint32_t start_time = mshell_get_tick_ms();

    // 构建要执行的命令字符串
    char cmd_to_exec[MAX_CMD_LEN] = {0};
    int cmd_len = 0;
    for (int i = 1; i < argc; i++) {
        int space_needed = (i > 1) ? 1 : 0;
        if (cmd_len + strlen(argv[i]) + space_needed < MAX_CMD_LEN -1){
            if(space_needed){
                cmd_to_exec[cmd_len++] = ' ';
            }
            strcpy(cmd_to_exec + cmd_len, argv[i]);
            cmd_len += strlen(argv[i]);
        } else {
            printk("command too long.\r\n");
            return;
        }
    }
    
    command_exec(cmd_to_exec);

    uint32_t end_time = mshell_get_tick_ms();
    uint32_t elapsed_time = end_time - start_time;
    printk("elapsed time: %u ms\r\n", elapsed_time);
}

#endif

#if MSHELL_CMD_VERSION_ENABLE

/**
 * @brief Shell command handler for version.
 * @details 显示固件版本信息。
 */
MSHELL_CMD(version, "show firmware version")
{
    printk("version: %s\r\n", MSHELL_FIRMWARE_VERSION);
}

#endif

#if MSHELL_CMD_UPTIME_ENABLE

/**
 * @brief Shell command handler for uptime.
 * @details 显示系统运行时间(HH:MM:SS:mmm)。
 */
MSHELL_CMD(uptime, "show system uptime")
{
    uint32_t uptime_ms = mshell_get_tick_ms();
    uint32_t total_seconds = uptime_ms / 1000U;
    uint32_t milliseconds = uptime_ms % 1000U;
    uint32_t hours = total_seconds / 3600U;
    uint32_t minutes = (total_seconds / 60U) % 60U;
    uint32_t seconds = total_seconds % 60U;

    printk("uptime: %lu:%02lu:%02lu:%03lu\r\n",
           (unsigned long)hours,
           (unsigned long)minutes,
           (unsigned long)seconds,
           (unsigned long)milliseconds);
}

#endif

/*============================================================================*/
/*                             PUBLIC API FUNCTIONS                          */
/*============================================================================*/

/**
 * @brief Initialize the MShell system
 * @param ops Porting callbacks for output, delay, and tick
 *
 * @details Performs complete shell system initialization including:
 *          1. Command hash table construction and population
 *          2. Environment variable hash table setup (if enabled)
 *          3. Memory pool initialization
 *          4. Terminal setup with banner display (if enabled)
 * 
 * This function must be called once at system startup, after all MSHELL_CMD
 * definitions are complete but before processing any user input.
 * 
 * Initialization sequence:
 * - Clear and initialize command hash table
 * - Iterate through linker section to populate command hash table
 * - Initialize environment variable hash table (if enabled)
 * - Display startup banner and prepare terminal
 * 
 * @note This function is safe to call multiple times - it includes protection
 *       against repeated initialization.
 *       中文说明: 需在此传入平台回调表。
 * 
 * @see mshell_process_input() - Call this function for each input character
 */
void mshell_init(const mshell_port_ops_t *ops)
{
    mshell_port_bind(ops);

    /* Initialize command hash table for O(1) lookup performance */
    hash_table_init();
    
    #if MSHELL_ENV_VARIABLE_ENABLE
    /* Initialize environment variable hash table */
    env_hash_table_init();
    #endif
    
    #if MSHELL_BANNAR_PRINT_ENABLE
        /* Clear screen, home cursor, enable cursor blinking */
        printk("\033[2J\033[H\033[?12h");
        /* Display startup banner */
        printk("%s", shell_banner_a);
        printk("%s", shell_banner_b);
    #endif
}

/**
 * @brief Convert string to signed 32-bit integer
 * @param str Input string to convert (null-terminated)
 * @return Converted integer value, or 0 if conversion fails
 * 
 * @details Robust string-to-integer conversion function with the following features:
 *          - Skips leading whitespace and non-digit characters
 *          - Handles optional '+' or '-' signs
 *          - Converts consecutive decimal digits
 *          - Returns 0 if any non-digit characters found after number
 * 
 * @note This function is more permissive than standard atoi() - it skips
 *       leading non-numeric characters until it finds a valid number.
 * 
 * Examples:
 * - "123" returns 123
 * - "-456" returns -456
 * - "  +789" returns 789
 * - "abc123" returns 123
 * - "123abc" returns 0 (invalid trailing characters)
 */
int32_t mshell_str2int32(const char *str)
{
    if (str == NULL || str[0] == '\0') {
        return 0;
    }

    int32_t result = 0;
    bool negative = false;
    size_t i = 0;

    /* Skip leading non-digit characters (except +/-) */
    while (str[i] != '\0' &&
           (str[i] < '0' || str[i] > '9') &&
           (str[i] != '+' && str[i] != '-')) {
        i++;
    }

    if (str[i] == '\0') {
        return 0;
    }

    /* Handle optional sign */
    if (str[i] == '-') {
        negative = true;
        i++;
    } else if (str[i] == '+') {
        i++;
    }

    if (str[i] == '\0' || str[i] < '0' || str[i] > '9') {
        return 0;
    }

    /* Convert consecutive digits */
    while (str[i] >= '0' && str[i] <= '9') {
        int digit = str[i] - '0';
        result = result * 10 + (negative ? -digit : digit);
        i++;
    }

    /* Return 0 if trailing non-digit characters found */
    if (str[i] != '\0') { return 0; }
    return result;
}

/**
 * @brief Convert string to unsigned 32-bit integer with error checking
 * @param str Input string to convert (null-terminated)
 * @param err Pointer to error code (set to 0 on success, negative on error)
 * @param base Number base (0=auto-detect, 10=decimal, 16=hexadecimal)
 * @return Converted unsigned integer value
 * 
 * @details Advanced string-to-unsigned-integer conversion with comprehensive error handling:
 * 
 * Base Detection (when base=0):
 * - "0x" or "0X" prefix: hexadecimal (base 16)
 * - Otherwise: decimal (base 10)
 * 
 * Error Codes:
 * - 0: Success
 * - -1: Empty string
 * - -2: Hexadecimal overflow
 * - -3: Decimal overflow  
 * - -4: Unsupported base
 * - -5: Invalid trailing characters
 * 
 * Features:
 * - Skips leading whitespace
 * - Automatic base detection with 0x prefix
 * - Overflow detection with ULONG_MAX return
 * - Validates entire string (no trailing garbage)
 * 
 * @note Unlike standard strtoul(), this function requires the entire string
 *       to be a valid number (no trailing non-whitespace characters).
 */
uint32_t mshell_strtoul(const char *str, int *err, int base)
{
    uint32_t result = 0;
    int i = 0;
    *err = 0;

    /* Skip leading whitespace */
    while (isspace((unsigned char)str[i])) {
        i++;
    }

    /* Check for empty string */
    if (str[i] == '\0') {
        *err = -1;
        return 0;
    }
    
    /* Auto-detect hexadecimal prefix */
    if ((base == 0 || base == 16) && str[i] == '0' && (str[i + 1] == 'x' || str[i + 1] == 'X')) {
        base = 16;
        i += 2;
    } else if (base == 0) {
        base = 10;
    }

    /* Convert hexadecimal digits */
    if (base == 16) {
        while (isxdigit((unsigned char)str[i])) {
            int digit = (isdigit((unsigned char)str[i])) ? (str[i] - '0') :
                        (isupper((unsigned char)str[i])) ? (str[i] - 'A' + 10) : (str[i] - 'a' + 10);

            /* Check for overflow */
            if (result > (ULONG_MAX - digit) / 16) {
                *err = -2;
                return ULONG_MAX;
            }

            result = result * 16 + digit;
            i++;
        }
    } 
    /* Convert decimal digits */
    else if (base == 10)
    {
        while (isdigit((unsigned char)str[i])) {
            int digit = str[i] - '0';
            /* Check for overflow */
            if (result > (ULONG_MAX - digit) / 10) {
                *err = -3;
                return ULONG_MAX;
            }
            result = result * 10 + digit;
            i++;
        }
    } else {
        /* Unsupported base */
        *err = -4;
        return 0;
    }

    /* Skip trailing whitespace */
    while(isspace((unsigned char)str[i])){
      i++;
    }
    
    /* Check for trailing non-whitespace characters */
    if (str[i] != '\0') {
        *err = -5;
        return 0;
    }

    return result;
}

/* Handle mshell parse int32 strict. */
static bool mshell_parse_int32_strict(const char *str, int32_t *value)
{
    if (str == NULL || value == NULL || *str == '\0') {
        return false;
    }

    char *endptr = NULL;
    long parsed = strtol(str, &endptr, 0);
    if (endptr == str || *endptr != '\0') {
        return false;
    }
    if (parsed < INT32_MIN || parsed > INT32_MAX) {
        return false;
    }
    *value = (int32_t)parsed;
    return true;
}

#if MSHELL_CMD_DUMP_ENABLE

/* Shell command handler for mdump. */
MSHELL_CMD(mdump, "mdump [-d|-x] <address> [length]")
{
    int base = 16;
    int addr_arg_index = 1;
    int len_arg_index = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0) {
            base = 10;
        } else if (strcmp(argv[i], "-x") == 0) {
            base = 16;
        }
    }

    while (addr_arg_index < argc && (strcmp(argv[addr_arg_index], "-d") == 0 || strcmp(argv[addr_arg_index], "-x") == 0)) {
        addr_arg_index++;
    }

    if (addr_arg_index >= argc) {
        printk("usage: mdump [-d|-x] <address> [length]\r\n");
        return;
    }

    for (int i = 1; i < argc; i++) {
        if (i != addr_arg_index && strcmp(argv[i], "-d") != 0 && strcmp(argv[i], "-x") != 0) {
            len_arg_index = i;
            break;
        }
    }

    int err = 0;
    uint32_t address = (uint32_t)mshell_strtoul(argv[addr_arg_index], &err, base);
    if (err != 0) {
        printk("error: Invalid address\r\n");
        return;
    }

    uint32_t length = 4;
    if (len_arg_index != 0) {
        length = (uint32_t)mshell_strtoul(argv[len_arg_index], &err, base);
        if (err != 0) {
            printk("error: invalid length\r\n");
            return;
        }
    }
    if (length == 0) {
        printk("error: length must be greater than 0\r\n");
        return;
    }

    if (length > 64) {
        printk("error: maximum length is 64 bytes\r\n");
        return;
    }
    printk("Address     Data\r\n");
    printk("----------  --------\r\n");
    for (uint32_t i = 0; i < ((length + 3) & ~3); i += 4) {
        printk("0x%08X: ", address + i);
        if(i < length){
          volatile uint32_t *ptr = (volatile uint32_t *)(address + i);
          printk("0x%08X", *ptr);
        }
        printk("\r\n");
    }
}

#endif

#if MSHELL_CMD_MWRITE_ENABLE

/* Shell command handler for mwrite. */
MSHELL_CMD(mwrite, "mwrite [-b|-h|-w] <address> <value> ...")
{
    int base = 16;
    int width = 4;
    int addr_arg_index = 1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-b") == 0) {
            width = 1;
            addr_arg_index++;
        } else if (strcmp(argv[i], "-h") == 0) {
            width = 2;
            addr_arg_index++;
        } else if (strcmp(argv[i], "-w") == 0) {
            width = 4;
            addr_arg_index++;
        } else if (strcmp(argv[i], "-d") == 0) {
            base = 10;
        } else if (strcmp(argv[i], "-x") == 0) {
            base = 16;
        } else {
            break;
        }
    }

    if (argc < addr_arg_index + 2) {
        printk("usage: mwrite [-b|-h|-w] <address> <value> ...\r\n");
        return;
    }

    int err = 0;
    uint32_t address = (uint32_t)mshell_strtoul(argv[addr_arg_index], &err, base);
    if (err != 0) {
        printk("error: invalid address\r\n");
        return;
    }

    if ((width == 2 && (address & 1) != 0) || (width == 4 && (address & 3) != 0)) {
        printk("error: address is not aligned\r\n");
        return;
    }

    for (int i = addr_arg_index + 1; i < argc; i++) {
        uint32_t value = (uint32_t)mshell_strtoul(argv[i], &err, base);
        if (err != 0) {
            printk("error: invalid value: %s\r\n", argv[i]);
            return;
        }

        switch (width) {
        case 1:
            *((volatile uint8_t *)address) = (uint8_t)value;
            address += 1;
            break;
        case 2:
            *((volatile uint16_t *)address) = (uint16_t)value;
            address += 2;
            break;
        case 4:
            *((volatile uint32_t *)address) = value;
            address += 4;
            break;
        }
    }
}

#endif

#if MSHELL_SYS_VARIABLE_ENABLE
#if defined(__CC_ARM) || (defined(__ARMCC_VERSION) && __ARMCC_VERSION >= 6000000)
    extern const unsigned int mshell_vars$$Base;
    extern const unsigned int mshell_vars$$Limit;
/* Iterate over all MShell variables in the linker section (ARMCC). */
#define MSHELL_VAR_FOREACH(var_ptr, _body) \
        for (mshell_variable_t *var_ptr = (mshell_variable_t*)(&mshell_vars$$Base); \
        var_ptr < (mshell_variable_t*)(&mshell_vars$$Limit); \
            var_ptr++) { \
            _body; \
        }
#elif defined(__ICCARM__) || defined(__ICCRX__)
    #pragma section = "mshell_vars"
    /* Iterate over all MShell variables in the IAR section. */
    #define MSHELL_VAR_FOREACH(var_ptr, _body) \
        for (mshell_variable_t *var_ptr = (mshell_variable_t *)(__section_begin("mshell_vars")); \
             var_ptr < (mshell_variable_t *)(__section_end("mshell_vars")); \
             var_ptr++) { \
            _body; \
        }
#elif defined(__GNUC__)
    extern const unsigned int __start_mshell_vars;
    extern const unsigned int __stop_mshell_vars;
  /* Iterate over all MShell variables in the GNU linker section. */
  #define MSHELL_VAR_FOREACH(var_ptr, _body) \
        for (mshell_variable_t *var_ptr = (mshell_variable_t *)(&__start_mshell_vars); \
             var_ptr < (mshell_variable_t *)(&__stop_mshell_vars); \
             var_ptr++) { \
            _body; \
        }
#endif

/* Find variable. */
static mshell_variable_t *find_variable(const char *name)
{
    mshell_variable_t *var = NULL;
    MSHELL_VAR_FOREACH(pvar, {
        if (strcmp(pvar->name, name) == 0) {
            var = pvar;
            break;
        }
    });
    return var;
}

/* Get mshell variable value. */
static bool mshell_get_variable_value(mshell_variable_t *var, void *value)
{
    if (var == NULL || value == NULL) { return false; }
    switch (var->type) {
        case MSHELL_VAR_UINT8:
            *((uint8_t *)value) = *((uint8_t *)var->address);
            break;
        case MSHELL_VAR_UINT16:
            *((uint16_t *)value) = *((uint16_t *)var->address);
            break;
        case MSHELL_VAR_UINT32:
            *((uint32_t *)value) = *((uint32_t *)var->address);
            break;
        case MSHELL_VAR_INT8:
            *((int8_t *)value) = *((int8_t *)var->address);
            break;
        case MSHELL_VAR_INT16:
            *((int16_t *)value) = *((int16_t *)var->address);
            break;
        case MSHELL_VAR_INT32:
            *((int32_t *)value) = *((int32_t *)var->address);
            break;
        default:
            return false;
    }
    return true;
}

/* Set mshell variable value. */
static bool mshell_set_variable_value(mshell_variable_t *var, const void *value)
{
    if (var == NULL || value == NULL || var->readonly) { return false; }
    switch (var->type) {
        case MSHELL_VAR_UINT8:
            *((uint8_t *)var->address) = *((const uint8_t *)value);
            break;
        case MSHELL_VAR_UINT16:
            *((uint16_t *)var->address) = *((const uint16_t *)value);
            break;
        case MSHELL_VAR_UINT32:
            *((uint32_t *)var->address) = *((const uint32_t *)value);
            break;
         case MSHELL_VAR_INT8:
            *((int8_t *)var->address) = *((const int8_t *)value);
            break;
        case MSHELL_VAR_INT16:
            *((int16_t *)var->address) = *((const int16_t *)value);
            break;
        case MSHELL_VAR_INT32:
            *((int32_t *)var->address) = *((const int32_t *)value);
            break;
        default:
            return false;
    }
    return true;
}

/* Shell command handler for vget. */
MSHELL_CMD(vget, "get the variable value")
{
    if (argc != 2) {
        printk("usage: get <variable_name>\r\n");
        return;
    }

    mshell_variable_t *var = find_variable(argv[1]);
    if (var == NULL) {
        printk("error: variable '%s' not found\r\n", argv[1]);
        return;
    }

    switch(var->type){
        case MSHELL_VAR_UINT8: {
            uint8_t value;
            if (mshell_get_variable_value(var, &value)) {
                printk("%s \033[15G= Decimal: %u, Hex: %X\r\n",
                       var->name, (unsigned)value, (unsigned)value);
            } else {
                printk("error: could not read variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_UINT16: {
            uint16_t value;
            if (mshell_get_variable_value(var, &value)) {
                printk("%s \033[15G= Decimal: %u, Hex: %X\r\n",
                       var->name, (unsigned)value, (unsigned)value);
            } else {
                printk("error: could not read variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_UINT32: {
            uint32_t value;
            if (mshell_get_variable_value(var, &value)) {
                printk("%s \033[15G= Decimal: %lu, Hex: %lX\r\n",
                       var->name, (unsigned long)value, (unsigned long)value);
            } else {
                printk("error: could not read variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_INT8: {
            int8_t value;
            if (mshell_get_variable_value(var, &value)) {
                printk("%s \033[15G= Decimal: %d, Hex: %X\r\n",
                       var->name, (int)value, (unsigned)((uint8_t)value));
            } else {
                printk("error: could not read variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_INT16: {
            int16_t value;
            if (mshell_get_variable_value(var, &value)) {
                printk("%s \033[15G= Decimal: %d, Hex: %X\r\n",
                       var->name, (int)value, (unsigned)((uint16_t)value));
            } else {
                printk("error: could not read variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_INT32: {
            int32_t value;
            if (mshell_get_variable_value(var, &value)) {
                printk("%s \033[15G= Decimal: %ld, Hex: %lX\r\n",
                       var->name, (long)value, (unsigned long)(uint32_t)value);
            } else {
                printk("error: could not read variable '%s'\r\n", var->name);
            }
            break;
        }
        default:
            printk("error: unsupported variable type\r\n");
            break;
    }
}

/* Shell command handler for vset. */
MSHELL_CMD(vset, "set the variable value")
{
    if (argc != 3) {
        printk("usage: setvar <variable_name> <value>\r\n");
        return;
    }

    mshell_variable_t *var = find_variable(argv[1]);
    if (var == NULL) {
        printk("error: variable '%s' not found\r\n", argv[1]);
        return;
    }

    if (var->readonly) {
        printk("error: variable '%s' is read-only\r\n", var->name);
        return;
    }
    switch(var->type){
        case MSHELL_VAR_UINT8: {
            int err = 0;
            uint32_t parsed = mshell_strtoul(argv[2], &err, 0);
            if (err != 0 || parsed > UINT8_MAX) {
                printk("error: Invalid value format\r\n");
                return;
            }
            uint8_t value = (uint8_t)parsed;
            if (mshell_set_variable_value(var, &value)) {
                printk("%s \033[15Gset to Decimal: %u, Hex: %X\r\n",
                       var->name, (unsigned)value, (unsigned)value);
            } else {
                printk("error: could not set variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_UINT16: {
            int err = 0;
            uint32_t parsed = mshell_strtoul(argv[2], &err, 0);
            if (err != 0 || parsed > UINT16_MAX) {
                printk("error: Invalid value format\r\n");
                return;
            }
            uint16_t value = (uint16_t)parsed;
            if (mshell_set_variable_value(var, &value)) {
                printk("%s \033[15Gset to Decimal: %u, Hex: %X\r\n",
                       var->name, (unsigned)value, (unsigned)value);
            } else {
                printk("error: could not set variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_UINT32: {
            int err = 0;
            uint32_t value = mshell_strtoul(argv[2], &err, 0);
            if (err != 0) {
                printk("error: Invalid value format\r\n");
                return;
            }
            if (mshell_set_variable_value(var, &value)) {
                printk("%s \033[15Gset to Decimal: %lu, Hex: %lX\r\n",
                       var->name, (unsigned long)value, (unsigned long)value);
            } else {
                printk("error: could not set variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_INT8: {
            int32_t parsed;
            if (!mshell_parse_int32_strict(argv[2], &parsed) ||
                parsed < INT8_MIN || parsed > INT8_MAX) {
                printk("error: Invalid value format\r\n");
                return;
            }
            int8_t value = (int8_t)parsed;
            if (mshell_set_variable_value(var, &value)) {
                printk("%s \033[15Gset to Decimal: %d, Hex: %X\r\n",
                       var->name, (int)value, (unsigned)((uint8_t)value));
            } else {
                printk("error: could not set variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_INT16: {
            int32_t parsed;
            if (!mshell_parse_int32_strict(argv[2], &parsed) ||
                parsed < INT16_MIN || parsed > INT16_MAX) {
                printk("error: Invalid value format\r\n");
                return;
            }
            int16_t value = (int16_t)parsed;
            if (mshell_set_variable_value(var, &value)) {
                printk("%s \033[15Gset to Decimal: %d, Hex: %X\r\n",
                       var->name, (int)value, (unsigned)((uint16_t)value));
            } else {
                printk("error: could not set variable '%s'\r\n", var->name);
            }
            break;
        }
        case MSHELL_VAR_INT32: {
            int32_t value;
            if (!mshell_parse_int32_strict(argv[2], &value)) {
                printk("error: Invalid value format\r\n");
                return;
            }
            if (mshell_set_variable_value(var, &value)) {
                printk("%s \033[15Gset to Decimal: %ld, Hex: %lX\r\n",
                       var->name, (long)value, (unsigned long)(uint32_t)value);
            } else {
                printk("error: could not set variable '%s'\r\n", var->name);
            }
            break;
        }
        default:
            printk("error: unsupported variable type\r\n");
            break;
    }
}

/* Shell command handler for vlist. */
MSHELL_CMD(vlist, "list all variable")
{
    printk("list all variable:\r\n");
    MSHELL_VAR_FOREACH(var_ptr, {
        switch (var_ptr->type) {
            case MSHELL_VAR_UINT8: {
                uint8_t value;
                if (mshell_get_variable_value(var_ptr, &value)) {
                    printk("%s\033[15G= Decimal: %u, Hex: %X\r\n",
                           var_ptr->name, (unsigned)value, (unsigned)value);
                } else {
                    printk("error: could not read variable '%s'\r\n",var_ptr->name);
                }
                break;
            }
            case MSHELL_VAR_UINT16: {
                uint16_t value;
                if (mshell_get_variable_value(var_ptr, &value)) {
                    printk("%s\033[15G= Decimal: %u, Hex: %X\r\n",
                           var_ptr->name, (unsigned)value, (unsigned)value);
                } else {
                    printk("error: could not read variable '%s'\r\n",var_ptr->name);
                }
                break;
            }
            case MSHELL_VAR_UINT32: {
                uint32_t value;
                if (mshell_get_variable_value(var_ptr, &value)) {
                    printk("%s\033[15G= Decimal: %lu, Hex: %lX\r\n",
                           var_ptr->name, (unsigned long)value, (unsigned long)value);
                } else {
                    printk("error: could not read variable '%s'\r\n",var_ptr->name);
                }
                break;
            }
            case MSHELL_VAR_INT8: {
                int8_t value;
                if (mshell_get_variable_value(var_ptr, &value)) {
                    printk("%s\033[15G= Decimal: %d, Hex: %X\r\n",
                           var_ptr->name, (int)value, (unsigned)((uint8_t)value));
                } else {
                    printk("error: could not read variable '%s'\r\n",var_ptr->name);
                }
                break;
            }
            case MSHELL_VAR_INT16: {
                int16_t value;
                if (mshell_get_variable_value(var_ptr, &value)) {
                    printk("%s\033[15G= Decimal: %d, Hex: %X\r\n",
                           var_ptr->name, (int)value, (unsigned)((uint16_t)value));
                } else {
                    printk("error: could not read variable '%s'\r\n",var_ptr->name);
                }
                break;
            }
            case MSHELL_VAR_INT32: {
                int32_t value;
                if (mshell_get_variable_value(var_ptr, &value)) {
                    printk("%s\033[15G= Decimal: %ld, Hex: %lX\r\n",
                           var_ptr->name, (long)value, (unsigned long)(uint32_t)value);
                } else {
                    printk("error: could not read variable '%s'\r\n",var_ptr->name);
                }
                break;
            }
            default:
                printk("error: unsupported variable type '%s'\r\n", var_ptr->name);
                break;
        }
    });
}

#endif

#ifdef __cplusplus
}
#endif
