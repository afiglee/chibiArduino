/*******************************************************************
    Driver for the Microchip MRF24J40 (MRF24J40MA module) 2.4 GHz
    IEEE 802.15.4 transceiver.

    Implements the same chb_* driver interface as chb_drvr.c (Atmel
    AT86RF2xx). Selected when MRF24J40MA is set to 1 in chibiUsrCfg.h.

    Wiring (defaults, see chibiUsrCfg.h):
        CS     -> CHB_SPI_CS_PORT / CHB_SPI_CS_PIN
        RESET  -> CHB_MRF_RESET_PORT / CHB_MRF_RESET_PIN (the old SLP_TR pin)
        INT    -> the radio IRQ pin (CHB_INTP_PORT / CHB_INTP_PIN)
        WAKE   -> not used (tie low or leave unconnected)

    Redistribution and use under the same terms as the rest of the
    chibiArduino stack (see chb_drvr.c).
*******************************************************************/
#include "chb.h"
#include "chb_drvr.h"
#include "chb_buf.h"
#include "chb_spi.h"
#include "chb_eeprom.h"

// For handling Arduino 1.0 compatibility and backwards compatibility
#if ARDUINO >= 100
    #include "Arduino.h"
#else
    #include "WProgram.h"
#endif

// do not print out any messages in promiscuous mode
#if (CHIBI_PROMISCUOUS)
    const char chb_err_overflow[] PROGMEM = "";
    const char chb_err_init[] PROGMEM = "";
    const char chb_err_not_supported[] PROGMEM = "";
#else
    const char chb_err_overflow[] PROGMEM = "BUFFER FULL. TOSSING INCOMING DATA\n";
    const char chb_err_init[] PROGMEM = "RADIO NOT INITIALIZED PROPERLY\n";
    const char chb_err_not_supported[] PROGMEM = "FEATURE NOT SUPPORTED";
#endif

// how long chb_tx waits for the TX-done interrupt before giving up
#define CHB_MRF_TX_TIMEOUT_MS   100

static void chb_print_P(const char *msg)
{
    char buf[50];
    strcpy_P(buf, msg);
    Serial.print(buf);
}

static void chb_delay_us(U16 usec)
{
    delayMicroseconds(usec);
}

/**************************************************************************/
/*!
    Register access
*/
/**************************************************************************/
U8 chb_reg_read(U8 addr)
{
    U8 val;

    CHB_ENTER_CRIT();
    CHB_SPI_ENABLE();
    chb_xfer_byte((addr << 1) & 0x7E);          // short read: 0 aaaaaa 0
    val = chb_xfer_byte(0);
    CHB_SPI_DISABLE();
    CHB_LEAVE_CRIT();

    return val;
}

void chb_reg_write(U8 addr, U8 val)
{
    CHB_ENTER_CRIT();
    CHB_SPI_ENABLE();
    chb_xfer_byte(((addr << 1) & 0x7E) | 0x01); // short write: 0 aaaaaa 1
    chb_xfer_byte(val);
    CHB_SPI_DISABLE();
    CHB_LEAVE_CRIT();
}

U8 chb_long_reg_read(U16 addr)
{
    U8 val;

    CHB_ENTER_CRIT();
    CHB_SPI_ENABLE();
    chb_xfer_byte(0x80 | (addr >> 3));          // long read: 1 aaaaaaaaaa 0 xxxx
    chb_xfer_byte((addr << 5) & 0xE0);
    val = chb_xfer_byte(0);
    CHB_SPI_DISABLE();
    CHB_LEAVE_CRIT();

    return val;
}

void chb_long_reg_write(U16 addr, U8 val)
{
    CHB_ENTER_CRIT();
    CHB_SPI_ENABLE();
    chb_xfer_byte(0x80 | (addr >> 3));          // long write: 1 aaaaaaaaaa 1 xxxx
    chb_xfer_byte(((addr << 5) & 0xE0) | 0x10);
    chb_xfer_byte(val);
    CHB_SPI_DISABLE();
    CHB_LEAVE_CRIT();
}

void chb_reg_read_mod_write(U8 addr, U8 val, U8 mask)
{
    U8 tmp = chb_reg_read(addr);
    tmp &= ~mask;
    tmp |= (val & mask);
    chb_reg_write(addr, tmp);
}

/**************************************************************************/
/*!
    Reset the RF state machine. Needed after changing the channel or the
    data rate, and after waking up.
*/
/**************************************************************************/
static void chb_rf_reset()
{
    chb_reg_write(MRF_RFCTL, 0x04);
    chb_reg_write(MRF_RFCTL, 0x00);
    chb_delay_us(TIME_MRF_RF_RESET);
}

