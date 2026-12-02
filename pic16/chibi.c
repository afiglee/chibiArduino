/*******************************************************************
    chibi wireless stack for PIC16F877 + MRF24J40MA.
    MRF24J40 driver and the chibi frame layer. See chibi.h.
*******************************************************************/
#include "chibi.h"
#include "chb_hal.h"

/**************************************************************************/
/*  MRF24J40 registers                                                    */
/**************************************************************************/
// short addresses
#define MRF_RXMCR       0x00
#define MRF_PANIDL      0x01
#define MRF_PANIDH      0x02
#define MRF_SADRL       0x03
#define MRF_SADRH       0x04
#define MRF_EADR0       0x05
#define MRF_RXFLUSH     0x0D
#define MRF_PACON2      0x18
#define MRF_TXNCON      0x1B
#define MRF_WAKECON     0x22
#define MRF_TXSTAT      0x24
#define MRF_SOFTRST     0x2A
#define MRF_TXSTBL      0x2E
#define MRF_INTSTAT     0x31
#define MRF_INTCON      0x32
#define MRF_SLPACK      0x35
#define MRF_RFCTL       0x36
#define MRF_BBREG0      0x38
#define MRF_BBREG1      0x39
#define MRF_BBREG2      0x3A
#define MRF_BBREG3      0x3B
#define MRF_BBREG4      0x3C
#define MRF_BBREG6      0x3E
#define MRF_CCAEDTH     0x3F

// long addresses
#define MRF_TX_FIFO     0x000
#define MRF_RFCON0      0x200
#define MRF_RFCON1      0x201
#define MRF_RFCON2      0x202
#define MRF_RFCON3      0x203
#define MRF_RFCON6      0x206
#define MRF_RFCON7      0x207
#define MRF_RFCON8      0x208
#define MRF_RSSI        0x210
#define MRF_SLPCON0     0x211
#define MRF_SLPCON1     0x220
#define MRF_RX_FIFO     0x300

#define MRF_INT_TXN         0x01
#define MRF_INT_RX          0x08
#define MRF_TXSTAT_FAIL     0x01
#define MRF_TXSTAT_CCAFAIL  0x20
#define MRF_TXNCON_TRIG     0x01
#define MRF_TXNCON_ACKREQ   0x04
#define MRF_BBREG1_RXDECINV 0x04

/**************************************************************************/
/*  chibi frame format (same as chibiArduino)                             */
/**************************************************************************/
#define CHB_HDR_SZ      9       // FCF(2) + seq(1) + PAN(2) + dest(2) + src(2)
#define CHB_FCS_LEN     2
#define CHB_FCF_BYTE_0  0x41    // data frame, PAN ID compression
#define CHB_FCF_BYTE_1  0x98    // 16-bit dest and src addresses
#define CHB_ACK_REQ     0x20

#define CHB_TX_TIMEOUT_100US    1000    // 100 ms

/**************************************************************************/
/*  State (about 15 bytes of RAM)                                          */
/**************************************************************************/
static uint16_t src_addr;           // our short address
static uint16_t rx_src_addr;        // source of the last frame read
static uint16_t prev_src_addr;      // for duplicate rejection
static uint8_t  seq;
static uint8_t  prev_seq;
static uint8_t  rx_rssi;
static uint8_t  tx_stat;
static __bit    tx_done;
static __bit    rx_pending;

/**************************************************************************/
/*  Register access                                                        */
/**************************************************************************/
uint8_t chibiRegRead(uint8_t addr)
{
    uint8_t val;

    CHB_SPI_ENABLE();
    chb_xfer_byte((uint8_t)((addr << 1) & 0x7E));           // short read
    val = chb_xfer_byte(0);
    CHB_SPI_DISABLE();
    return val;
}

void chibiRegWrite(uint8_t addr, uint8_t val)
{
    CHB_SPI_ENABLE();
    chb_xfer_byte((uint8_t)(((addr << 1) & 0x7E) | 0x01));  // short write
    chb_xfer_byte(val);
    CHB_SPI_DISABLE();
}

static uint8_t mrf_long_read(uint16_t addr)
{
    uint8_t val;

    CHB_SPI_ENABLE();
    chb_xfer_byte((uint8_t)(0x80 | (addr >> 3)));
    chb_xfer_byte((uint8_t)(addr << 5));
    val = chb_xfer_byte(0);
    CHB_SPI_DISABLE();
    return val;
}

