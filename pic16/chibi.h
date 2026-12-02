/*******************************************************************
    chibi wireless stack for PIC16F877 + MRF24J40MA.

    A port of chibiArduino's MRF24J40 driver to the PIC16F877 (368 bytes
    RAM). Frames use the same 802.15.4 format as chibiArduino, so PIC and
    Arduino nodes on the same channel and PAN ID can talk to each other.

    Differences from chibiArduino:
    - No interrupt routine. The radio's INT pin is polled, so call
      chibiDataRcvd() regularly from your main loop.
    - No receive ring buffer. A received frame stays in the radio's own
      RX memory until chibiGetData() reads it. If another frame arrives
      before you read it, the newer frame replaces the older one.
    - Payloads are limited to CHB_MAX_PAYLOAD bytes (chibi_cfg.h).
    - No AES, no command line, no promiscuous mode.
*******************************************************************/
#ifndef CHIBI_H
#define CHIBI_H

#include <stdint.h>
#include "chibi_cfg.h"

#define BROADCAST_ADDR  0xFFFF

// chibiTx() return values
enum
{
    CHB_SUCCESS                 = 0,
    CHB_CHANNEL_ACCESS_FAILURE  = 3,    // channel busy (CSMA failed)
    CHB_NO_ACK                  = 5,    // no ACK after 3 hardware retries
    CHB_TIMEOUT                 = 0x43, // radio never reported TX done
    CHB_INVALID_ARGUMENT        = 0x42
};

// chibiSetDataRate() values
enum
{
    CHB_RATE_250KBPS = 0,               // IEEE 802.15.4 standard
    CHB_RATE_625KBPS = 1                // MRF24J40 turbo mode
};

// Returns 1 if the radio answered, 0 if it could not be initialized.
uint8_t chibiInit(void);

void chibiSetShortAddr(uint16_t addr);
uint16_t chibiGetShortAddr(void);
void chibiSetIEEEAddr(const uint8_t *ieee_addr);
void chibiGetIEEEAddr(uint8_t *ieee_addr);

uint8_t chibiTx(uint16_t addr, const uint8_t *data, uint8_t len);
uint8_t chibiDataRcvd(void);
uint8_t chibiGetData(uint8_t *data);    // data: at least CHB_MAX_PAYLOAD bytes
uint8_t chibiGetRSSI(void);
uint16_t chibiGetSrcAddr(void);

uint8_t chibiSetChannel(uint8_t channel);
uint8_t chibiGetChannel(void);
uint8_t chibiSetDataRate(uint8_t rate);
void chibiSleepRadio(uint8_t enb);
uint8_t chibiGetRand(void);

uint8_t chibiRegRead(uint8_t addr);     // MRF24J40 short-address registers
void chibiRegWrite(uint8_t addr, uint8_t val);

#endif
