# wifi — ESP32-S3

Connects to a WiFi AP as a station, then performs an HTTP GET over
a plain socket and prints the response. The SSID and password are
placeholders in `sdkconfig.defaults`; the owner must provide the
real configuration before this instance can be verified on hardware.

## Configuration

| Setting | Default | Config |
| --- | --- | --- |
| SSID | `YOUR_SSID` | `CONFIG_WIFI_SSID` |
| Password | `YOUR_PASSWORD` | `CONFIG_WIFI_PASSWORD` |
| Max reconnect attempts | 5 | `CONFIG_WIFI_MAX_RETRY` |
| HTTP host | `example.com` | `CONFIG_WIFI_HTTP_HOST` |
| HTTP port | `80` | `CONFIG_WIFI_HTTP_PORT` |

Set the real SSID/password with `idf.py menuconfig` under
*WiFi HTTP GET Configuration*, or edit `sdkconfig.defaults`.
Behaviour with placeholder credentials is INCONCLUSIVE until an
operator flashes it with real credentials and observes the
connection and HTTP response.

## Build / flash

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py flash monitor   # flashing is performed by the operator
```

Target is `esp32s3`, set in `sdkconfig.defaults`. Do not flash or
reset from an automated session; flashing and reset are operator
actions.
