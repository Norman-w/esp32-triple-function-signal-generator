/*  ESP32 三功能信号发生器

    基于 ESP-IDF 的三功能信号发生器项目，支持 DAC 波形输出、UART 数据采集和双 DAC 电压控制。
    该项目在原 wave_gen 示例基础上进行了深度改造和功能扩展。

    功能包括：
    1. DAC1 信号发生器：生成固定正弦波形（2Hz，每秒2个周期）
    2. UART 数据采集：通过 UART 接口接收其他示波器发来的 20fps 波形数据
    3. DAC2 电压复现：将接收到的 UART 数据实时转换为 DAC2 上的电压输出
*/

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "driver/dac.h"
#include "driver/gptimer.h"
#include "driver/uart.h"
#include "esp_log.h"

/* 定时器中断执行时间为 5.5 微秒(us)。
    因此，定时器周期小于 5.5 us 将触发中断看门狗。
    7 us 是安全的间隔，不会触发看门狗。不需要自定义。
*/

#define TIMER_INTR_US          250                                  // 每个ISR间隔的执行时间（微秒）- 0.2Hz波形需要250微秒间隔
#define POINT_ARR_LEN          20000                                // 点数组长度（0.2Hz波形一个周期20000个点，绝对平滑）
#define AMP_DAC                255                                  // DAC电压幅度。超过256将导致dac_output_voltage()输出0。
#define VDD                    3300                                 // VDD为3.3V，3300mV
#define CONST_PERIOD_2_PI      6.2832                               // 2π常数
#define DAC1_CHAN              DAC_CHANNEL_1                        // DAC1通道 (GPIO25)
#define DAC2_CHAN              DAC_CHANNEL_2                        // DAC2通道 (GPIO26)
#define FREQ                   CONFIG_EXAMPLE_WAVE_FREQUENCY        // 波形频率 (默认2Hz)
#define OUTPUT_POINT_NUM       (POINT_ARR_LEN)  // 使用整个缓冲区作为输出点数

#define UART_NUM               UART_NUM_1                           // UART编号
#define UART_BAUD_RATE         CONFIG_EXAMPLE_UART_BAUD_RATE        // UART波特率
#define UART_TX_GPIO           CONFIG_EXAMPLE_UART_TX_GPIO          // UART TX GPIO
#define UART_RX_GPIO           CONFIG_EXAMPLE_UART_RX_GPIO          // UART RX GPIO
#define UART_BUF_SIZE          1024                                 // UART缓冲区大小
#define UART_DATA_INTERVAL_MS  50                                   // UART数据间隔 (20fps = 50ms)

static int dac1_raw_val[POINT_ARR_LEN];              // DAC1原始值存储
static int dac1_volt_val[POINT_ARR_LEN];             // DAC1电压值存储(mV)
static const char *TAG = "ESP32_三功能信号发生器";

static int g_dac1_index = 0;                         // DAC1输出索引
static uint8_t g_uart_data = 128;                    // UART接收数据，默认128（中间值）
static QueueHandle_t uart_queue;                     // UART事件队列

/* DAC1 定时器中断服务程序 */
static bool IRAM_ATTR on_dac1_timer_alarm_cb(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_data)
{
    int *head = (int *)user_data;

    /* DAC输出ISR执行时间为4.4us */
    if (g_dac1_index >= OUTPUT_POINT_NUM) {
        g_dac1_index = 0;
    }
    int dac_value = *(head + g_dac1_index);
    dac_output_voltage(DAC1_CHAN, dac_value);

    g_dac1_index++;

    // 每5000个点（1.25秒）打印一次调试信息，便于观察完整周期
    static int debug_counter = 0;
    if (++debug_counter >= 5000) {
        debug_counter = 0;
        ESP_DRAM_LOGI(TAG, "DAC1输出: 索引=%d/%d, 值=%d", g_dac1_index, OUTPUT_POINT_NUM, dac_value);
    }

    return false;
}

/* 准备DAC1正弦波数据 */
static void prepare_dac1_data(int pnt_num)
{
    ESP_LOGI(TAG, "正在生成DAC1正弦波数据，点数：%d", pnt_num);
    for (int i = 0; i < pnt_num; i++) {
        // 生成正弦波：sin(2π*i/N) 映射到 0-255 范围
        dac1_raw_val[i] = (int)((sin(i * CONST_PERIOD_2_PI / pnt_num) + 1) * (double)(AMP_DAC) / 2 + 0.5);
        // 计算对应的电压值（mV）
        dac1_volt_val[i] = (int)(VDD * dac1_raw_val[i] / (float)AMP_DAC);
    }
    ESP_LOGI(TAG, "DAC1数据准备完成");
}

