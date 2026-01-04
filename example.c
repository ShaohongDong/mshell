#include "main.h"
#include "driver_init_auto.h"
#include "test_framework.h"
#include "coroutine.h"
#include "mshell.h"

/* Queue for UART RX bytes. */
COROUTINE_QUEUE_STATIC(q1, 8, 1);

/**
 * @brief UART RX callback for enqueuing bytes.
 */
void uart_logger_rx_byte_callback(uint8_t data) {
    coroutine_queue_send(&q1, &data, 1, 0);
}

/**
 * @brief Coroutine that feeds mshell input from the queue.
 */
COROUTINE_CREATE_STATIC(shell, 256, NULL) {
    uint8_t item;
    uint16_t out_size;

    for (;;) {
        coroutine_queue_receive(&q1, &item, 1, &out_size, COROUTINE_WAIT_FOREVER);
        mshell_process_input(item);
    }
}

/**
 * @brief mshell command for reporting coroutine stack usage.
 */
MSHELL_CMD(stack, "stack usage") {
    coroutine_stack_usage_t usage;

    coroutine_get_stack_usage(&shell, &usage);
    printk("co shell: %02d%%\r\n", usage.high_water_percent);
}

/**
 * @brief mshell command for triggering a system reboot.
 */
MSHELL_CMD(reboot, "system reboot") {
    // nvic_system_reset();
}

static int32_t freq = 100;
MSHELL_VAR_RW(MSHELL_VAR_INT32, freq);

/**
 * @brief Application entry point.
 */
int main(void) {
    drivers_init(NULL);

    mshell_port_ops_t ops;

    ops.get_tick_ms = HAL_GetTick;
    ops.vprintk = uart_logger_vprintk;
    ops.msleep = coroutine_sleep_ms;
    mshell_init(&ops);

    coroutine_init(HAL_GetTick);
    coroutine_start();

    while (1) {
        coroutine_loop();
    }
}
