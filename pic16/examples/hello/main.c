/*******************************************************************
    chibi PIC16F877 example: send "hello" once a second and print
    whatever is received on the serial port (RC6/TX, 9600 baud).
    An LED on RD0 toggles on every received frame.

    Works with the chibiArduino hello-world examples on the same
    channel and PAN ID.
*******************************************************************/
#include <xc.h>
#include <stdint.h>
#include "chibi.h"

// XT oscillator mode for crystals up to 4 MHz, HS above that
#if (_XTAL_FREQ > 4000000UL)
#pragma config FOSC = HS
#else
#pragma config FOSC = XT
#endif
// Brown-out reset trips at about 4.0 V, so it must be off for a 3.3 V supply
#if (CHB_VDD_3V3)
#pragma config BOREN = OFF
#else
#pragma config BOREN = ON
#endif
#pragma config WDTE = OFF, PWRTE = ON, CP = OFF
#pragma config LVP = OFF, CPD = OFF, WRT = OFF, DEBUG = OFF

#define NODE_ADDR   3           // this node's short address

static uint8_t rx_buf[CHB_MAX_PAYLOAD];

static void uart_init(void)
{
    TRISCbits.TRISC6 = 0;
    TRISCbits.TRISC7 = 1;
    SPBRG = (uint8_t)(_XTAL_FREQ / (16UL * 9600) - 1);   // BRGH = 1
    TXSTA = 0x24;               // TXEN, BRGH
    RCSTA = 0x90;               // SPEN, CREN
}

static void uart_putc(char c)
{
    while (!PIR1bits.TXIF)
    {
        ;
    }
    TXREG = c;
}

static void uart_puts(const char *s)
{
    while (*s)
    {
        uart_putc(*s++);
    }
}

void main(void)
{
    static const uint8_t msg[] = "hello";
    uint16_t ms = 0;
    uint8_t i, len;

    ADCON1 = 0x06;              // PORTA/PORTE digital
    TRISDbits.TRISD0 = 0;       // LED
    PORTDbits.RD0 = 0;

    uart_init();

    if (!chibiInit())
    {
        uart_puts("radio init failed\r\n");
    }
    chibiSetShortAddr(NODE_ADDR);

    for (;;)
    {
        if (chibiDataRcvd())
        {
            len = chibiGetData(rx_buf);
            if (len)
            {
                PORTDbits.RD0 ^= 1;
                for (i = 0; i < len; i++)
                {
                    if (rx_buf[i])
                    {
                        uart_putc((char)rx_buf[i]);
                    }
                }
                uart_puts("\r\n");
            }
        }

        __delay_ms(1);
        if (++ms >= 1000)
        {
            ms = 0;
            chibiTx(BROADCAST_ADDR, msg, sizeof(msg));
        }
    }
}
