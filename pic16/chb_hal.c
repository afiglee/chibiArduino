/*******************************************************************
    chibi for PIC16F877: hardware layer (SPI, pins, EEPROM, delays).
*******************************************************************/
#include "chb_hal.h"

/**************************************************************************/
/*!
    Set up the pins and the MSSP as SPI master, mode 0 (CKP = 0, CKE = 1),
    clock Fosc/4 (5 MHz at 20 MHz; the MRF24J40 allows up to 10 MHz).
*/
/**************************************************************************/
void chb_hal_init(void)
{
    CHB_SPI_DISABLE();          // CS idle high before it becomes an output
    CHB_CS_TRIS = 0;

    CHB_RST_HIGH();
    CHB_RST_TRIS = 0;

    CHB_INT_TRIS = 1;

    TRISCbits.TRISC3 = 0;       // SCK out
    TRISCbits.TRISC5 = 0;       // SDO out
    TRISCbits.TRISC4 = 1;       // SDI in

    SSPCON = 0x00;              // MSSP off while configuring
    SSPSTAT = 0x40;             // SMP = 0, CKE = 1
    SSPCON = 0x20;              // SSPEN = 1, CKP = 0, SPI master Fosc/4
}

uint8_t chb_xfer_byte(uint8_t data)
{
    SSPBUF = data;
    while (!SSPSTATbits.BF)
    {
        ;
    }
    return SSPBUF;
}

void chb_eeprom_read(uint8_t addr, uint8_t *buf, uint8_t len)
{
    while (len--)
    {
        *buf++ = eeprom_read(addr++);
    }
}

void chb_eeprom_write(uint8_t addr, const uint8_t *buf, uint8_t len)
{
    while (len--)
    {
        // skip unchanged bytes to save EEPROM wear and write time
        if (eeprom_read(addr) != *buf)
        {
            eeprom_write(addr, *buf);
        }
        addr++;
        buf++;
    }
}

void chb_delay_ms(uint16_t ms)
{
    while (ms--)
    {
        __delay_ms(1);
    }
}
