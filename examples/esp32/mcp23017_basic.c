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
#include "mcp23017_core.h"
#include "mcp23017_platform.h"

#define I2C_BUS          I2C_NUM_0  // Periferica I2C
#define I2C_PIN_SDA      GPIO_NUM_0 // SDA
#define I2C_PIN_SCL      GPIO_NUM_1 // SCL
#define I2C_SCL_SPEED_HZ 100000     // Velocità del bus I2C, range [100, 400] kHz
#define I2C_TIMEOUT_MS   200        // Tempo massimo di una transazione I2C
#define I2C_ADDRESS      0x27       // Indirizzo con A0, A1 e A2 a livello alto
#define OUTPUT_PIN       0x80       // Pin PA7 (bit 7 della porta A)
#define INPUT_PIN        0x40       // Pin PB6 (bit 6 della porta B)

static const char *TAG = "main";

/**
 * @brief Mostra lo stato dei bit di un registro nella console.
 *
 * @param[in] name  Nome per identificare il registro nella console.
 * @param[in] value Valore del registro da visualizzare.
 */
static void print_reg_8(const char *name, const uint8_t value)
{
    ESP_LOGI(
        TAG,
        "%s (D[7:0]): %u %u %u %u %u %u %u %u",
        name,
        (value >> 7) & 0x01U,
        (value >> 6) & 0x01U,
        (value >> 5) & 0x01U,
        (value >> 4) & 0x01U,
        (value >> 3) & 0x01U,
        (value >> 2) & 0x01U,
        (value >> 1) & 0x01U,
        (value >> 0) & 0x01U
    );
}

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
    uint8_t config    = 0U;
    uint8_t direction = 0U;
    uint8_t gpio      = 0U;
    uint8_t pullup    = 0U;
    uint8_t polarity  = 0U;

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

    // Ottiene lo stato di alcuni registri. I pin scollegati hanno un valore casuale
    mcp23017_get_config(&device, &config);
    print_reg_8("Config", config);

    mcp23017_get_direction(&device, MCP23017_PORT_A, &direction);
    print_reg_8("Port A direction", direction);

    mcp23017_get_gpio(&device, MCP23017_PORT_A, &gpio);
    print_reg_8("Port A pins", gpio);

    mcp23017_get_pullup(&device, MCP23017_PORT_B, &pullup);
    print_reg_8("Port B pull-up", pullup);

    mcp23017_get_polarity(&device, MCP23017_PORT_B, &polarity);
    print_reg_8("Port B polarity", polarity);

    mcp23017_get_gpio(&device, MCP23017_PORT_B, &gpio);
    print_reg_8("Port B pins", gpio);

    // Unisce i segnali di interrupt delle due porte
    err = mcp23017_set_config(&device, MCP23017_CONFIG_MIRROR, MCP23017_CONFIG_MIRROR);
    ESP_LOGI(TAG, "Set config: %d (expected: 0)", err);

    // Configura PA7 come output a livello alto, impostando prima il livello e poi la direzione
    err = mcp23017_set_gpio(&device, MCP23017_PORT_A, OUTPUT_PIN, OUTPUT_PIN);
    ESP_LOGI(TAG, "Set output level: %d (expected: 0)", err);

    err = mcp23017_set_direction(&device, MCP23017_PORT_A, OUTPUT_PIN, 0x00);
    ESP_LOGI(TAG, "Set output direction: %d (expected: 0)", err);

    // Configura PB6, già in input, con il pull-up interno e la lettura invertita: vale 0 da
    // scollegato, 1 se collegato a GND
    err = mcp23017_set_pullup(&device, MCP23017_PORT_B, INPUT_PIN, INPUT_PIN);
    ESP_LOGI(TAG, "Set pull-up: %d (expected: 0)", err);

    err = mcp23017_set_polarity(&device, MCP23017_PORT_B, INPUT_PIN, INPUT_PIN);
    ESP_LOGI(TAG, "Set polarity: %d (expected: 0)", err);

    // Ottiene lo stato dei registri dopo le modifiche
    mcp23017_get_config(&device, &config);
    print_reg_8("Config", config);

    mcp23017_get_direction(&device, MCP23017_PORT_A, &direction);
    print_reg_8("Port A direction", direction);

    mcp23017_get_gpio(&device, MCP23017_PORT_A, &gpio);
    print_reg_8("Port A pins", gpio);

    mcp23017_get_pullup(&device, MCP23017_PORT_B, &pullup);
    print_reg_8("Port B pull-up", pullup);

    mcp23017_get_polarity(&device, MCP23017_PORT_B, &polarity);
    print_reg_8("Port B polarity", polarity);

    mcp23017_get_gpio(&device, MCP23017_PORT_B, &gpio);
    print_reg_8("Port B pins", gpio);

    // Rimuove il dispositivo MCP23017 dal bus I2C
    ESP_ERROR_CHECK(i2c_master_bus_rm_device(hal.i2c_device));
    ESP_LOGI(TAG, "Device removed");

    // Libera il bus I2C
    ESP_ERROR_CHECK(i2c_del_master_bus(i2c_bus));
    ESP_LOGI(TAG, "I2C bus freed");
}