/**************************************************************************/
/*!
    Read a received frame out of the RX FIFO and into the chibi ring buffer.
    The ring buffer format matches the Atmel driver: a length byte (frame
    length including FCS) followed by that many frame bytes.
*/
/**************************************************************************/
static void chb_frame_read()
{
    U8 i, len;
    pcb_t *pcb = chb_get_pcb();

    // stop the radio from receiving into the FIFO while we read it
    chb_reg_write(MRF_BBREG1, MRF_BBREG1_RXDECINV);

    // RX FIFO layout: [len][frame ... FCS][LQI][RSSI], len includes the FCS
    len = chb_long_reg_read(MRF_RX_FIFO);

    if ((len >= CHB_MIN_FRAME_LENGTH) && (len <= CHB_MAX_FRAME_LENGTH))
    {
        pcb->ed  = chb_long_reg_read(MRF_RX_FIFO + 1 + len + 1);  // RSSI
        pcb->crc = 1;   // the MRF24J40 drops frames with a bad CRC

        if (len < (CHB_BUF_SZ - chb_buf_get_len()))
        {
            chb_buf_write(len);
            for (i=0; i<len; i++)
            {
                chb_buf_write(chb_long_reg_read(MRF_RX_FIFO + 1 + i));
            }
            pcb->rcvd_xfers++;
            pcb->data_rcv = true;
        }
        else
        {
            pcb->overflow++;
        }
    }

    // flush the FIFO and re-enable reception
    chb_reg_write(MRF_RXFLUSH, 0x01);
    chb_reg_write(MRF_BBREG1, 0x00);
}

/**************************************************************************/
/*!
    Interrupt service. Reading INTSTAT clears all pending flags, so every
    source is handled from the one read.
*/
/**************************************************************************/
void chb_direct_isr()
{
    pcb_t *pcb = chb_get_pcb();
    U8 intp_src = chb_reg_read(MRF_INTSTAT);

    if (intp_src & MRF_INT_TXN)
    {
        pcb->status = chb_reg_read(MRF_TXSTAT);
        pcb->trx_end = true;
    }

    if (intp_src & MRF_INT_RX)
    {
        chb_frame_read();
    }
}

#if (ILLUMINADO_ATMEGA4808 == 0)
ISR(CHB_RADIO_IRQ)
{
#if (USE_PINCHANGE_INTP == 1)
    // pin change interrupt fires on both edges; the INT pin is configured
    // active-high, so only service the rising edge
    if (!(CHB_INTP_PORT & _BV(CHB_INTP_PIN)))
    {
        return;
    }
#endif
    chb_direct_isr();
}
#endif

/**************************************************************************/
/*!
    Addressing
*/
/**************************************************************************/
void chb_set_ieee_addr(U8 *addr)
{
    U8 i;

    chb_eeprom_write(CHB_EEPROM_IEEE_ADDR, addr, 8);
    for (i=0; i<8; i++)
    {
        chb_reg_write(MRF_EADR0 + i, addr[i]);
    }
}

void chb_get_ieee_addr(U8 *addr)
{
    chb_eeprom_read(CHB_EEPROM_IEEE_ADDR, addr, 8);
}

void chb_set_short_addr(U16 addr)
{
    U8 *addr_ptr = (U8 *)&addr;
    pcb_t *pcb = chb_get_pcb();

    chb_eeprom_write(CHB_EEPROM_SHORT_ADDR, addr_ptr, 2);
    chb_reg_write(MRF_SADRL, addr & 0xFF);
    chb_reg_write(MRF_SADRH, addr >> 8);
    pcb->src_addr = addr;
}

U16 chb_get_short_addr()
{
    U8 addr[2];

    chb_eeprom_read(CHB_EEPROM_SHORT_ADDR, addr, 2);
    return *(U16 *)addr;
}

/**************************************************************************/
/*!
    Channels 11 - 26 (2.4 GHz)
*/
/**************************************************************************/
U8 chb_set_channel(U8 channel)
{
    if ((channel < 11) || (channel > 26))
    {
        return RADIO_INVALID_ARGUMENT;
    }

    chb_long_reg_write(MRF_RFCON0, ((channel - 11) << 4) | 0x03);
    chb_rf_reset();

    return (chb_get_channel() == channel) ? RADIO_SUCCESS : RADIO_TIMED_OUT;
}

U8 chb_get_channel()
{
    return (chb_long_reg_read(MRF_RFCON0) >> 4) + 11;
}

U8 chb_get_part_num()
{
    return CHB_MRF24J40;
}