static void mrf_long_write(uint16_t addr, uint8_t val)
{
    CHB_SPI_ENABLE();
    chb_xfer_byte((uint8_t)(0x80 | (addr >> 3)));
    chb_xfer_byte((uint8_t)((addr << 5) | 0x10));
    chb_xfer_byte(val);
    CHB_SPI_DISABLE();
}

#define mrf_read    chibiRegRead
#define mrf_write   chibiRegWrite

static void mrf_rf_reset(void)
{
    mrf_write(MRF_RFCTL, 0x04);
    mrf_write(MRF_RFCTL, 0x00);
    __delay_us(192);
}

/**************************************************************************/
/*!
    Check the radio's INT pin. Reading INTSTAT clears the radio's flags and
    releases the pin.
*/
/**************************************************************************/
static void mrf_poll(void)
{
    uint8_t intstat;

    if (!CHB_IRQ_ASSERTED())
    {
        return;
    }

    intstat = mrf_read(MRF_INTSTAT);
    if (intstat & MRF_INT_TXN)
    {
        tx_stat = mrf_read(MRF_TXSTAT);
        tx_done = 1;
    }
    if (intstat & MRF_INT_RX)
    {
        rx_pending = 1;
    }
}

/**************************************************************************/
/*  Addresses                                                              */
/**************************************************************************/
uint16_t chibiGetShortAddr(void)
{
    uint8_t a[2];

    chb_eeprom_read(CHB_EEPROM_SHORT_ADDR, a, 2);
    return (uint16_t)(a[0] | ((uint16_t)a[1] << 8));
}

void chibiSetShortAddr(uint16_t addr)
{
    uint8_t a[2];

    a[0] = (uint8_t)addr;
    a[1] = (uint8_t)(addr >> 8);
    chb_eeprom_write(CHB_EEPROM_SHORT_ADDR, a, 2);
    mrf_write(MRF_SADRL, a[0]);
    mrf_write(MRF_SADRH, a[1]);
    src_addr = addr;
}

void chibiGetIEEEAddr(uint8_t *ieee_addr)
{
    chb_eeprom_read(CHB_EEPROM_IEEE_ADDR, ieee_addr, 8);
}

static void mrf_load_ieee_addr(const uint8_t *ieee_addr)
{
    uint8_t i;

    for (i = 0; i < 8; i++)
    {
        mrf_write((uint8_t)(MRF_EADR0 + i), ieee_addr[i]);
    }
}

void chibiSetIEEEAddr(const uint8_t *ieee_addr)
{
    chb_eeprom_write(CHB_EEPROM_IEEE_ADDR, ieee_addr, 8);
    mrf_load_ieee_addr(ieee_addr);
}

/**************************************************************************/
/*  Channel, data rate, sleep, random                                      */
/**************************************************************************/
uint8_t chibiSetChannel(uint8_t channel)
{
    if ((channel < 11) || (channel > 26))
    {
        return CHB_INVALID_ARGUMENT;
    }
    mrf_long_write(MRF_RFCON0, (uint8_t)(((channel - 11) << 4) | 0x03));
    mrf_rf_reset();
    return CHB_SUCCESS;
}

uint8_t chibiGetChannel(void)
{
    return (uint8_t)((mrf_long_read(MRF_RFCON0) >> 4) + 11);
}

uint8_t chibiSetDataRate(uint8_t rate)
{
    if (rate == CHB_RATE_250KBPS)
    {
        mrf_write(MRF_BBREG0, 0x00);
        mrf_write(MRF_BBREG3, 0xD8);
        mrf_write(MRF_BBREG4, 0x9C);
    }
    else if (rate == CHB_RATE_625KBPS)
    {
        mrf_write(MRF_BBREG0, 0x01);
        mrf_write(MRF_BBREG3, 0x38);
        mrf_write(MRF_BBREG4, 0x5C);
    }
    else
    {
        return CHB_INVALID_ARGUMENT;
    }
    mrf_write(MRF_SOFTRST, 0x02);       // reset the baseband
    mrf_rf_reset();
    return CHB_SUCCESS;
}

void chibiSleepRadio(uint8_t enb)
{
    if (enb)
    {
        mrf_write(MRF_SOFTRST, 0x04);   // reset power management
        mrf_write(MRF_WAKECON, 0x80);   // wake by register
        mrf_write(MRF_SLPACK, 0x80);    // sleep now
    }
    else
    {
        mrf_write(MRF_WAKECON, 0xC0);   // REGWAKE = 1
        mrf_write(MRF_WAKECON, 0x80);   // REGWAKE = 0
        __delay_ms(2);                  // oscillator start-up
        mrf_rf_reset();
    }
}

