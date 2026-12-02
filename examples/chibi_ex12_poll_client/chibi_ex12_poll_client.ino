/* Chibi for Arduino, Example 12: request/response client

Waits for a DATA_REQ from the server (chibi_ex11_poll_server) and
answers with its two analog readings (A0 and A1).

Give every client its own CLIENT_ADDR and list it in the server's
clients[] table.

Application messages (inside the chibi payload):
  DATA_REQ  server -> client : [0x01][req_id]
  DATA_RSP  client -> server : [0x02][req_id][count][value0 lo][value0 hi]...

Note: on Freakduino boards A2 and A3 are used by the radio (RESET
and CS), so only A0 and A1 are read here.
*/

#include <chibi.h>

#define CLIENT_ADDR     0x0002
#define MSG_DATA_REQ    0x01
#define MSG_DATA_RSP    0x02

const uint8_t sensor_pins[] = { A0, A1 };
const uint8_t num_values = sizeof(sensor_pins) / sizeof(sensor_pins[0]);

byte buf[CHB_RX_BUF_SZ];  // must hold a full frame, see chibi.h

void setup()
{
  Serial.begin(57600);
  chibiInit();
  chibiSetShortAddr(CLIENT_ADDR);
  Serial.println("poll client ready");
}

void sendResponse(uint16_t server, uint8_t id)
{
  byte rsp[3 + 2 * num_values];
  uint8_t i;

  rsp[0] = MSG_DATA_RSP;
  rsp[1] = id;                  // echo the request id
  rsp[2] = num_values;

  for (i = 0; i < num_values; i++)
  {
    uint16_t value = analogRead(sensor_pins[i]);
    rsp[3 + 2 * i] = value & 0xFF;    // little-endian
    rsp[4 + 2 * i] = value >> 8;
  }

  chibiTx(server, rsp, sizeof(rsp));
}

void loop()
{
  if (chibiDataRcvd())
  {
    uint8_t len = chibiGetData(buf);

    if ((len >= 2) && (buf[0] == MSG_DATA_REQ))
    {
      // answer whoever asked
      sendResponse(chibiGetSrcAddr(), buf[1]);
    }
  }
}
