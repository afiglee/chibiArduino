/*******************************************************************
    Driver for the Microchip MRF24J40 (MRF24J40MA module) 2.4 GHz
    IEEE 802.15.4 transceiver.

    This driver provides the same chb_* interface as the Atmel AT86RF2xx
    driver (chb_drvr.c), so the rest of the chibiArduino stack is unchanged.
    It is selected when MRF24J40MA is set to 1 in chibiUsrCfg.h.

    Redistribution and use under the same terms as the rest of the
    chibiArduino stack (see chb_drvr.h).
*******************************************************************/
#ifndef CHIBI_DRVR_MRF24J40_H
#define CHIBI_DRVR_MRF24J40_H

#include <avr/io.h>
#include <avr/interrupt.h>
#include "chibiUsrCfg.h"
#include "types.h"

#define CHB_ENTER_CRIT()    {U8 volatile saved_sreg = SREG; cli()
#define CHB_LEAVE_CRIT()    SREG = saved_sreg;}

#define MAX_RETRIES 10

// Value returned by chb_get_part_num() for this radio. The MRF24J40 has no
// part number register, so this is a fixed identifier.
#define CHB_MRF24J40    0x24

/**************************************************************************/
/*!
    MRF24J40 short address registers (6-bit address space).
*/
/**************************************************************************/
enum
{
    MRF_RXMCR       = 0x00,
    MRF_PANIDL      = 0x01,
    MRF_PANIDH      = 0x02,
    MRF_SADRL       = 0x03,
    MRF_SADRH       = 0x04,
    MRF_EADR0       = 0x05,     // EADR0..EADR7 = 0x05..0x0C
    MRF_RXFLUSH     = 0x0D,
    MRF_ORDER       = 0x10,
    MRF_TXMCR       = 0x11,
    MRF_ACKTMOUT    = 0x12,
    MRF_PACON2      = 0x18,
    MRF_TXNCON      = 0x1B,
    MRF_WAKECON     = 0x22,
    MRF_TXSTAT      = 0x24,
    MRF_SOFTRST     = 0x2A,
    MRF_TXSTBL      = 0x2E,
    MRF_INTSTAT     = 0x31,
    MRF_INTCON      = 0x32,
    MRF_SLPACK      = 0x35,
    MRF_RFCTL       = 0x36,
    MRF_BBREG0      = 0x38,
    MRF_BBREG1      = 0x39,
    MRF_BBREG2      = 0x3A,
    MRF_BBREG3      = 0x3B,
    MRF_BBREG4      = 0x3C,
    MRF_BBREG6      = 0x3E,
    MRF_CCAEDTH     = 0x3F
};

/**************************************************************************/
/*!
    MRF24J40 long address registers and memory (10-bit address space).
*/
/**************************************************************************/
enum
{
    MRF_TX_NORMAL_FIFO  = 0x000,
    MRF_RFCON0          = 0x200,
    MRF_RFCON1          = 0x201,
    MRF_RFCON2          = 0x202,
    MRF_RFCON3          = 0x203,
    MRF_RFCON6          = 0x206,
    MRF_RFCON7          = 0x207,
    MRF_RFCON8          = 0x208,
    MRF_RFSTATE         = 0x20F,
    MRF_RSSI            = 0x210,
    MRF_SLPCON0         = 0x211,
    MRF_SLPCON1         = 0x220,
    MRF_RX_FIFO         = 0x300
};

// INTSTAT / INTCON bits
#define MRF_INT_TXN         0x01
#define MRF_INT_RX          0x08

// TXSTAT bits
#define MRF_TXSTAT_FAIL     0x01
#define MRF_TXSTAT_CCAFAIL  0x20

// TXNCON bits
#define MRF_TXNCON_TRIG     0x01
#define MRF_TXNCON_ACKREQ   0x04

// RXMCR bits
#define MRF_RXMCR_PROMI     0x01
#define MRF_RXMCR_ERRPKT    0x02

// BBREG1: disable reception while the RX FIFO is read
#define MRF_BBREG1_RXDECINV 0x04

enum
{
    CHB_MIN_FRAME_LENGTH = 3,
    CHB_MAX_FRAME_LENGTH = 0x7f
};

enum
{
    TIME_MRF_RESET_US   = 2000,     // hold time / settle time around a reset
    TIME_MRF_RF_RESET   = 192       // settle time after an RF state machine reset
};

// Status codes, kept identical to the Atmel driver so the rest of the stack
// and user sketches see the same values.
enum{
    RADIO_SUCCESS = 0x40,
    RADIO_UNSUPPORTED_DEVICE,
    RADIO_INVALID_ARGUMENT,
    RADIO_TIMED_OUT,
    RADIO_WRONG_STATE,
    RADIO_BUSY_STATE,
    RADIO_STATE_TRANSITION_FAILED,
    RADIO_CCA_IDLE,
    RADIO_CCA_BUSY,
    RADIO_TRX_BUSY,
    RADIO_BAT_LOW,
    RADIO_BAT_OK,
    RADIO_CRC_FAILED,
    RADIO_CHANNEL_ACCESS_FAILURE,
    RADIO_NO_ACK,
};

// Data rate values for chb_set_datarate()
enum
{
    CHB_RATE_250KBPS = 0,           // IEEE 802.15.4 standard rate
    CHB_RATE_625KBPS = 1            // MRF24J40 proprietary "turbo" mode
};

/**************************************************************************/
/*!
    Function Prototypes
*/
/**************************************************************************/
// init
void chb_drvr_init();

// data access. chb_reg_read/write access the short address registers,
// chb_long_reg_read/write access the long address registers.
U8 chb_reg_read(U8 addr);
void chb_reg_write(U8 addr, U8 val);
U8 chb_long_reg_read(U16 addr);
void chb_long_reg_write(U16 addr, U8 val);
void chb_reg_read_mod_write(U8 addr, U8 val, U8 mask);

// general configuration
U8 chb_set_channel(U8 channel);
U8 chb_get_channel();
void chb_set_ieee_addr(U8 *addr);
void chb_get_ieee_addr(U8 *addr);
void chb_set_short_addr(U16 addr);
U16 chb_get_short_addr();
void chb_sleep(U8 enb);
U8 chb_get_part_num();
U8 chb_set_datarate(U8 rate);
U8 chb_get_rand();
void chb_set_mode(U8 mode);
uint8_t chb_get_mode();
void chb_set_retries(uint8_t retries);

// data transmit
U8 chb_tx(U8 *hdr, U8 *data, U8 len);

// interrupt service, called from the radio IRQ
void chb_direct_isr();

#endif