// The MRF24J40 has no RNG: use the noise in the LSB of RSSI readings.
uint8_t chibiGetRand(void)
{
    uint8_t i, timeout, rnd = 0;

    for (i = 0; i < 8; i++)
    {
        mrf_write(MRF_BBREG6, 0xC0);    // start RSSI measurement
        for (timeout = 200; timeout && !(mrf_read(MRF_BBREG6) & 0x01); timeout--)
        {
            __delay_us(5);
        }
        rnd = (uint8_t)((rnd << 1) | (mrf_long_read(MRF_RSSI) & 0x01));
    }
    mrf_write(MRF_BBREG6, 0x40);        // back to RSSI-append mode
    return rnd;
}

/**************************************************************************/
/*  Transmit                                                               */
/**************************************************************************/
static uint8_t mrf_tx_frame(uint16_t dest, const uint8_t *data, uint8_t len)
{
    uint16_t addr = MRF_TX_FIFO;
    uint16_t timeout;
    uint8_t i, ack = (dest != BROADCAST_ADDR) ? CHB_ACK_REQ : 0;

    // TX FIFO: [header len][frame len, no FCS][MAC header][payload]
    mrf_long_write(addr++, CHB_HDR_SZ);
    mrf_long_write(addr++, (uint8_t)(CHB_HDR_SZ + len));
    mrf_long_write(addr++, (uint8_t)(CHB_FCF_BYTE_0 | ack));
    mrf_long_write(addr++, CHB_FCF_BYTE_1);
    mrf_long_write(addr++, seq++);
    mrf_long_write(addr++, (uint8_t)CHB_PAN_ID);
    mrf_long_write(addr++, (uint8_t)(CHB_PAN_ID >> 8));
    mrf_long_write(addr++, (uint8_t)dest);
    mrf_long_write(addr++, (uint8_t)(dest >> 8));
    mrf_long_write(addr++, (uint8_t)src_addr);
    mrf_long_write(addr++, (uint8_t)(src_addr >> 8));
    for (i = 0; i < len; i++)
    {
        mrf_long_write(addr++, data[i]);
    }

    // start; with an ACK request the radio retries 3 times by itself
    tx_done = 0;
    mrf_write(MRF_TXNCON, (uint8_t)(MRF_TXNCON_TRIG | (ack ? MRF_TXNCON_ACKREQ : 0)));

    for (timeout = CHB_TX_TIMEOUT_100US; !tx_done; timeout--)
    {
        if (!timeout)
        {
            return CHB_TIMEOUT;
        }
        __delay_us(100);
        mrf_poll();
    }

    if (!(tx_stat & MRF_TXSTAT_FAIL))
    {
        return CHB_SUCCESS;
    }
    return (tx_stat & MRF_TXSTAT_CCAFAIL) ? CHB_CHANNEL_ACCESS_FAILURE : CHB_NO_ACK;
}

uint8_t chibiTx(uint16_t addr, const uint8_t *data, uint8_t len)
{
    uint8_t frm_len, status;

    do
    {
        frm_len = (len > CHB_MAX_PAYLOAD) ? CHB_MAX_PAYLOAD : len;
        status = mrf_tx_frame(addr, data, frm_len);
        if (status != CHB_SUCCESS)
        {
            return status;
        }
        data += frm_len;
        len -= frm_len;
    } while (len);

    return CHB_SUCCESS;
}

/**************************************************************************/
/*  Receive                                                                */
/**************************************************************************/
uint8_t chibiDataRcvd(void)
{
    mrf_poll();
    return rx_pending;
}

