/*******************************************************************
    chibi PIC16F877 example: request/response client.

    Answers DATA_REQ from the Arduino server (chibi_ex11_poll_server)
    with two ADC readings, AN0 (RA0) and AN1 (RA1).

    Application messages (inside the chibi payload):
      DATA_REQ  server -> client : [0x01][req_id]
      DATA_RSP  client -> server : [0x02][req_id][count][value0 lo][value0 hi]...
*******************************************************************/
#include <xc.h>
#include <stdint.h>
#include "chibi.h"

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

#define CLIENT_ADDR     0x0002
#define MSG_DATA_REQ    0x01
#define MSG_DATA_RSP    0x02
#define NUM_VALUES      2

static uint8_t rx_buf[CHB_MAX_PAYLOAD];
static uint8_t rsp[3 + 2 * NUM_VALUES];

static uint16_t adc_read(uint8_t channel)
{
    ADCON0 = (uint8_t)(0x81 | (channel << 3));  // Fosc/32, channel, ADC on
    __delay_us(20);                             // acquisition time
    ADCON0bits.GO_nDONE = 1;
    while (ADCON0bits.GO_nDONE)
    {
        ;
    }
    return (uint16_t)((ADRESH << 8) | ADRESL);
}

static void send_response(uint16_t server, uint8_t id)
{
    uint8_t i;
    uint16_t value;

    rsp[0] = MSG_DATA_RSP;
    rsp[1] = id;                    // echo the request id
    rsp[2] = NUM_VALUES;
    for (i = 0; i < NUM_VALUES; i++)
    {
        value = adc_read(i);
        rsp[3 + 2 * i] = (uint8_t)value;            // little-endian
        rsp[4 + 2 * i] = (uint8_t)(value >> 8);
    }
    chibiTx(server, rsp, sizeof(rsp));
}

void main(void)
{
    uint8_t len;

    ADCON1 = 0x84;                  // right-justified; AN0, AN1, AN3 analog

    chibiInit();
    chibiSetShortAddr(CLIENT_ADDR);

    for (;;)
    {
        if (chibiDataRcvd())
        {
            len = chibiGetData(rx_buf);
            if ((len >= 2) && (rx_buf[0] == MSG_DATA_REQ))
            {
                send_response(chibiGetSrcAddr(), rx_buf[1]);
            }
        }
    }
}
