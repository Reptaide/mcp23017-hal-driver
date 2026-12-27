/*
 * SPDX-License-Identifier: MIT
 *
 * Copyright (c) 2026 Reptaide.
 *
 * Released under the terms of the MIT License.
 * See LICENSE in the root of this repository for the full license text.
 */

#include "mcp23017_platform.h"

#include "esp_attr.h"
#include "hal/gpio_ll.h"

#include <string.h>

/**
 * @brief Funzione chiamata dopo un evento di interrupt.
 *
 * @param[in] arg Dati della porta che ha generato l'interrupt.
 */
static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    const mcp23017_isr_arg_t *isr_arg = (const mcp23017_isr_arg_t *)arg;

    mcp23017_t *device        = isr_arg->device;
    const mcp23017_hal_t *hal = (const mcp23017_hal_t *)device->context;

    // L'interrupt è a livello: va disabilitato finché gli eventi non vengono letti.
    // gpio_intr_disable è in flash, che durante una ISR può non essere accessibile
    gpio_ll_intr_disable(&GPIO, hal->int_pin[isr_arg->port]);

    device->isr_handler(device, isr_arg->port, device->isr_context);
}

/**
 * @brief Legge uno o più registri consecutivi tramite il bus I2C dell'ESP32.
 *
 * @param[in]  context              Descrizione hardware del dispositivo.
 * @param[in]  reg                  Indirizzo del primo registro.
 * @param[in]  length               Numero di registri da leggere.
 * @param[out] data                 Dati letti.
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t i2c_read_register(
    void *context,
    const uint8_t reg,
    const size_t length,
    uint8_t *data
)
{
    // Verifica i parametri
    if (!context || !data || length == 0U)
        return MCP23017_ERR_INVALID_ARG;

    const mcp23017_hal_t *hal = (const mcp23017_hal_t *)context;

    // Invia il registro e legge i dati nella stessa transazione
    const esp_err_t status =
        i2c_master_transmit_receive(hal->i2c_device, &reg, 1U, data, length, hal->i2c_timeout_ms);

    if (status == ESP_ERR_TIMEOUT)
        return MCP23017_ERR_TIMEOUT;

    if (status != ESP_OK)
        return MCP23017_ERR_FAIL;

    return MCP23017_ERR_OK;
}

/**
 * @brief Scrive 1 o 2 registri consecutivi tramite il bus I2C dell'ESP32.
 *
 * @param[in] context               Descrizione hardware del dispositivo.
 * @param[in] reg                   Indirizzo del primo registro.
 * @param[in] length                Numero di registri da scrivere [1, 2].
 * @param[in] data                  Dati da scrivere.
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t i2c_write_register(
    void *context,
    const uint8_t reg,
    const size_t length,
    const uint8_t *data
)
{
    // Verifica i parametri
    if (!context || !data || length == 0U || length > 2U)
        return MCP23017_ERR_INVALID_ARG;

    const mcp23017_hal_t *hal = (const mcp23017_hal_t *)context;

    // Alloca un buffer di 3 byte: 1 byte per il registro + 2 byte per le porte A e B
    uint8_t buffer[3] = {reg};
    memcpy(&buffer[1], data, length);

    const esp_err_t status =
        i2c_master_transmit(hal->i2c_device, buffer, length + 1U, hal->i2c_timeout_ms);

    if (status == ESP_ERR_TIMEOUT)
        return MCP23017_ERR_TIMEOUT;

    if (status != ESP_OK)
        return MCP23017_ERR_FAIL;

    return MCP23017_ERR_OK;
}

static const mcp23017_platform_t mcp23017_platform = {
    .i2c_read  = i2c_read_register,
    .i2c_write = i2c_write_register,
};

mcp23017_err_t mcp23017_init_hal(
    mcp23017_t *device,
    mcp23017_hal_t *hal,
    const i2c_master_bus_handle_t i2c_bus,
    const uint8_t i2c_address,
    const uint32_t i2c_scl_speed,
    const int i2c_timeout_ms
)
{
    // Verifica i parametri
    if (!device || !hal || !i2c_bus || i2c_timeout_ms <= 0)
        return MCP23017_ERR_INVALID_ARG;

    if (i2c_address < 0x20U || i2c_address > 0x27U)
        return MCP23017_ERR_INVALID_ARG;

    if (i2c_scl_speed == 0U || i2c_scl_speed > MCP23017_I2C_MAX_SCL_SPEED)
        return MCP23017_ERR_INVALID_ARG;

    // Configura il dispositivo I2C
    const i2c_device_config_t i2c_device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = i2c_address,
        .scl_speed_hz    = i2c_scl_speed,
    };

    // Aggiunge il dispositivo al bus I2C
    i2c_master_dev_handle_t i2c_device = NULL;

    if (i2c_master_bus_add_device(i2c_bus, &i2c_device_config, &i2c_device) != ESP_OK)
        return MCP23017_ERR_FAIL;

    // Imposta i campi della descrizione hardware
    hal->i2c_device     = i2c_device;
    hal->i2c_timeout_ms = i2c_timeout_ms;

    // Collega la descrizione hardware e le funzioni della platform al dispositivo
    device->context  = hal;
    device->platform = &mcp23017_platform;

    // Inizializza i campi restanti
    for (uint8_t port = MCP23017_PORT_A; port <= MCP23017_PORT_B; port++)
    {
        hal->int_pin[port]        = GPIO_NUM_NC;
        hal->isr_arg[port].device = device;
        hal->isr_arg[port].port   = (mcp23017_port_t)port;
    }

    device->isr_handler = NULL;
    device->isr_context = NULL;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_hal_setup_int(
    mcp23017_t *device,
    const gpio_num_t int_pin_a,
    const gpio_num_t int_pin_b
)
{
    // Verifica i parametri
    if (!device || !device->context || !device->isr_handler || int_pin_a == int_pin_b)
        return MCP23017_ERR_INVALID_ARG;

    const gpio_num_t int_pins[2] = {int_pin_a, int_pin_b};

    for (uint8_t port = MCP23017_PORT_A; port <= MCP23017_PORT_B; port++)
    {
        if (int_pins[port] == GPIO_NUM_NC)
            continue;

        if (int_pins[port] >= GPIO_NUM_MAX || !GPIO_IS_VALID_GPIO(int_pins[port]))
            return MCP23017_ERR_INVALID_ARG;
    }

    mcp23017_hal_t *hal = (mcp23017_hal_t *)device->context;

    for (uint8_t port = MCP23017_PORT_A; port <= MCP23017_PORT_B; port++)
    {
        const gpio_num_t int_pin = int_pins[port];

        if (int_pin == GPIO_NUM_NC)
            continue;

        // Configura il pin, con l'interrupt disabilitato finché la ISR non è registrata
        const gpio_config_t int_pin_config = {
            .intr_type    = GPIO_INTR_DISABLE,     // Disabilita l'interrupt
            .mode         = GPIO_MODE_INPUT,       // Configura il pin come input
            .pin_bit_mask = (1ULL << int_pin),     // Valore del pin da configurare
            .pull_down_en = GPIO_PULLDOWN_DISABLE, // Disabilita il pull-down interno sul pin
            .pull_up_en   = GPIO_PULLUP_ENABLE,    // Abilita il pull-up interno sul pin
        };

        // Applica la configurazione al GPIO
        if (gpio_config(&int_pin_config) != ESP_OK)
            return MCP23017_ERR_FAIL;

        hal->int_pin[port] = int_pin;

        // Aggiunge l'ISR handler al GPIO
        if (gpio_isr_handler_add(int_pin, gpio_isr_handler, &hal->isr_arg[port]) != ESP_OK)
            return MCP23017_ERR_FAIL;

        // Imposta l'interrupt a livello basso
        if (gpio_set_intr_type(int_pin, GPIO_INTR_LOW_LEVEL) != ESP_OK)
            return MCP23017_ERR_FAIL;
    }

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_hal_set_int(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t enable
)
{
    // Verifica i parametri
    if (!device || !device->context)
        return MCP23017_ERR_INVALID_ARG;

    if (port != MCP23017_PORT_A && port != MCP23017_PORT_B)
        return MCP23017_ERR_INVALID_ARG;

    const mcp23017_hal_t *hal = (const mcp23017_hal_t *)device->context;
    const gpio_num_t int_pin  = hal->int_pin[port];

    // Verifica se il pin della porta è configurato
    if (int_pin == GPIO_NUM_NC)
        return MCP23017_ERR_INVALID_ARG;

    // Abilita o disabilita l'interrupt
    const esp_err_t status = enable ? gpio_intr_enable(int_pin) : gpio_intr_disable(int_pin);

    if (status != ESP_OK)
        return MCP23017_ERR_FAIL;

    return MCP23017_ERR_OK;
}
