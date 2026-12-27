/*
 * SPDX-License-Identifier: MIT
 *
 * Copyright (c) 2026 Reptaide.
 *
 * Released under the terms of the MIT License.
 * See LICENSE in the root of this repository for the full license text.
 */

#include "mcp23017_core.h"

/**
 * @brief Esegue una funzione e se restituisce
 * errore, lo propaga interrompendo l'esecuzione.
 */
#define MCP23017_ERROR_CHECK(func)                                                                 \
    do                                                                                             \
    {                                                                                              \
        mcp23017_err_t err_ = (func);                                                              \
        if (err_ != MCP23017_ERR_OK)                                                               \
            return err_;                                                                           \
    } while (0)

/**
 * @brief Verifica il dispositivo e la porta passati a una funzione.
 */
#define MCP23017_INPUT_CHECK(device, port)                                                         \
    do                                                                                             \
    {                                                                                              \
        if (!(device) || ((port) != MCP23017_PORT_A && (port) != MCP23017_PORT_B))                 \
            return MCP23017_ERR_INVALID_ARG;                                                       \
    } while (0)

/**
 * @brief Definizione dei registri della porta A. Quelli della porta B sono all'indirizzo seguente.
 */
static const uint8_t REG_IODIR   = 0x00U;
static const uint8_t REG_IPOL    = 0x02U;
static const uint8_t REG_GPINTEN = 0x04U;
static const uint8_t REG_DEFVAL  = 0x06U;
static const uint8_t REG_INTCON  = 0x08U;
static const uint8_t REG_IOCON   = 0x0AU; // In comune tra le due porte
static const uint8_t REG_GPPU    = 0x0CU;
static const uint8_t REG_INTF    = 0x0EU;
static const uint8_t REG_INTCAP  = 0x10U;
static const uint8_t REG_GPIO    = 0x12U;
static const uint8_t REG_OLAT    = 0x14U;

// Bit BANK di IOCON: deve restare a 0, altrimenti cambiano gli indirizzi dei registri
static const uint8_t MASK_REG_IOCON_BANK = 0x80U;

/**
 * @brief Legge un byte (8 bit) da un registro del dispositivo, tramite il protocollo I2C.
 *
 * @param[in]  device               Dispositivo MCP23017.
 * @param[in]  reg                  Indirizzo del registro.
 * @param[out] data                 Dati da leggere.
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t read_register_8(const mcp23017_t *device, const uint8_t reg, uint8_t *data)
{
    // Verifica i parametri
    if (!device || !data)
        return MCP23017_ERR_INVALID_ARG;

    MCP23017_ERROR_CHECK(device->platform->i2c_read(device->context, reg, 1U, data));

    return MCP23017_ERR_OK;
}

/**
 * @brief Scrive un byte (8 bit) in un registro del dispositivo, tramite il protocollo I2C.
 *
 * @param[in] device                Dispositivo MCP23017.
 * @param[in] reg                   Indirizzo del registro.
 * @param[in] data                  Dati da scrivere.
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t write_register_8(
    const mcp23017_t *device,
    const uint8_t reg,
    const uint8_t data
)
{
    // Verifica il parametro
    if (!device)
        return MCP23017_ERR_INVALID_ARG;

    MCP23017_ERROR_CHECK(device->platform->i2c_write(device->context, reg, 1U, &data));

    return MCP23017_ERR_OK;
}

/**
 * @brief Legge, modifica e scrive i bit selezionati di un registro, tramite il protocollo I2C.
 *
 * @param[in] device                Dispositivo MCP23017.
 * @param[in] reg                   Indirizzo del registro.
 * @param[in] bitmask               Bitmask dei bit da modificare.
 * @param[in] value                 Nuovo valore dei bit, già posizionati.
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t update_register_8(
    const mcp23017_t *device,
    const uint8_t reg,
    const uint8_t bitmask,
    const uint8_t value
)
{
    // Verifica il parametro
    if (!device)
        return MCP23017_ERR_INVALID_ARG;

    // Legge lo stato attuale del registro
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, reg, &reg_val));

    // Modifica i soli bit selezionati
    reg_val = (reg_val & ~bitmask) | (value & bitmask);

    // Scrive il nuovo stato nel registro
    MCP23017_ERROR_CHECK(write_register_8(device, reg, reg_val));

    return MCP23017_ERR_OK;
}

/**
 * @brief Legge in burst lo stesso registro delle porte A e B, tramite il protocollo I2C.
 *
 * @param[in]  device               Dispositivo MCP23017.
 * @param[in]  reg                  Indirizzo del registro della porta A.
 * @param[out] data                 Dati da leggere (bit [0-7]: porta A, bit [8-15]: porta B).
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t read_register_16(const mcp23017_t *device, const uint8_t reg, uint16_t *data)
{
    // Verifica i parametri
    if (!device || !data)
        return MCP23017_ERR_INVALID_ARG;

    uint8_t buffer[2] = {0U};
    MCP23017_ERROR_CHECK(device->platform->i2c_read(device->context, reg, 2U, buffer));

    *data = (uint16_t)(buffer[0] | (buffer[1] << 8));

    return MCP23017_ERR_OK;
}

/**
 * @brief Scrive in burst lo stesso registro delle porte A e B, tramite il protocollo I2C.
 *
 * @param[in] device                Dispositivo MCP23017.
 * @param[in] reg                   Indirizzo del registro della porta A.
 * @param[in] data                  Dati da scrivere (bit [0-7]: porta A, bit [8-15]: porta B).
 * @retval MCP23017_ERR_OK          Successo.
 * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
 * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
 * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
 */