/* UART初始化 */
static esp_err_t uart_init(void)
{
    uart_config_t uart_config = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(UART_NUM, UART_BUF_SIZE * 2, UART_BUF_SIZE * 2, 10, &uart_queue, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM, UART_TX_GPIO, UART_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    ESP_LOGI(TAG, "UART初始化完成：UART%d, RX:GPIO%d, TX:GPIO%d, 波特率:%d",
             UART_NUM, UART_RX_GPIO, UART_TX_GPIO, UART_BAUD_RATE);
    return ESP_OK;
}

/* UART数据接收任务 */
static void uart_receive_task(void *arg)
{
    uart_event_t event;
    uint8_t data_buf[128];
    int data_len = 0;

    while (1) {
        if (xQueueReceive(uart_queue, &event, portMAX_DELAY)) {
            switch (event.type) {
                case UART_DATA:
                    data_len = uart_read_bytes(UART_NUM, data_buf, sizeof(data_buf), 0);
                    if (data_len > 0) {
                        // 只处理最新的数据字节
                        g_uart_data = data_buf[data_len - 1];

                        // 将UART数据转换为DAC2电压输出
                        dac_output_voltage(DAC2_CHAN, g_uart_data);

#if CONFIG_EXAMPLE_LOG_UART_DATA || CONFIG_EXAMPLE_LOG_DAC2_VOLTAGE
                        int voltage_mv = (int)(VDD * g_uart_data / 255.0);
                        ESP_LOGI(TAG, "UART接收: 数据值=%d, DAC2电压=%dmV", g_uart_data, voltage_mv);
#endif
                    }
                    break;

                case UART_FIFO_OVF:
                    ESP_LOGW(TAG, "UART FIFO溢出");
                    uart_flush_input(UART_NUM);
                    xQueueReset(uart_queue);
                    break;

                case UART_BUFFER_FULL:
                    ESP_LOGW(TAG, "UART缓冲区满");
                    uart_flush_input(UART_NUM);
                    xQueueReset(uart_queue);
                    break;

                default:
                    break;
            }
        }
    }
    vTaskDelete(NULL);
}

/* 记录系统信息 */
static void log_system_info(void)
{
    ESP_LOGI(TAG, "ESP32 三功能信号发生器已启动");

    // DAC1信号发生器信息
    ESP_LOGI(TAG, "DAC1 信号发生器: 通道%d, GPIO:%d, 波形:正弦波, 频率:%dHz",
             DAC1_CHAN + 1, GPIO_NUM_25, FREQ);

    // UART接收器信息
    ESP_LOGI(TAG, "UART 接收器: UART%d, RX:GPIO%d, TX:GPIO%d, 波特率:%d",
             UART_NUM, UART_RX_GPIO, UART_TX_GPIO, UART_BAUD_RATE);

    // DAC2电压复现信息
    ESP_LOGI(TAG, "DAC2 电压复现: 通道%d, GPIO:%d", DAC2_CHAN + 1, GPIO_NUM_26);

    ESP_LOGI(TAG, "每个周期输出点数: %d", OUTPUT_POINT_NUM);
}

void app_main(void)
{
    ESP_LOGI(TAG, "正在初始化ESP32三功能信号发生器...");

    // 初始化DAC1（信号发生器）
    g_dac1_index = 0;
    ESP_LOGI(TAG, "正在使能DAC1通道 %d (GPIO25)", DAC1_CHAN);
    ESP_ERROR_CHECK(dac_output_enable(DAC1_CHAN));

    // 初始化DAC2（电压复现）
    ESP_LOGI(TAG, "正在使能DAC2通道 %d (GPIO26)", DAC2_CHAN);
    ESP_ERROR_CHECK(dac_output_enable(DAC2_CHAN));

    // 测试DAC输出一个固定值
    ESP_LOGI(TAG, "测试DAC1输出固定值 128");
    dac_output_voltage(DAC1_CHAN, 128); // 应该输出约1.65V

    // 初始化UART
    ESP_ERROR_CHECK(uart_init());

    // 记录系统信息
    log_system_info();

    // 准备DAC1波形数据
    prepare_dac1_data(OUTPUT_POINT_NUM);

    // 创建DAC1定时器
    gptimer_handle_t dac1_timer = NULL;
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, // 1MHz, 1 tick = 1us
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &dac1_timer));

    gptimer_alarm_config_t alarm_config = {
        .reload_count = 0,
        .alarm_count = TIMER_INTR_US,
        .flags.auto_reload_on_alarm = true,
    };
    gptimer_event_callbacks_t cbs = {
        .on_alarm = on_dac1_timer_alarm_cb,
    };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(dac1_timer, &cbs, dac1_raw_val));
    ESP_ERROR_CHECK(gptimer_set_alarm_action(dac1_timer, &alarm_config));
    ESP_ERROR_CHECK(gptimer_enable(dac1_timer));
    ESP_ERROR_CHECK(gptimer_start(dac1_timer));

    // 创建UART接收任务
    xTaskCreate(uart_receive_task, "uart_receive_task", 4096, NULL, 10, NULL);

    ESP_LOGI(TAG, "系统初始化完成，开始运行...");

    // 主循环：简单的延时循环，避免任务看门狗超时
    static uint8_t test_dac_value = 0;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(2000)); // 2秒延时

        // 每2秒改变一次DAC值进行测试
        test_dac_value = (test_dac_value + 64) % 256; // 0->64->128->192->0...
        dac_output_voltage(DAC1_CHAN, test_dac_value);

        ESP_LOGI(TAG, "测试DAC输出: 值=%d, 预期电压≈%.2fV",
                 test_dac_value, (float)test_dac_value * 3.3f / 255.0f);

#if CONFIG_EXAMPLE_LOG_VOLTAGE
        // 记录DAC1电压
        if (g_dac1_index < OUTPUT_POINT_NUM) {
            ESP_LOGI(TAG, "DAC1 输出电压(mV): %d", dac1_volt_val[g_dac1_index]);
        }
#endif

        // 定期打印系统状态
        static uint32_t counter = 0;
        counter += 2; // 因为延时2秒
        if (counter % 10 == 0) {  // 每10秒打印一次
            ESP_LOGI(TAG, "系统运行正常 - 已运行%" PRIu32 "秒", counter);
            ESP_LOGI(TAG, "DAC1索引: %d/%d, UART数据: %d",
                     g_dac1_index, OUTPUT_POINT_NUM, g_uart_data);
        }
    }
}
