/* Chibi for Arduino, Example 11: request/response server

The server asks each client for its data every 2 seconds and prints
the answer. Run chibi_ex12_poll_client on the client nodes.

Application messages (inside the chibi payload):
  DATA_REQ  server -> client : [0x01][req_id]
  DATA_RSP  client -> server : [0x02][req_id][count][value0 lo][value0 hi]...

req_id goes up by one for every request, so the server can tell a
fresh answer from a late answer to an older request.
*/

#include <chibi.h>

#define SERVER_ADDR     0x0001
#define MSG_DATA_REQ    0x01
#define MSG_DATA_RSP    0x02

#define POLL_PERIOD_MS  2000    // time between polling rounds
#define RSP_TIMEOUT_MS  250     // how long to wait for an answer

// short addresses of the clients to poll
const uint16_t clients[] = { 0x0002 };
const uint8_t num_clients = sizeof(clients) / sizeof(clients[0]);

uint8_t req_id = 0;
byte buf[CHB_RX_BUF_SZ];  // must hold a full frame, see chibi.h

void setup()
{
  Serial.begin(57600);
  chibiInit();
  chibiSetShortAddr(SERVER_ADDR);
  Serial.println("poll server ready");
}

// Wait for a DATA_RSP from 'client' that matches 'id'.
// Returns the payload length, or 0 on timeout.
uint8_t waitForResponse(uint16_t client, uint8_t id)
{
  unsigned long start = millis();

  while ((millis() - start) < RSP_TIMEOUT_MS)
  {
    if (chibiDataRcvd())
    {
      uint8_t len = chibiGetData(buf);

      // ignore anything that isn't the answer we're waiting for
      if ((len >= 3) &&
          (chibiGetSrcAddr() == client) &&
          (buf[0] == MSG_DATA_RSP) &&
          (buf[1] == id))
      {
        return len;
      }
    }
  }
  return 0;
}

void pollClient(uint16_t client)
{
  byte req[2];
  uint8_t status, len, count, i;

  req_id++;
  req[0] = MSG_DATA_REQ;
  req[1] = req_id;

  Serial.print("client 0x");
  Serial.print(client, HEX);
  Serial.print(": ");

  // unicast: the radio waits for the ACK and retries by itself
  status = chibiTx(client, req, sizeof(req));
  if (status != 0)
  {
    // 5 = no ACK (client off or out of range), 3 = channel busy
    Serial.print("request failed, status ");
    Serial.println(status);
    return;
  }

  len = waitForResponse(client, req_id);
  if (len == 0)
  {
    Serial.println("no response");
    return;
  }

  // values are 16-bit little-endian; never read past the frame
  count = buf[2];
  if (count > (len - 3) / 2)
  {
    count = (len - 3) / 2;
  }

  for (i = 0; i < count; i++)
  {
    uint16_t value = buf[3 + 2 * i] | ((uint16_t)buf[4 + 2 * i] << 8);
    Serial.print(value);
    Serial.print(" ");
  }
  Serial.print("(RSSI ");
  Serial.print(chibiGetRSSI());
  Serial.println(")");
}

void loop()
{
  for (uint8_t i = 0; i < num_clients; i++)
  {
    pollClient(clients[i]);
  }
  delay(POLL_PERIOD_MS);
}
