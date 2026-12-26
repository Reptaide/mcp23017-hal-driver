/*
 * SPDX-License-Identifier: MIT
 *
 * Copyright (c) 2026 Reptaide.
 *
 * Released under the terms of the MIT License.
 * See LICENSE in the root of this repository for the full license text.
 */

#include "mcp23017_platform.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_attr.h"
#include <stdint.h>
#include <string.h>

/**
 * @brief Questa è la funzione che viene chiamata dopo un evento di interrupt.
 *
 * @param[in] arg Puntatore generico contenente varie informazioni.
 */
static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    mcp23017_isr_event_t *event = (mcp23017_isr_event_t *)arg;

    if (!event || !event->device->isr_callback)
        return;

    // Essendo l'interrupt a livello, si disabilita l'interrupt sul pin
    mcp23017_hal_set_int(event->device, (uint8_t)event->port, 0);

    event->device->isr_callback(event);
}

/**
 * @brief Implementa la logica per leggere il buffer I2C tramite ESP32.
 *
 * @param[in]  handle               Dispositivo MCP23017.
 * @param[in]  reg                  Indirizzo del registro.
 * @param[in]  length               Dimensione del buffer.
 * @param[out] data                 Buffer dei dati da ricevere.
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore durante la ricezione dei dati.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t i2c_read_register(
    void *handle,
    const uint8_t reg,
    const size_t length,
    uint8_t *data
)
{
    // Verifica i parametri
    if (!handle || !data || length == 0U)
        return MCP23017_ERR_INVALID_ARG;

    esp_err_t status = ESP_OK;

    // Ottiene la struttura del dispositivo
    mcp23017_t *device = (mcp23017_t *)handle;

    // Invia il comando di scrittura e lettura nel bus I2C
    status = i2c_master_transmit_receive(
        (i2c_master_dev_handle_t)device->i2c_device_handle,
        &reg,
        1,
        data,
        length,
        device->i2c_timeout
    );

    if (status == ESP_ERR_TIMEOUT)
        return MCP23017_ERR_TIMEOUT;

    else if (status != ESP_OK)
        return MCP23017_ERR_FAIL;

    return MCP23017_ERR_OK;
}

/**
 * @brief Implementa la logica per scrivere il buffer I2C tramite ESP32.
 *
 * @param[in] handle                Dispositivo MCP23017.
 * @param[in] reg                   Indirizzo del registro.
 * @param[in] length                Dimensione del buffer.
 * @param[in] data                  Buffer dei dati da inviare.
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore durante la ricezione dei dati.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t i2c_write_register(
    void *handle,
    const uint8_t reg,
    const size_t length,
    const uint8_t *data
)
{
    // Verifica i parametri
    if (!handle || !data || length == 0U || length > 2U)
        return MCP23017_ERR_INVALID_ARG;

    esp_err_t status = ESP_OK;

    // Ottiene la struttura del dispositivo
    mcp23017_t *device = (mcp23017_t *)handle;

    // Alloca un buffer di 3 byte: 1 byte per il registro + 2 byte per le porte A e B
    uint8_t buffer[3] = {reg};
    memcpy(&buffer[1], data, length);

    status = i2c_master_transmit(
        (i2c_master_dev_handle_t)device->i2c_device_handle,
        buffer,
        length + 1U,
        device->i2c_timeout
    );

    if (status == ESP_ERR_TIMEOUT)
        return MCP23017_ERR_TIMEOUT;

    else if (status != ESP_OK)
        return MCP23017_ERR_FAIL;

    return MCP23017_ERR_OK;
}

static const mcp23017_platform_t mcp23017_platform = {
    .i2c_read  = i2c_read_register,
    .i2c_write = i2c_write_register,
};

mcp23017_err_t mcp23017_init_hal(
    mcp23017_t *device,
    i2c_master_bus_handle_t bus_handle,
    const uint8_t i2c_address,
    const uint32_t i2c_scl_speed,
    const int32_t i2c_timeout
)
{
    // Verifica i parametri
    if (!device || !bus_handle)
        return MCP23017_ERR_INVALID_ARG;

    if (i2c_address < 0x20 || i2c_address > 0x27)
        return MCP23017_ERR_INVALID_ARG;

    esp_err_t status = ESP_OK;
    i2c_master_dev_handle_t device_handle;

    // Configura l'handle I2C del dispositivo
    i2c_device_config_t i2c_device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = i2c_address,
        .scl_speed_hz    = i2c_scl_speed,
    };

    // Inizializza il dispositivo sul bus I2C
    status = i2c_master_bus_add_device(bus_handle, &i2c_device_config, &device_handle);

    if (status != ESP_OK)
        return MCP23017_ERR_FAIL;

    // Inizializza i campi restanti del dispositivo
    device->i2c_bus_handle    = (void *)bus_handle;
    device->i2c_device_handle = (void *)device_handle;
    device->i2c_address       = i2c_address;
    device->i2c_timeout       = i2c_timeout;
    device->int_pin[0]        = GPIO_NUM_NC;
    device->int_pin[1]        = GPIO_NUM_NC;
    device->isr_callback      = NULL;
    device->platform          = &mcp23017_platform;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_hal_setup_int(mcp23017_t *device, int8_t int_pin_a, int8_t int_pin_b)
{
    // Verifica i parametri
    if (!device || int_pin_a > GPIO_NUM_MAX || int_pin_b > GPIO_NUM_MAX)
        return MCP23017_ERR_INVALID_ARG;

    esp_err_t status = ESP_OK;

    if (int_pin_a > GPIO_NUM_NC)
    {
        // Configurazione del pin INTA
        gpio_config_t int_pin_config_a = {
            .intr_type    = GPIO_INTR_LOW_LEVEL,   // Imposta l'interrupt a livello
            .mode         = GPIO_MODE_INPUT,       // Configura il pin come input
            .pin_bit_mask = (1ULL << int_pin_a),   // Valore del pin da configurare
            .pull_down_en = GPIO_PULLDOWN_DISABLE, // Disabilita il pull-down interno sul pin
            .pull_up_en   = GPIO_PULLUP_ENABLE,    // Abilita il pull-up interno sul pin
        };

        // Applica la configurazione al GPIO
        status = gpio_config(&int_pin_config_a);

        if (status != ESP_OK)
            return MCP23017_ERR_FAIL;

        // Aggiorna i campi del dispositivo per la porta A
        device->int_pin[0]          = int_pin_a;
        device->isr_event[0].device = device;
        device->isr_event[0].port   = MCP23017_PORT_A;

        // Aggiunge l'ISR handler al GPIO specificato
        status = gpio_isr_handler_add(device->int_pin[0], gpio_isr_handler, &device->isr_event[0]);

        if (status != ESP_OK)
            return MCP23017_ERR_FAIL;
    }

    if (int_pin_b > GPIO_NUM_NC)
    {
        // Configurazione del pin INTB
        gpio_config_t int_pin_config_b = {
            .intr_type    = GPIO_INTR_LOW_LEVEL,   // Imposta l'interrupt a livello
            .mode         = GPIO_MODE_INPUT,       // Configura il pin come input
            .pin_bit_mask = (1ULL << int_pin_b),   // Valore del pin da configurare
            .pull_down_en = GPIO_PULLDOWN_DISABLE, // Disabilita il pull-down interno sul pin
            .pull_up_en   = GPIO_PULLUP_ENABLE,    // Disabilita il pull-up interno sul pin
        };

        // Applica la configurazione al GPIO
        status = gpio_config(&int_pin_config_b);

        if (status != ESP_OK)
            return MCP23017_ERR_FAIL;

        // Aggiorna i campi del dispositivo per la porta B
        device->int_pin[1]          = int_pin_b;
        device->isr_event[1].device = device;
        device->isr_event[1].port   = MCP23017_PORT_B;

        // Aggiunge l'ISR handler al GPIO specificato
        status = gpio_isr_handler_add(device->int_pin[1], gpio_isr_handler, &device->isr_event[1]);

        if (status != ESP_OK)
            return MCP23017_ERR_FAIL;
    }

    return MCP23017_ERR_OK;
}

mcp23017_err_t IRAM_ATTR
mcp23017_hal_set_int(mcp23017_t *device, const uint8_t port, const uint8_t enable)
{
    // Verifica i parametri
    if (!device || port > 1)
        return MCP23017_ERR_INVALID_ARG;

    // Ottiene il valore del pin di interrupt
    const int8_t int_pin = device->int_pin[port];

    // Verifica se il pin della porta è configurato
    if (int_pin <= GPIO_NUM_NC)
        return MCP23017_ERR_INVALID_ARG;

    // Abilita o disabilita l'interrupt
    esp_err_t status = enable ? gpio_intr_enable(int_pin) : gpio_intr_disable(int_pin);

    if (status != ESP_OK)
        return MCP23017_ERR_FAIL;

    return MCP23017_ERR_OK;
}
