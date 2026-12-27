/*
 * SPDX-License-Identifier: MIT
 *
 * Copyright (c) 2026 Reptaide.
 *
 * Released under the terms of the MIT License.
 * See LICENSE in the root of this repository for the full license text.
 */

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mcp23017_core.h"
#include "mcp23017_platform.h"

#define I2C_BUS          I2C_NUM_0  // Periferica I2C
#define I2C_PIN_SDA      GPIO_NUM_0 // SDA
#define I2C_PIN_SCL      GPIO_NUM_1 // SCL
#define I2C_SCL_SPEED_HZ 100000     // Velocità del bus I2C, range [100, 400] kHz
#define I2C_TIMEOUT_MS   200        // Tempo massimo di una transazione I2C
#define I2C_ADDRESS      0x27       // Indirizzo con A0, A1 e A2 a livello alto
#define INT_PIN_A        GPIO_NUM_2 // INTA, interrupt della porta A
#define INT_PIN_B        GPIO_NUM_3 // INTB, interrupt della porta B
#define BUTTON_A_PIN     0x01       // Pulsante sul pin PA0 (bit 0 della porta A)
#define BUTTON_B_PIN     0x40       // Pulsante sul pin PB6 (bit 6 della porta B)

static const char *TAG                    = "main";
static QueueHandle_t mcp23017_event_queue = NULL;

/**
 * @brief Inizializza e configura il bus I2C.
 *
 * @param[out] i2c_bus Handle del bus I2C.
 */
static void i2c_bus_init(i2c_master_bus_handle_t *i2c_bus)
{
    // Configura il bus I2C
    const i2c_master_bus_config_t i2c_bus_config = {
        .i2c_port                     = I2C_BUS,
        .sda_io_num                   = I2C_PIN_SDA,
        .scl_io_num                   = I2C_PIN_SCL,
        .clk_source                   = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt            = 7,
        .flags.enable_internal_pullup = false,
    };

    // Inizializza il bus I2C
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_config, i2c_bus));

    ESP_LOGI(TAG, "I2C bus ready");
}

/**
 * @brief Task che legge gli eventi della porta che ha generato l'interrupt.
 *
 * @param[in] arg Dispositivo MCP23017.
 */
static void mcp23017_task(void *arg)
{
    const mcp23017_t *device = (const mcp23017_t *)arg;

    mcp23017_port_t port = MCP23017_PORT_A;
    uint8_t source       = 0U;
    uint8_t state        = 0U;

    for (;;)
    {
        // Attende la porta inviata dalla ISR
        xQueueReceive(mcp23017_event_queue, &port, portMAX_DELAY);

        // Ottiene i pin che hanno generato l'interrupt e il loro stato
        mcp23017_err_t err = mcp23017_get_int_event(device, port, &source, &state);

        if (err != MCP23017_ERR_OK)
            ESP_LOGE(TAG, "Read event failed: %d", err);
        else if (port == MCP23017_PORT_A && (source & BUTTON_A_PIN))
            ESP_LOGI(TAG, "Button A pressed");
        else if (port == MCP23017_PORT_B && (source & BUTTON_B_PIN))
            ESP_LOGI(TAG, "Button B %s", (state & BUTTON_B_PIN) ? "released" : "pressed");

        // Attende la fine dei rimbalzi del pulsante, poi li cancella leggendo la porta
        vTaskDelay(pdMS_TO_TICKS(20));
        mcp23017_get_gpio(device, port, &state);

        // Riabilita l'interrupt, disabilitato dalla ISR
        err = mcp23017_hal_set_int(device, port, 1U);

        if (err != MCP23017_ERR_OK)
            ESP_LOGE(TAG, "Enable interrupt failed: %d", err);
    }
}

/**
 * @brief Funzione chiamata dalla ISR del driver: invia al task la porta da leggere.
 *
 * @param[in] device  Dispositivo che ha generato l'interrupt.
 * @param[in] port    Porta che ha generato l'interrupt.
 * @param[in] context Coda degli eventi (QueueHandle_t).
 */
