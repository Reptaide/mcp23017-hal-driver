/*
 * SPDX-License-Identifier: MIT
 *
 * Copyright (c) 2026 Reptaide.
 *
 * Released under the terms of the MIT License.
 * See LICENSE in the root of this repository for the full license text.
 */

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mcp23017_core.h"
#include "mcp23017_platform.h"

#define I2C_BUS          I2C_NUM_0  // Periferica I2C
#define I2C_PIN_SDA      GPIO_NUM_0 // SDA
#define I2C_PIN_SCL      GPIO_NUM_1 // SCL
#define I2C_SCL_SPEED_HZ 100000     // Velocità del bus I2C, range [100, 400] kHz
#define I2C_TIMEOUT_MS   200        // Tempo massimo di una transazione I2C
#define I2C_ADDRESS      0x27       // Indirizzo con A0, A1 e A2 a livello alto
#define BUTTON_A_PIN     0x01       // Pulsante sul pin PA0 (bit 0 della porta A)
#define BUTTON_B_PIN     0x40       // Pulsante sul pin PB6 (bit 6 della porta B)

static const char *TAG = "main";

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

    ESP_LOGI(TAG, "Press both buttons together to stop");

    // Un pulsante premuto porta il pin a livello basso
    bool last_a = false;
    bool last_b = false;

    // Esegue il polling finché i due pulsanti non sono premuti insieme
    while (!last_a || !last_b)
    {
        // Ritardo di 20 ms tra le letture, per ignorare i rimbalzi dei pulsanti
        vTaskDelay(pdMS_TO_TICKS(20));

        // Ottiene in burst lo stato dei pin delle due porte
        uint16_t gpio = 0U;
        err           = mcp23017_get_gpio_all(&device, &gpio);

        // In caso di errore riprova al giro successivo
        if (err != MCP23017_ERR_OK)
        {
            ESP_LOGE(TAG, "Read pins failed: %d", err);
            continue;
        }

        // Porta A: bit [0-7], porta B: bit [8-15]
        const bool pressed_a = !(gpio & BUTTON_A_PIN);
        const bool pressed_b = !((gpio >> 8) & BUTTON_B_PIN);

        // Mostra solo i cambiamenti
        if (pressed_a != last_a)
            ESP_LOGI(TAG, "Button A %s", pressed_a ? "pressed" : "released");

        if (pressed_b != last_b)
            ESP_LOGI(TAG, "Button B %s", pressed_b ? "pressed" : "released");

        last_a = pressed_a;
        last_b = pressed_b;
    }

    ESP_LOGI(TAG, "Both buttons pressed");

    // Rimuove il dispositivo MCP23017 dal bus I2C
    ESP_ERROR_CHECK(i2c_master_bus_rm_device(hal.i2c_device));
    ESP_LOGI(TAG, "Device removed");

    // Libera il bus I2C
    ESP_ERROR_CHECK(i2c_del_master_bus(i2c_bus));
    ESP_LOGI(TAG, "I2C bus freed");
}
