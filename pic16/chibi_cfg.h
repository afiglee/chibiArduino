/*******************************************************************
    chibi for PIC16F877 + MRF24J40MA: user configuration.

    Edit this file to match your board.
*******************************************************************/
#ifndef CHIBI_CFG_H
#define CHIBI_CFG_H

/**************************************************************************/
/*!
    CPU clock in Hz (crystal frequency). Used by __delay_us()/__delay_ms().
    Anything from 4 MHz (XT oscillator mode) to 20 MHz (HS mode) works.
    Can also be set from the build: make XTAL=4000000
*/
/**************************************************************************/
#ifndef _XTAL_FREQ
    #define _XTAL_FREQ  20000000UL
#endif

/**************************************************************************/
/*!
    Supply voltage.

        0   5 V: PIC16F877, crystal up to 20 MHz              (Default)
        1   3.3 V: PIC16LF877, crystal up to 4 MHz. The radio connects
            directly, with no level shifters. Brown-out reset must be off,
            because its trip point (about 4.0 V) is above 3.3 V.

    Set from the build with: make VDD=3V3 XTAL=4000000
*/
/**************************************************************************/
#ifndef CHB_VDD_3V3
    #define CHB_VDD_3V3     0
#endif

#if (CHB_VDD_3V3) && (_XTAL_FREQ > 4000000UL)
    #error "3.3 V operation (PIC16LF877) is limited to a 4 MHz crystal: build with XTAL=4000000"
#endif

/**************************************************************************/
/*!
    Pins connecting the PIC16F877 to the MRF24J40MA.

    Fixed by the MSSP (SPI) hardware:
        RC3/SCK  -> MRF SCK
        RC5/SDO  -> MRF SDI
        RC4/SDI  <- MRF SDO

    Free to choose (any digital pin):
        CS     -> MRF CS     (default RC2)
        RESET  -> MRF RESET  (default RC1)
        INT    <- MRF INT    (default RB0/INT, so it can also wake the PIC
                              from SLEEP if you set INTE)
        MRF WAKE pin: tie to GND.
*/
/**************************************************************************/
#define CHB_CS_PIN       PORTCbits.RC2
#define CHB_CS_TRIS      TRISCbits.TRISC2
#define CHB_RST_PIN      PORTCbits.RC1
#define CHB_RST_TRIS     TRISCbits.TRISC1
#define CHB_INT_PIN      PORTBbits.RB0
#define CHB_INT_TRIS     TRISBbits.TRISB0

/**************************************************************************/
/*!
    Radio settings
*/
/**************************************************************************/
#define CHB_PAN_ID              0x1234  // network ID, must match on all nodes
#define CHB_DEFAULT_CHANNEL     11      // 11 - 26 (2.4 GHz)
#define CHB_MRF_TX_PWR          0x00    // RFCON3: 0x00 = 0 dBm (max)

/**************************************************************************/
/*!
    Largest payload in one frame. Longer chibiTx() data is split into
    several frames. The buffer passed to chibiGetData() must be at least
    this big.

    Keep it <= 80 on the PIC16F877: a single array can't cross a RAM bank,
    and the largest free bank holds 80-96 bytes.

        Integer, bytes; Range 1 - 116; Default 64
*/
/**************************************************************************/
#define CHB_MAX_PAYLOAD         64

/**************************************************************************/
/*!
    Where the addresses are stored in the PIC's data EEPROM (256 bytes).
*/
/**************************************************************************/
#define CHB_EEPROM_IEEE_ADDR    0x00    // 8 bytes
#define CHB_EEPROM_SHORT_ADDR   0x09    // 2 bytes

#endif