static mcp23017_err_t write_register_16(
    const mcp23017_t *device,
    const uint8_t reg,
    const uint16_t data
)
{
    // Verifica il parametro
    if (!device)
        return MCP23017_ERR_INVALID_ARG;

    const uint8_t buffer[2] = {(uint8_t)data, (uint8_t)(data >> 8)};
    MCP23017_ERROR_CHECK(device->platform->i2c_write(device->context, reg, 2U, buffer));

    return MCP23017_ERR_OK;
}

/**
 * @brief Seleziona i pin che hanno generato un interrupt sul fronte richiesto.
 *
 * @param[in] device                Dispositivo MCP23017.
 * @param[in] port                  Porta del dispositivo.
 * @param[in] intf                  Valore del registro INTF.
 * @param[in] intcap                Valore del registro INTCAP.
 * @return Bitmask dei pin (0: nessun interrupt, 1: interrupt).
 */
static uint8_t filter_int_source(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t intf,
    const uint8_t intcap
)
{
    // INTF: pin cambiati. INTCAP: nuovo livello dei pin (0: discesa, 1: salita)
    const uint8_t rising  = intcap & device->int_rising[port];
    const uint8_t falling = ~intcap & device->int_falling[port];

    return intf & (rising | falling);
}

mcp23017_err_t mcp23017_init_core(mcp23017_t *device, const uint8_t config)
{
    // Verifica i parametri
    if (!device || !device->context || !device->platform || (config & MASK_REG_IOCON_BANK))
        return MCP23017_ERR_INVALID_ARG;

    // Riporta BANK a 0: con BANK a 1 questo indirizzo è IOCON, con BANK a 0 è GPINTENB
    MCP23017_ERROR_CHECK(write_register_8(device, REG_GPINTEN + MCP23017_PORT_B, 0x00));

    // Riporta i registri ai valori di accensione, iniziando dai pin in input
    for (uint8_t port = MCP23017_PORT_A; port <= MCP23017_PORT_B; port++)
    {
        MCP23017_ERROR_CHECK(write_register_8(device, REG_IODIR + port, 0xFF));
        MCP23017_ERROR_CHECK(write_register_8(device, REG_OLAT + port, 0x00));
        MCP23017_ERROR_CHECK(write_register_8(device, REG_GPINTEN + port, 0x00));
        MCP23017_ERROR_CHECK(write_register_8(device, REG_INTCON + port, 0x00));
        MCP23017_ERROR_CHECK(write_register_8(device, REG_DEFVAL + port, 0x00));
        MCP23017_ERROR_CHECK(write_register_8(device, REG_IPOL + port, 0x00));
        MCP23017_ERROR_CHECK(write_register_8(device, REG_GPPU + port, 0x00));

        device->int_rising[port]  = 0x00;
        device->int_falling[port] = 0x00;
    }

    // Applica la configurazione al dispositivo
    MCP23017_ERROR_CHECK(write_register_8(device, REG_IOCON, config));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_config(const mcp23017_t *device, uint8_t *value)
{
    // Verifica i parametri
    if (!device || !value)
        return MCP23017_ERR_INVALID_ARG;

    // Legge lo stato del registro IOCON
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, REG_IOCON, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_set_config(
    const mcp23017_t *device,
    const uint8_t bitmask,
    const uint8_t value
)
{
    // Verifica i parametri
    if (!device || (bitmask & value & MASK_REG_IOCON_BANK))
        return MCP23017_ERR_INVALID_ARG;

    // Aggiorna lo stato del registro IOCON
    MCP23017_ERROR_CHECK(update_register_8(device, REG_IOCON, bitmask, value));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_gpio(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    uint8_t *value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (!value)
        return MCP23017_ERR_INVALID_ARG;

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_gpio = REG_GPIO + port;

    // Legge lo stato del registro GPIO
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, reg_gpio, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_set_gpio(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t gpio,
    const uint8_t value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_olat = REG_OLAT + port;

    // Aggiorna lo stato del registro OLAT
    MCP23017_ERROR_CHECK(update_register_8(device, reg_olat, gpio, value));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_gpio_all(const mcp23017_t *device, uint16_t *value)
{
    // Verifica i parametri
    if (!device || !value)
        return MCP23017_ERR_INVALID_ARG;

    // Legge lo stato dei registri GPIO
    uint16_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_16(device, REG_GPIO, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_set_gpio_all(
    const mcp23017_t *device,
    const uint16_t gpio,
    const uint16_t value
)
{
    // Verifica il parametro
    if (!device)
        return MCP23017_ERR_INVALID_ARG;

    // Legge lo stato attuale dei registri OLAT
    uint16_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_16(device, REG_OLAT, &reg_val));

    // Modifica i soli pin selezionati
    reg_val = (uint16_t)((reg_val & ~gpio) | (value & gpio));

    // Scrive il nuovo stato nei registri OLAT
    MCP23017_ERROR_CHECK(write_register_16(device, REG_OLAT, reg_val));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_direction(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    uint8_t *value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (!value)
        return MCP23017_ERR_INVALID_ARG;

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_iodir = REG_IODIR + port;

    // Legge lo stato del registro IODIR
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, reg_iodir, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_set_direction(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t gpio,
    const uint8_t value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_iodir = REG_IODIR + port;

    // Aggiorna lo stato del registro IODIR
    MCP23017_ERROR_CHECK(update_register_8(device, reg_iodir, gpio, value));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_polarity(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    uint8_t *value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (!value)
        return MCP23017_ERR_INVALID_ARG;

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_ipol = REG_IPOL + port;

    // Legge lo stato del registro IPOL
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, reg_ipol, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_set_polarity(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t gpio,
    const uint8_t value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_ipol = REG_IPOL + port;

    // Aggiorna lo stato del registro IPOL
    MCP23017_ERROR_CHECK(update_register_8(device, reg_ipol, gpio, value));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_pullup(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    uint8_t *value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (!value)
        return MCP23017_ERR_INVALID_ARG;

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_gppu = REG_GPPU + port;

    // Legge lo stato del registro GPPU
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, reg_gppu, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_set_pullup(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t gpio,
    const uint8_t value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_gppu = REG_GPPU + port;

    // Aggiorna lo stato del registro GPPU
    MCP23017_ERROR_CHECK(update_register_8(device, reg_gppu, gpio, value));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_attach_int(
    mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t gpio,
    const mcp23017_int_mode_t mode
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (mode != MCP23017_INT_BOTH && mode != MCP23017_INT_FALLING && mode != MCP23017_INT_RISING)
        return MCP23017_ERR_INVALID_ARG;

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_gpinten = REG_GPINTEN + port;
    const uint8_t reg_intcon  = REG_INTCON + port;

    // Disabilita la comparazione dei bit con DEFVAL impostando a zero INTCON
    MCP23017_ERROR_CHECK(update_register_8(device, reg_intcon, gpio, 0x00));

    // Legge la porta per ignorare i cambi avvenuti prima dell'abilitazione
    uint8_t dummy = 0;
    MCP23017_ERROR_CHECK(mcp23017_get_int_state(device, port, &dummy));

    // Salva i fronti da segnalare per i soli pin selezionati
    const uint8_t rising  = (mode != MCP23017_INT_FALLING) ? gpio : 0x00;
    const uint8_t falling = (mode != MCP23017_INT_RISING) ? gpio : 0x00;

    device->int_rising[port]  = (device->int_rising[port] & ~gpio) | rising;
    device->int_falling[port] = (device->int_falling[port] & ~gpio) | falling;

    // Abilita gli interrupt sui pin
    MCP23017_ERROR_CHECK(update_register_8(device, reg_gpinten, gpio, gpio));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_detach_int(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    const uint8_t gpio
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_gpinten = REG_GPINTEN + port;
    const uint8_t reg_intcon  = REG_INTCON + port;
    const uint8_t reg_defval  = REG_DEFVAL + port;

    // Disabilita gli interrupt sui pin
    MCP23017_ERROR_CHECK(update_register_8(device, reg_gpinten, gpio, 0x00));

    // Resetta lo stato del registro INTCON
    MCP23017_ERROR_CHECK(update_register_8(device, reg_intcon, gpio, 0x00));

    // Resetta lo stato del registro DEFVAL
    MCP23017_ERROR_CHECK(update_register_8(device, reg_defval, gpio, 0x00));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_int_state(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    uint8_t *value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (!value)
        return MCP23017_ERR_INVALID_ARG;

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_intcap = REG_INTCAP + port;

    // Legge lo stato del registro INTCAP
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, reg_intcap, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_int_source(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    uint8_t *value
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (!value)
        return MCP23017_ERR_INVALID_ARG;

    // Seleziona il valore del registro in base alla porta
    const uint8_t reg_intf = REG_INTF + port;

    // Legge lo stato del registro INTF
    uint8_t reg_val = 0;
    MCP23017_ERROR_CHECK(read_register_8(device, reg_intf, &reg_val));

    *value = reg_val;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_int_event(
    const mcp23017_t *device,
    const mcp23017_port_t port,
    uint8_t *source,
    uint8_t *state
)
{
    // Verifica i parametri
    MCP23017_INPUT_CHECK(device, port);

    if (!source || !state)
        return MCP23017_ERR_INVALID_ARG;

    // Lettura della sorgente di interrupt
    uint8_t intf = 0;
    MCP23017_ERROR_CHECK(mcp23017_get_int_source(device, port, &intf));

    // Ritorna nel caso non ci siano interrupt
    if (!intf)
    {
        *source = 0x00;
        *state  = 0x00;
        return MCP23017_ERR_OK;
    }

    // Ottiene lo stato dei pin al momento dell'interrupt e resetta quest'ultimo
    uint8_t intcap = 0;
    MCP23017_ERROR_CHECK(mcp23017_get_int_state(device, port, &intcap));

    *source = filter_int_source(device, port, intf, intcap);
    *state  = intcap;

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_get_int_event_all(
    const mcp23017_t *device,
    uint16_t *source,
    uint16_t *state
)
{
    // Verifica i parametri
    if (!device || !source || !state)
        return MCP23017_ERR_INVALID_ARG;

    // Legge la sorgente di interrupt delle due porte
    uint16_t intf = 0;
    MCP23017_ERROR_CHECK(read_register_16(device, REG_INTF, &intf));

    const uint8_t intf_a = (uint8_t)intf;
    const uint8_t intf_b = (uint8_t)(intf >> 8);

    // Leggere INTCAP cancella l'interrupt: si leggono solo le porte che ne hanno uno
    uint8_t intcap_a = 0;
    uint8_t intcap_b = 0;

    if (intf_a && intf_b)
    {
        uint16_t intcap = 0;
        MCP23017_ERROR_CHECK(read_register_16(device, REG_INTCAP, &intcap));

        intcap_a = (uint8_t)intcap;
        intcap_b = (uint8_t)(intcap >> 8);
    } else if (intf_a)
    {
        MCP23017_ERROR_CHECK(mcp23017_get_int_state(device, MCP23017_PORT_A, &intcap_a));
    } else if (intf_b)
    {
        MCP23017_ERROR_CHECK(mcp23017_get_int_state(device, MCP23017_PORT_B, &intcap_b));
    }

    const uint8_t source_a = filter_int_source(device, MCP23017_PORT_A, intf_a, intcap_a);
    const uint8_t source_b = filter_int_source(device, MCP23017_PORT_B, intf_b, intcap_b);

    *source = (uint16_t)(source_a | (source_b << 8));
    *state  = (uint16_t)(intcap_a | (intcap_b << 8));

    return MCP23017_ERR_OK;
}

mcp23017_err_t mcp23017_set_isr_handler(
    mcp23017_t *device,
    mcp23017_isr_handler_t handler,
    void *context
)
{
    // Verifica i parametri
    if (!device || !handler)
        return MCP23017_ERR_INVALID_ARG;

    device->isr_handler = handler;
    device->isr_context = context;

    return MCP23017_ERR_OK;
}
