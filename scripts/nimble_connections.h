/* Included in every file of the build by platformio.ini, see "Number of connections" in
 * README.md. On the ESP32-S3 and other newer chips, sdkconfig.h of the Arduino core sets the
 * number of connections. A plain -D option has no effect there. */
#include "sdkconfig.h"

#undef CONFIG_BT_NIMBLE_MAX_CONNECTIONS
#define CONFIG_BT_NIMBLE_MAX_CONNECTIONS 4