/**************************************************************************/
/*!
    0 = 250 kbps (802.15.4), 1 = 625 kbps (MRF24J40 turbo mode).
    Both ends of a link must use the same rate.
*/
/**************************************************************************/
U8 chb_set_datarate(U8 rate)
{
    switch (rate)
    {
    case CHB_RATE_250KBPS:
        chb_reg_write(MRF_BBREG0, 0x00);
        chb_reg_write(MRF_BBREG3, 0xD8);
        chb_reg_write(MRF_BBREG4, 0x9C);
        break;

    case CHB_RATE_625KBPS:
        chb_reg_write(MRF_BBREG0, 0x01);
        chb_reg_write(MRF_BBREG3, 0x38);
        chb_reg_write(MRF_BBREG4, 0x5C);
        break;

    default:
        chb_print_P(chb_err_not_supported);
        return 0;
    }

    // reset the baseband to apply the change
    chb_reg_write(MRF_SOFTRST, 0x02);
    chb_rf_reset();
    return 1;
}

/**************************************************************************/
/*!
    The MRF24J40 has no random number generator. Build a byte from the
    least significant bit of repeated RSSI (noise) measurements.
*/
/**************************************************************************/
U8 chb_get_rand()
{
    U8 i, rnd = 0;
    U16 timeout;

    for (i=0; i<8; i++)
    {
        // start an RSSI measurement, keep RSSI-append mode enabled
        chb_reg_write(MRF_BBREG6, 0xC0);
        for (timeout = 1000; timeout && !(chb_reg_read(MRF_BBREG6) & 0x01); timeout--)
        {
            chb_delay_us(1);
        }
        rnd = (rnd << 1) | (chb_long_reg_read(MRF_RSSI) & 0x01);
    }
    chb_reg_write(MRF_BBREG6, 0x40);
    return rnd;
}

// Modulation modes are an AT86RF2xx feature. The MRF24J40 only has
// O-QPSK, so these are kept for API compatibility.
void chb_set_mode(U8 mode)
{
    (void)mode;
}

uint8_t chb_get_mode()
{
    return chb_reg_read(MRF_BBREG0);
}

// The MRF24J40 hardware always retries an unacknowledged frame 3 times
// (macMaxFrameRetries); it can't be changed.
void chb_set_retries(uint8_t retries)
{
    (void)retries;
    chb_print_P(chb_err_not_supported);
}

/**************************************************************************/
/*!
    Transmit a frame. hdr[0] is the PHY length (header + payload + FCS),
    followed by the CHB_HDR_SZ byte MAC header.
*/
/**************************************************************************/
U8 chb_tx(U8 *hdr, U8 *data, U8 len)
{
    U8 i, txstat;
    U16 addr = MRF_TX_NORMAL_FIFO;
    unsigned long start;
    pcb_t *pcb = chb_get_pcb();

    if ((CHB_HDR_SZ + len) > (CHB_MAX_FRAME_LENGTH - CHB_FCS_LEN))
    {
        return RADIO_INVALID_ARGUMENT;
    }

    // TX normal FIFO: [header len][frame len (no FCS)][header][payload]
    chb_long_reg_write(addr++, CHB_HDR_SZ);
    chb_long_reg_write(addr++, CHB_HDR_SZ + len);
    for (i=1; i<=CHB_HDR_SZ; i++)
    {
        chb_long_reg_write(addr++, hdr[i]);
    }
    for (i=0; i<len; i++)
    {
        chb_long_reg_write(addr++, data[i]);
    }

    // trigger the transmission. request an ACK if the frame asks for one;
    // the radio then retries automatically.
    pcb->trx_end = false;
    chb_reg_write(MRF_TXNCON, MRF_TXNCON_TRIG |
                  ((hdr[1] & (1 << CHB_ACK_REQ_POS)) ? MRF_TXNCON_ACKREQ : 0));

    start = millis();
    while (!pcb->trx_end)
    {
        if ((millis() - start) > CHB_MRF_TX_TIMEOUT_MS)
        {
            return RADIO_TIMED_OUT;
        }
    }
    pcb->trx_end = false;

    txstat = pcb->status;
    if (!(txstat & MRF_TXSTAT_FAIL))
    {
        return CHB_SUCCESS;
    }
    return (txstat & MRF_TXSTAT_CCAFAIL) ? CHB_CHANNEL_ACCESS_FAILURE : CHB_NO_ACK;
}

/**************************************************************************/
/*!
    Sleep / wake. Uses register-triggered (immediate) wake, so the WAKE pin
    is not needed.
*/
/**************************************************************************/
void chb_sleep(U8 enb)
{
    if (enb)
    {
        chb_reg_write(MRF_SOFTRST, 0x04);   // reset power management
        chb_reg_write(MRF_WAKECON, 0x80);   // immediate wake-up via register
        chb_reg_write(MRF_SLPACK, 0x80);    // go to sleep
    }
    else
    {
        chb_reg_write(MRF_WAKECON, 0xC0);   // REGWAKE = 1
        chb_reg_write(MRF_WAKECON, 0x80);   // REGWAKE = 0
        chb_delay_us(TIME_MRF_RESET_US);    // wait for the oscillator
        chb_rf_reset();
    }
}

