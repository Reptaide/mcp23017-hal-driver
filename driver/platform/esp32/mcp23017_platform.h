/*
 * SPDX-License-Identifier: MIT
 *
 * Copyright (c) 2026 Reptaide.
 *
 * Released under the terms of the MIT License.
 * See LICENSE in the root of this repository for the full license text.
 */

#ifndef MCP23017_PLATFORM_H
#define MCP23017_PLATFORM_H

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "mcp23017_core.h"

#ifdef __cplusplus
extern "C" {
#endif

    /**
     * @brief Definisce i dati passati alla ISR di una porta.
     */
    typedef struct {
        mcp23017_t *device;   // Dispositivo che ha generato l'interrupt
        mcp23017_port_t port; // Porta associata al pin di interrupt
    } mcp23017_isr_arg_t;

    /**
     * @brief Definisce la descrizione hardware del dispositivo sull'ESP32.
     *
     * Va dichiarata globale, static o nel main: il driver la usa per tutta l'esecuzione.
     */
    typedef struct {
        i2c_master_dev_handle_t i2c_device; // Handle del dispositivo I2C
        int i2c_timeout_ms;                 // Tempo massimo di una transazione I2C in ms
        gpio_num_t int_pin[2];              // Pin di interrupt A/B, GPIO_NUM_NC se non configurati
        mcp23017_isr_arg_t isr_arg[2];      // Dati passati alla ISR delle porte A/B
    } mcp23017_hal_t;

    /**
     * @brief Inizializza l'interfaccia hardware del dispositivo.
     *
     * Richiede i2c_new_master_bus.
     *
     * @param[out] device               Dispositivo MCP23017.
     * @param[out] hal                  Descrizione hardware del dispositivo.
     * @param[in]  i2c_bus              Bus I2C a cui è collegato il dispositivo.
     * @param[in]  i2c_address          Indirizzo I2C del dispositivo [0x20, 0x27].
     * @param[in]  i2c_scl_speed        Velocità del bus I2C in Hz [1, 400000].
     * @param[in]  i2c_timeout_ms       Tempo massimo di una transazione I2C in ms (> 0).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore nella configurazione del dispositivo I2C.
     */
    mcp23017_err_t mcp23017_init_hal(
        mcp23017_t *device,
        mcp23017_hal_t *hal,
        const i2c_master_bus_handle_t i2c_bus,
        const uint8_t i2c_address,
        const uint32_t i2c_scl_speed,
        const int i2c_timeout_ms
    );

    /**
     * @brief Configura i pin di interrupt delle porte A e B e registra la ISR.
     *
     * Richiede gpio_install_isr_service e mcp23017_set_isr_handler. La ISR disabilita l'interrupt
     * del pin: riabilitarlo con mcp23017_hal_set_int dopo aver letto gli eventi. INTA e INTB
     * devono essere attivi bassi (MCP23017_CONFIG_INTPOL a 0).
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] int_pin_a             Pin collegato a INTA, GPIO_NUM_NC se inutilizzato.
     * @param[in] int_pin_b             Pin collegato a INTB, GPIO_NUM_NC se inutilizzato.
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore nella configurazione dell'ISR o del pin.
     */
    mcp23017_err_t mcp23017_hal_setup_int(
        mcp23017_t *device,
        const gpio_num_t int_pin_a,
        const gpio_num_t int_pin_b
    );

    /**
     * @brief Abilita o disabilita l'interrupt GPIO dell'ESP32 associato alla porta. Non va chiamata
     * da una ISR.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] port                  Porta del dispositivo.
     * @param[in] enable                Stato di interrupt (0: disabilitato, 1: abilitato).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore nell'impostare l'interrupt sull'ESP32.
     */
    mcp23017_err_t mcp23017_hal_set_int(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        const uint8_t enable
    );

#ifdef __cplusplus
}
#endif

#endif // MCP23017_PLATFORM_H