/**************************************************************************/
/*!
    Copy the payload of the received frame into data (at least
    CHB_MAX_PAYLOAD bytes) and return its length. Returns 0 if there is no
    frame, the frame is malformed, or it is a duplicate of the last one
    (a retry whose ACK was lost).

    RX FIFO: [len][FCF(2) seq PAN(2) dest(2) src(2) payload FCS(2)][LQI][RSSI]
*/
/**************************************************************************/
uint8_t chibiGetData(uint8_t *data)
{
    uint8_t len, plen, rx_seq, i;
    uint8_t result = 0;

    mrf_poll();
    if (!rx_pending)
    {
        return 0;
    }
    rx_pending = 0;

    // stop the radio writing to the RX FIFO while we read it
    mrf_write(MRF_BBREG1, MRF_BBREG1_RXDECINV);

    len = mrf_long_read(MRF_RX_FIFO);
    if ((len >= CHB_HDR_SZ + CHB_FCS_LEN) && (len <= 127))
    {
        rx_seq      = mrf_long_read(MRF_RX_FIFO + 3);
        rx_src_addr = mrf_long_read(MRF_RX_FIFO + 8) |
                      ((uint16_t)mrf_long_read(MRF_RX_FIFO + 9) << 8);
        rx_rssi     = mrf_long_read(MRF_RX_FIFO + 2 + len);

        if ((rx_seq != prev_seq) || (rx_src_addr != prev_src_addr))
        {
            prev_seq = rx_seq;
            prev_src_addr = rx_src_addr;

            plen = len - CHB_HDR_SZ - CHB_FCS_LEN;
            if (plen > CHB_MAX_PAYLOAD)
            {
                plen = CHB_MAX_PAYLOAD;     // truncate oversized payloads
            }
            for (i = 0; i < plen; i++)
            {
                data[i] = mrf_long_read(MRF_RX_FIFO + 1 + CHB_HDR_SZ + i);
            }
            result = plen;
        }
    }

    mrf_write(MRF_RXFLUSH, 0x01);
    mrf_write(MRF_BBREG1, 0x00);
    return result;
}

uint8_t chibiGetRSSI(void)
{
    return rx_rssi;
}

uint16_t chibiGetSrcAddr(void)
{
    return rx_src_addr;
}

/**************************************************************************/
/*  Init (MRF24J40 datasheet, section 3.2)                                 */
/**************************************************************************/
uint8_t chibiInit(void)
{
    uint8_t i, ieee[8];

    chb_hal_init();

    seq = 0;
    prev_seq = 0xFF;
    prev_src_addr = 0xFFFE;
    tx_done = 0;
    rx_pending = 0;

    // hardware reset
    CHB_RST_LOW();
    __delay_ms(2);
    CHB_RST_HIGH();
    __delay_ms(2);

    // software reset of power management, baseband and MAC
    mrf_write(MRF_SOFTRST, 0x07);
    for (i = 0; (i < 100) && (mrf_read(MRF_SOFTRST) & 0x07); i++)
    {
        __delay_us(10);
    }

    mrf_write(MRF_PACON2, 0x98);
    mrf_write(MRF_TXSTBL, 0x95);
    mrf_long_write(MRF_RFCON1, 0x01);
    mrf_long_write(MRF_RFCON2, 0x80);
    mrf_long_write(MRF_RFCON6, 0x90);
    mrf_long_write(MRF_RFCON7, 0x80);
    mrf_long_write(MRF_RFCON8, 0x10);
    mrf_long_write(MRF_SLPCON1, 0x21);
    mrf_write(MRF_BBREG2, 0x80);        // CCA: energy above threshold
    mrf_write(MRF_CCAEDTH, 0x60);
    mrf_write(MRF_BBREG6, 0x40);        // append RSSI to received frames
    mrf_long_write(MRF_SLPCON0, 0x03);  // INT active high, sleep clock off
    mrf_write(MRF_RXMCR, 0x00);         // normal mode, auto-ACK on
    mrf_long_write(MRF_RFCON3, CHB_MRF_TX_PWR);

    chibiSetChannel(CHB_DEFAULT_CHANNEL);

    mrf_write(MRF_PANIDL, (uint8_t)CHB_PAN_ID);
    mrf_write(MRF_PANIDH, (uint8_t)(CHB_PAN_ID >> 8));

    src_addr = chibiGetShortAddr();
    mrf_write(MRF_SADRL, (uint8_t)src_addr);
    mrf_write(MRF_SADRH, (uint8_t)(src_addr >> 8));

    chibiGetIEEEAddr(ieee);
    mrf_load_ieee_addr(ieee);

    // TX-done and RX interrupts on the INT pin (enable bits are active low)
    mrf_write(MRF_INTCON, (uint8_t)~(MRF_INT_TXN | MRF_INT_RX));
    mrf_read(MRF_INTSTAT);              // clear anything pending

    // the radio is there if the PAN ID reads back
    return (mrf_read(MRF_PANIDL) == (uint8_t)CHB_PAN_ID) &&
           (mrf_read(MRF_PANIDH) == (uint8_t)(CHB_PAN_ID >> 8));
}