/**************************************************************************/
/*!
    Initialize the radio registers (MRF24J40 datasheet, section 3.2).
*/
/**************************************************************************/
static uint8_t chb_radio_init()
{
    U8 i, ieee_addr[8];
    U16 short_addr;

#if (ILLUMINADO_ATMEGA4808 == 0)
    // hardware reset
    CHB_MRF_RESET_PORT &= ~_BV(CHB_MRF_RESET_PIN);
    chb_delay_us(TIME_MRF_RESET_US);
    CHB_MRF_RESET_PORT |= _BV(CHB_MRF_RESET_PIN);
    chb_delay_us(TIME_MRF_RESET_US);
#endif

    // software reset of power management, baseband and MAC
    chb_reg_write(MRF_SOFTRST, 0x07);
    for (i=0; (i < 100) && (chb_reg_read(MRF_SOFTRST) & 0x07); i++)
    {
        chb_delay_us(10);
    }

    chb_reg_write(MRF_PACON2, 0x98);        // FIFO enable, TXONTS = 6
    chb_reg_write(MRF_TXSTBL, 0x95);        // RFSTBL = 9
    chb_long_reg_write(MRF_RFCON1, 0x01);   // VCO optimize
    chb_long_reg_write(MRF_RFCON2, 0x80);   // PLL enable
    chb_long_reg_write(MRF_RFCON6, 0x90);   // TX filter, 20 MHz clock recovery
    chb_long_reg_write(MRF_RFCON7, 0x80);   // 100 kHz internal sleep clock
    chb_long_reg_write(MRF_RFCON8, 0x10);   // VCO control
    chb_long_reg_write(MRF_SLPCON1, 0x21);  // CLKOUT disabled, sleep clock divisor

    // clear channel assessment
#if (CHB_CCA_MODE == 2)
    chb_reg_write(MRF_BBREG2, 0x78);        // carrier sense
#elif (CHB_CCA_MODE == 3)
    chb_reg_write(MRF_BBREG2, 0xF8);        // carrier sense and energy
#else
    chb_reg_write(MRF_BBREG2, 0x80);        // energy above threshold
#endif
    chb_reg_write(MRF_CCAEDTH, 0x60);       // ED threshold, ~-69 dBm
    chb_reg_write(MRF_BBREG6, 0x40);        // append RSSI to received frames

    // interrupt pin active high (rising edge), sleep clock off
    chb_long_reg_write(MRF_SLPCON0, 0x03);

#if (CHIBI_PROMISCUOUS == 1)
    chb_reg_write(MRF_RXMCR, MRF_RXMCR_PROMI | 0x20);   // promiscuous, no auto-ACK
#else
    chb_reg_write(MRF_RXMCR, 0x00);
#endif

    // transmit power
    chb_long_reg_write(MRF_RFCON3, CHB_MRF_TX_PWR);

    // channel (also resets the RF state machine)
    chb_set_channel(CHB_2_4GHZ_DEFAULT_CHANNEL);

    // addresses
    chb_reg_write(MRF_PANIDL, CHB_PAN_ID & 0xFF);
    chb_reg_write(MRF_PANIDH, CHB_PAN_ID >> 8);

    short_addr = chb_get_short_addr();
    chb_reg_write(MRF_SADRL, short_addr & 0xFF);
    chb_reg_write(MRF_SADRH, short_addr >> 8);

    chb_get_ieee_addr(ieee_addr);
    for (i=0; i<8; i++)
    {
        chb_reg_write(MRF_EADR0 + i, ieee_addr[i]);
    }

    // enable the TX-done and RX interrupts (enable bits are active low)
    chb_reg_write(MRF_INTCON, (U8)~(MRF_INT_TXN | MRF_INT_RX));

    // clear any pending interrupt flags
    chb_reg_read(MRF_INTSTAT);

    // enable the mcu interrupt pin
    CFG_CHB_INTP();

    // check that the radio is really there by reading back a register
    return ((chb_reg_read(MRF_PANIDL) == (CHB_PAN_ID & 0xFF)) &&
            (chb_reg_read(MRF_PANIDH) == (CHB_PAN_ID >> 8)));
}

/**************************************************************************/
/*!
    Initialize the complete driver.
*/
/**************************************************************************/
void chb_drvr_init()
{
    chb_spi_init();

#if (ILLUMINADO_ATMEGA4808 == 0)
    CHB_MRF_RESET_DDIR |= _BV(CHB_MRF_RESET_PIN);
    CHB_MRF_RESET_PORT |= _BV(CHB_MRF_RESET_PIN);
#endif

    for (int i=0; i<3; i++)
    {
        if (chb_radio_init())
        {
            return;
        }
        delay(100);
    }
    chb_print_P(chb_err_init);
}
