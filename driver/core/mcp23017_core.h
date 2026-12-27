/*
 * SPDX-License-Identifier: MIT
 *
 * Copyright (c) 2026 Reptaide.
 *
 * Released under the terms of the MIT License.
 * See LICENSE in the root of this repository for the full license text.
 */

#ifndef MCP23017_CORE_H
#define MCP23017_CORE_H

#include <stddef.h>
#include <stdint.h>

#define MCP23017_I2C_MAX_SCL_SPEED 400000U // Velocità massima del bus I2C in Hz

#ifdef __cplusplus
extern "C" {
#endif

    typedef struct mcp23017_t mcp23017_t;

    /**
     * @brief Definisce i possibili errori restituiti dalle funzioni.
     */
    typedef enum {
        MCP23017_ERR_OK = 0,      // Successo
        MCP23017_ERR_INVALID_ARG, // Parametri non validi
        MCP23017_ERR_FAIL,        // Errore di comunicazione
        MCP23017_ERR_TIMEOUT,     // Tempo massimo scaduto
    } mcp23017_err_t;

    /**
     * @brief Definisce le porte del dispositivo.
     */
    typedef enum {
        MCP23017_PORT_A = 0, // Pin GPA0-GPA7
        MCP23017_PORT_B = 1, // Pin GPB0-GPB7
    } mcp23017_port_t;

    /**
     * @brief Definisce le modalità di trigger dell'interrupt.
     */
    typedef enum {
        MCP23017_INT_BOTH    = 0, // Entrambi i fronti
        MCP23017_INT_FALLING = 1, // Fronte di discesa
        MCP23017_INT_RISING  = 2, // Fronte di salita
    } mcp23017_int_mode_t;

    /**
     * @brief Definisce i bit della configurazione, combinabili con l'operatore OR.
     */
    typedef enum {
        MCP23017_CONFIG_MIRROR = 0x40, // INTA e INTB segnalano entrambe le porte
        MCP23017_CONFIG_SEQOP  = 0x20, // Disabilita l'incremento automatico dell'indirizzo
        MCP23017_CONFIG_DISSLW = 0x10, // Disabilita il controllo dello slew rate di SDA
        MCP23017_CONFIG_ODR    = 0x04, // INTA e INTB open-drain, ignora INTPOL
        MCP23017_CONFIG_INTPOL = 0x02, // INTA e INTB attivi alti
    } mcp23017_config_t;

    /**
     * @brief Definisce le firme delle funzioni che ogni platform deve implementare.
     */
    typedef mcp23017_err_t (*mcp23017_read_register_t)(
        void *context,
        const uint8_t reg,
        const size_t length,
        uint8_t *data
    );

    typedef mcp23017_err_t (*mcp23017_write_register_t)(
        void *context,
        const uint8_t reg,
        const size_t length,
        const uint8_t *data
    );

    /**
     * @brief Definisce la firma della funzione chiamata all'arrivo di un interrupt.
     */
    typedef void (*mcp23017_isr_handler_t)(
        mcp23017_t *device,
        const mcp23017_port_t port,
        void *context
    );

    /**
     * @brief Definisce le funzioni della platform usate dal core per comunicare con l'hardware.
     */
    typedef struct {
        mcp23017_read_register_t i2c_read;
        mcp23017_write_register_t i2c_write;
    } mcp23017_platform_t;

    /**
     * @brief Definisce la struttura del dispositivo. Il core non conosce l'hardware: ogni platform
     * lo definisce nella propria struttura, a cui punta context.
     */
    struct mcp23017_t {
        void *context;                       // Puntatore ai dati della platform
        const mcp23017_platform_t *platform; // Puntatore alla struttura platform
        uint8_t int_rising[2];               // Pin che segnalano la salita per le porte A/B
        uint8_t int_falling[2];              // Pin che segnalano la discesa per le porte A/B
        mcp23017_isr_handler_t isr_handler;  // Funzione chiamata all'arrivo di un interrupt
        void *isr_context;                   // Contesto passato a isr_handler
    };

    /**
     * @brief Inizializza il core del dispositivo MCP23017.
     *
     * Riporta i registri ai valori di accensione: i pin tornano input e le uscite si spengono.
     * GPA7 e GPB7 vanno usati solo come output: come input possono disturbare SDA.
     * Va chiamata prima di tutte le altre funzioni.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] config                Bitmask di mcp23017_config_t, 0x00 per i valori predefiniti.
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_init_core(mcp23017_t *device, const uint8_t config);

    /**
     * @brief Ottiene la configurazione del dispositivo.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[out] value                Bitmask di mcp23017_config_t.
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_config(const mcp23017_t *device, uint8_t *value);

    /**
     * @brief Imposta la configurazione del dispositivo.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] bitmask               Bitmask di mcp23017_config_t dei bit da modificare.
     * @param[in] value                 Nuovo valore dei bit, già posizionati.
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_set_config(
        const mcp23017_t *device,
        const uint8_t bitmask,
        const uint8_t value
    );

    /**
     * @brief Ottiene lo stato logico dei pin relativi alla porta specificata. Cancella un eventuale
     * interrupt in attesa sulla porta.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[in]  port                 Porta del dispositivo.
     * @param[out] value                Bitmask dello stato logico dei pin (0: basso, 1: alto).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_gpio(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        uint8_t *value
    );

    /**
     * @brief Imposta lo stato logico dei pin di output relativi alla porta specificata.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] port                  Porta del dispositivo.
     * @param[in] gpio                  Bitmask dei pin da modificare.
     * @param[in] value                 Bitmask dello stato logico dei pin (0: basso, 1: alto).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_set_gpio(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        const uint8_t gpio,
        const uint8_t value
    );

    /**
     * @brief Ottiene in burst lo stato logico dei pin delle porte A e B. Cancella gli eventuali
     * interrupt in attesa sulle due porte.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[out] value                Stato dei pin (bit [0-7]: porta A, bit [8-15]: porta B).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_gpio_all(const mcp23017_t *device, uint16_t *value);

    /**
     * @brief Imposta in burst lo stato logico dei pin di output delle porte A e B.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] gpio                  Pin da modificare (bit [0-7]: porta A, bit [8-15]: porta B).
     * @param[in] value                 Stato dei pin (bit [0-7]: porta A, bit [8-15]: porta B).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_set_gpio_all(
        const mcp23017_t *device,
        const uint16_t gpio,
        const uint16_t value
    );

    /**
     * @brief Ottiene la direzione dei pin relativi alla porta specificata.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[in]  port                 Porta del dispositivo.
     * @param[out] value                Bitmask della direzione dei pin (0: output, 1: input).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_direction(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        uint8_t *value
    );

    /**
     * @brief Imposta la direzione dei pin relativi alla porta specificata.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] port                  Porta del dispositivo.
     * @param[in] gpio                  Bitmask dei pin da modificare.
     * @param[in] value                 Bitmask della direzione dei pin (0: output, 1: input).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_set_direction(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        const uint8_t gpio,
        const uint8_t value
    );

    /**
     * @brief Ottiene la polarità dei pin relativi alla porta specificata.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[in]  port                 Porta del dispositivo.
     * @param[out] value                Bitmask della polarità dei pin (0: normale, 1: invertita).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_polarity(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        uint8_t *value
    );

    /**
     * @brief Imposta la polarità dei pin relativi alla porta specificata. Con la polarità invertita
     * la lettura di un pin restituisce il valore opposto al suo stato logico.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] port                  Porta del dispositivo.
     * @param[in] gpio                  Bitmask dei pin da modificare.
     * @param[in] value                 Bitmask della polarità dei pin (0: normale, 1: invertita).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_set_polarity(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        const uint8_t gpio,
        const uint8_t value
    );

    /**
     * @brief Ottiene lo stato dei pull-up interni dei pin relativi alla porta specificata.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[in]  port                 Porta del dispositivo.
     * @param[out] value                Bitmask dei pull-up (0: disabilitato, 1: abilitato).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_pullup(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        uint8_t *value
    );

    /**
     * @brief Imposta i pull-up interni dei pin relativi alla porta specificata.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] port                  Porta del dispositivo.
     * @param[in] gpio                  Bitmask dei pin da modificare.
     * @param[in] value                 Bitmask dei pull-up (0: disabilitato, 1: abilitato).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_set_pullup(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        const uint8_t gpio,
        const uint8_t value
    );

    /**
     * @brief Abilita gli interrupt dei pin selezionati nella bitmask. Ogni pin mantiene la propria
     * modalità. Cancella un eventuale interrupt in attesa sulla porta.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] port                  Porta del dispositivo.
     * @param[in] gpio                  Bitmask dei pin da modificare.
     * @param[in] mode                  Fronte che genera l'interrupt.
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_attach_int(
        mcp23017_t *device,
        const mcp23017_port_t port,
        const uint8_t gpio,
        const mcp23017_int_mode_t mode
    );

    /**
     * @brief Disabilita gli interrupt dei pin selezionati nella bitmask.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] port                  Porta del dispositivo.
     * @param[in] gpio                  Bitmask dei pin da modificare.
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_detach_int(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        const uint8_t gpio
    );

    /**
     * @brief Ottiene lo stato logico dei pin al momento dell'interrupt, senza tenere conto della
     * modalità di trigger. Cancella un eventuale interrupt in attesa sulla porta.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[in]  port                 Porta del dispositivo.
     * @param[out] value                Bitmask dello stato logico dei pin (0: basso, 1: alto).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_int_state(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        uint8_t *value
    );

    /**
     * @brief Ottiene i pin che hanno generato un interrupt, senza tenere conto della modalità di
     * trigger.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[in]  port                 Porta del dispositivo.
     * @param[out] value                Bitmask dei pin (0: nessun interrupt, 1: interrupt).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_int_source(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        uint8_t *value
    );

    /**
     * @brief Ottiene i pin che hanno generato un interrupt e il loro stato logico, tenendo conto
     * della modalità di trigger. Cancella un eventuale interrupt in attesa sulla porta.
     *
     * Con un interrupt in attesa il chip non segnala altri cambi. Per leggere lo stato attuale dei
     * pin usare mcp23017_get_gpio.
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[in]  port                 Porta del dispositivo.
     * @param[out] source               Bitmask dei pin (0: nessun interrupt, 1: interrupt).
     * @param[out] state                Stato dei pin al momento dell'interrupt (0: basso, 1: alto).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_int_event(
        const mcp23017_t *device,
        const mcp23017_port_t port,
        uint8_t *source,
        uint8_t *state
    );

    /**
     * @brief Ottiene gli eventi di interrupt delle porte A e B, come mcp23017_get_int_event.
     * Utile quando un solo pin di interrupt segnala entrambe le porte (MCP23017_CONFIG_MIRROR).
     *
     * @param[in]  device               Dispositivo MCP23017.
     * @param[out] source               Pin (bit [0-7]: porta A, bit [8-15]: porta B).
     * @param[out] state                Stato dei pin (0x00 per una porta senza interrupt).
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     * @retval MCP23017_ERR_FAIL        Errore di comunicazione I2C.
     * @retval MCP23017_ERR_TIMEOUT     Tempo massimo della transazione I2C scaduto.
     */
    mcp23017_err_t mcp23017_get_int_event_all(
        const mcp23017_t *device,
        uint16_t *source,
        uint16_t *state
    );

    /**
     * @brief Registra la funzione chiamata all'arrivo di un interrupt.
     *
     * @param[in] device                Dispositivo MCP23017.
     * @param[in] handler               Funzione chiamata dalla ISR.
     * @param[in] context               Contesto passato alla funzione. NULL se inutilizzato.
     * @retval MCP23017_ERR_OK          Successo.
     * @retval MCP23017_ERR_INVALID_ARG Parametri non validi.
     */
    mcp23017_err_t mcp23017_set_isr_handler(
        mcp23017_t *device,
        mcp23017_isr_handler_t handler,
        void *context
    );

#ifdef __cplusplus
}
#endif

#endif // MCP23017_CORE_H