static void IRAM_ATTR
mcp23017_isr_handler(mcp23017_t *device, const mcp23017_port_t port, void *context)
{
    BaseType_t high_task_wakeup = pdFALSE;

    xQueueSendFromISR((QueueHandle_t)context, &port, &high_task_wakeup);

    portYIELD_FROM_ISR(high_task_wakeup);
}

void app_main(void)
{
    // Inizializza il bus I2C
    i2c_master_bus_handle_t i2c_bus = NULL;
    i2c_bus_init(&i2c_bus);

    // Definisce il dispositivo e la sua descrizione hardware
    mcp23017_t device  = {0};
    mcp23017_hal_t hal = {0};

    // Inizializza l'interfaccia hardware
    mcp23017_err_t err =
        mcp23017_init_hal(&device, &hal, i2c_bus, I2C_ADDRESS, I2C_SCL_SPEED_HZ, I2C_TIMEOUT_MS);
    ESP_LOGI(TAG, "Init HAL: %d (expected: 0)", err);

    // Inizializza il core con la configurazione predefinita
    err = mcp23017_init_core(&device, 0x00);
    ESP_LOGI(TAG, "Init core: %d (expected: 0)", err);

    // Ferma l'esempio se il dispositivo non risponde
    if (err != MCP23017_ERR_OK)
    {
        ESP_LOGE(TAG, "Device not found: check power and wiring, then reset");
        return;
    }

    // Configura i pin dei pulsanti come input con il pull-up interno
    err = mcp23017_set_direction(&device, MCP23017_PORT_A, BUTTON_A_PIN, BUTTON_A_PIN);
    ESP_LOGI(TAG, "Set direction A: %d (expected: 0)", err);

    err = mcp23017_set_direction(&device, MCP23017_PORT_B, BUTTON_B_PIN, BUTTON_B_PIN);
    ESP_LOGI(TAG, "Set direction B: %d (expected: 0)", err);

    err = mcp23017_set_pullup(&device, MCP23017_PORT_A, BUTTON_A_PIN, BUTTON_A_PIN);
    ESP_LOGI(TAG, "Set pull-up A: %d (expected: 0)", err);

    err = mcp23017_set_pullup(&device, MCP23017_PORT_B, BUTTON_B_PIN, BUTTON_B_PIN);
    ESP_LOGI(TAG, "Set pull-up B: %d (expected: 0)", err);

    // Installa nella IRAM il servizio di interrupt GPIO globale
    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_IRAM));

    // Crea la coda degli eventi: ogni porta ne ha al massimo uno in attesa
    mcp23017_event_queue = xQueueCreate(2, sizeof(mcp23017_port_t));
    ESP_ERROR_CHECK(mcp23017_event_queue ? ESP_OK : ESP_ERR_NO_MEM);

    // Crea il task che legge gli eventi
    const BaseType_t created = xTaskCreate(mcp23017_task, "mcp23017_task", 4096, &device, 5, NULL);
    ESP_ERROR_CHECK(created == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    // Registra la funzione chiamata dalla ISR e le associa la coda
    err = mcp23017_set_isr_handler(&device, mcp23017_isr_handler, (void *)mcp23017_event_queue);
    ESP_LOGI(TAG, "Set ISR handler: %d (expected: 0)", err);

    // Configura i pin di interrupt delle due porte
    err = mcp23017_hal_setup_int(&device, INT_PIN_A, INT_PIN_B);
    ESP_LOGI(TAG, "Setup interrupt: %d (expected: 0)", err);

    // Pulsante A: interrupt solo alla pressione
    err = mcp23017_attach_int(&device, MCP23017_PORT_A, BUTTON_A_PIN, MCP23017_INT_FALLING);
    ESP_LOGI(TAG, "Attach interrupt A: %d (expected: 0)", err);

    // Pulsante B: interrupt alla pressione e al rilascio
    err = mcp23017_attach_int(&device, MCP23017_PORT_B, BUTTON_B_PIN, MCP23017_INT_BOTH);
    ESP_LOGI(TAG, "Attach interrupt B: %d (expected: 0)", err);

    // Loop infinito, previene la chiusura del programma
    for (;;)
        vTaskDelay(pdMS_TO_TICKS(1000));
}
