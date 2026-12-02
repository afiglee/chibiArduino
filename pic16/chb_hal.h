/*******************************************************************
    chibi for PIC16F877: hardware layer (SPI, pins, EEPROM, delays).
*******************************************************************/
#ifndef CHB_HAL_H
#define CHB_HAL_H

#include <xc.h>
#include <stdint.h>
#include "chibi_cfg.h"

#define CHB_SPI_ENABLE()    do { CHB_CS_PIN = 0; } while (0)
#define CHB_SPI_DISABLE()   do { CHB_CS_PIN = 1; } while (0)

#define CHB_RST_LOW()       do { CHB_RST_PIN = 0; } while (0)
#define CHB_RST_HIGH()      do { CHB_RST_PIN = 1; } while (0)

// The MRF24J40 INT output is configured active high.
#define CHB_IRQ_ASSERTED()  (CHB_INT_PIN)

void chb_hal_init(void);
uint8_t chb_xfer_byte(uint8_t data);
void chb_eeprom_read(uint8_t addr, uint8_t *buf, uint8_t len);
void chb_eeprom_write(uint8_t addr, const uint8_t *buf, uint8_t len);
void chb_delay_ms(uint16_t ms);

#endif
