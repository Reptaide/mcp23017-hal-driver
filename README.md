# :package: MCP23017 HAL Driver Library
HAL Driver Library for the MCP23017 I/O Expander.

This driver has been developed to be hardware-independent.
This way, the functions present in the `core` can be used as-is on any other microcontroller.
The only functions that need to be adapted are those contained in the `platform` folder, as these are the ones that interface with and depend on the hardware.
Currently, only the `ESP32` implementation is available.

The library is not thread-safe: use each device from one task only. Several devices can share the same I2C bus, each with its own [address](#i2c-address).

## :clipboard: Requirements

### Core
- C99 or later. The headers can also be included from C++11 or later.
- Only the C standard library: `stddef.h` and `stdint.h`.

### ESP32 platform
- ESP-IDF 6.0.1, which compiles C code as C23 by default.
- The `esp_driver_i2c` and `esp_driver_gpio` components of ESP-IDF.

### Examples
- The same requirements as the ESP32 platform.

## :bulb: Examples
To get started with the driver, check out the `examples` folder for practical usage references.

| Example | What it shows | Wiring |
|---|---|---|
| `mcp23017_basic.c` | Configuration, output, pull-up and polarity of the pins | [Polling](#basic-and-polling), buttons not needed |
| `mcp23017_polling.c` | Two buttons, reading both ports every 20 ms | [Polling](#basic-and-polling) |
| `mcp23017_interrupt.c` | Two buttons, read when INTA or INTB signals a change | [Interrupt](#interrupt) |

## :electric_plug: Wiring
The diagrams show how the examples are wired, with an ESP32-H2 board, an MCP23017 breakout board and two buttons. The buttons connect the pin to GND and use the internal pull-up resistors of the MCP23017.

> [!WARNING]
> Always check that the GPIOs shown in the diagrams are free on your board before connecting them.

### Basic and polling
![MCP23017 wiring, basic and polling examples](docs/images/wiring-polling.svg)

### Interrupt
![MCP23017 wiring, interrupt example](docs/images/wiring-interrupt.svg)

### Pull-up resistors
SDA and SCL need pull-up resistors. Most breakout boards already have them: if yours does not, add a 4.7 kΩ resistor between each line and 3V3.

INTA and INTB do not need external resistors.

### I2C address
The address depends on the level of the A0, A1 and A2 pins. On the breakout board in the diagrams they are high when the solder jumpers are open, and low when the jumpers are closed:

| A2 | A1 | A0 | Address |
|:---:|:---:|:---:|:---:|
| low | low | low | `0x20` |
| low | low | high | `0x21` |
| low | high | low | `0x22` |
| low | high | high | `0x23` |
| high | low | low | `0x24` |
| high | low | high | `0x25` |
| high | high | low | `0x26` |
| high | high | high | `0x27` |

The examples use `0x27`.

### Using a single interrupt pin
INTA signals the changes of port A and INTB those of port B. To save a GPIO, connect only INTA and change these calls in the interrupt example:

```c
// INTA and INTB signal both ports
mcp23017_init_core(&device, MCP23017_CONFIG_MIRROR);

// Only INTA is connected
mcp23017_hal_setup_int(&device, GPIO_NUM_2, GPIO_NUM_NC);
```

In the task, read the events with `mcp23017_get_int_event_all` instead of `mcp23017_get_int_event`, and the pins with `mcp23017_get_gpio_all` instead of `mcp23017_get_gpio`. Port A is in bits 0-7 of the values and port B in bits 8-15.

## :warning: Limitations

- **GPA7 and GPB7 are output only.** The chip also accepts them as inputs, but a change on these pins during a read can corrupt SDA and make some I2C masters malfunction. The datasheet lists them as outputs only since revision D (June 2022).
- **`mcp23017_init_core` turns off all the outputs.** The MCP23017 is not reset together with the microcontroller: after a restart the outputs keep their state until this function sets all the pins back to inputs.
- **A pin that changes while an interrupt is pending does not generate another one.** To know the current level of the pins, read them with `mcp23017_get_gpio`.

## :books: References

- [MCP23017 Datasheet](https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP23017-Data-Sheet-DS20001952.pdf)
- [GPA7 & GPB7 Cannot Be Used as Inputs](https://support.microchip.com/s/article/GPA7---GPB7-Cannot-Be-Used-as-Inputs-In-MCP23017)

## :heavy_exclamation_mark: Disclaimer
This software is provided **"AS IS"**, without warranty of any kind.
The author(s) accept no responsibility for any damage to hardware, data loss, device malfunction, or any other direct or indirect consequences arising from the use or misuse of this code.

**Use at your own risk.** It is your sole responsibility to ensure that this software is appropriate and safe for your specific hardware and use case.

## :scroll: License
This project is released under the [MIT License](LICENSE).
