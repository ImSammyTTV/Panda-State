/* simnet.h: a network for the emulated classic ESP32, only in a build made with -DSIM_NET, never in a release.
   The emulator has no Wi-Fi, but its ESP32 has the OpenCores Ethernet MAC where the real chip has its own. This drives it by
   looking at it every two milliseconds, without interrupts, and hangs it on the network stack as an Ethernet port, so the page,
   the API and every task can be tried as they run on this chip. The Wi-Fi driver is kept from starting (it would wait for a
   radio that is not there): link with --wrap for each __wrap_ name below. */
#pragma once
#include <esp_netif.h>
#include <esp_eth_netif_glue.h>
#include <esp_wifi.h>

#define SIMNET_REG(at) (*(volatile uint32_t *)(0x3FF69000u + (at)))
struct SimNetSlot { volatile uint16_t flags, length; uint8_t *volatile data; };
static const int SIMNET_SLOTS = 8, SIMNET_SIZE = 1600;
static esp_netif_t *simNetif = nullptr;
static SimNetSlot *simNetSlots() { return (SimNetSlot *)(0x3FF69000u + 0x400); }   // the first half are for sending, the second for what comes in
static SemaphoreHandle_t simNetLock;

/* A slot is two 32-bit words, and is written a word at a time: the flags and the length share the first. */
static void simNetPut(int slot, uint16_t flags, uint16_t length) { *(volatile uint32_t *)&simNetSlots()[slot] = flags | (uint32_t)length << 16; }
static esp_err_t simNetSend(void *, void *data, size_t length) {
  if (length > SIMNET_SIZE) return ESP_FAIL;
  static int at = 0;
  xSemaphoreTake(simNetLock, portMAX_DELAY);
  const uint16_t wrap = at == SIMNET_SLOTS - 1 ? 1 << 13 : 0;
  for (int i = 0; i < 100 && (*(volatile uint32_t *)&simNetSlots()[at] & 1 << 15); i++) delay(1);
  memcpy(simNetSlots()[at].data, data, length);
  simNetPut(at, 1 << 15 | 1 << 12 | 1 << 11 | wrap, length);   // ready, padded, with its check sum
  at = (at + 1) % SIMNET_SLOTS;
  xSemaphoreGive(simNetLock);
  return ESP_OK;
}
static void simNetFree(void *, void *data) { free(data); }
static void simNetTask(void *) {
  for (int at = 0;;) {
    const uint32_t word = *(volatile uint32_t *)&simNetSlots()[SIMNET_SLOTS + at];
    if (word & 1 << 15) { delay(2); continue; }   // still empty
    const size_t length = word >> 16;
    uint8_t *copy = length >= 14 && length <= SIMNET_SIZE ? (uint8_t *)malloc(length) : nullptr;
    if (copy) memcpy(copy, simNetSlots()[SIMNET_SLOTS + at].data, length);
    simNetPut(SIMNET_SLOTS + at, 1 << 15 | (at == SIMNET_SLOTS - 1 ? 1 << 13 : 0), 0);
    if (copy) esp_netif_receive(simNetif, copy, length, nullptr);
    at = (at + 1) % SIMNET_SLOTS;
  }
}
static void simNetBegin() {
  esp_netif_init();
  esp_event_loop_create_default();
  simNetLock = xSemaphoreCreateMutex();
  SIMNET_REG(0x00) = 1 << 11; delay(1); SIMNET_REG(0x00) = 0;
  for (int i = 0; i < 2 * SIMNET_SLOTS; i++) {
    *(volatile uint32_t *)((uint32_t)&simNetSlots()[i] + 4) = (uint32_t)heap_caps_malloc(SIMNET_SIZE, MALLOC_CAP_DMA);
    simNetPut(i, (i % SIMNET_SLOTS == SIMNET_SLOTS - 1 ? 1 << 13 : 0) | (i >= SIMNET_SLOTS ? 1 << 15 : 0), 0);
  }
  uint8_t mac[6] = {0x02, 0x50, 0x53, 0x33, 0x32, 0x01};
  SIMNET_REG(0x20) = SIMNET_SLOTS;                                              // how many of the slots are for sending
  SIMNET_REG(0x18) = 64u << 16 | 1536;
  SIMNET_REG(0x40) = (uint32_t)mac[2] << 24 | (uint32_t)mac[3] << 16 | (uint32_t)mac[4] << 8 | mac[5];
  SIMNET_REG(0x44) = (uint32_t)mac[0] << 8 | mac[1];
  esp_netif_config_t config = ESP_NETIF_DEFAULT_ETH();
  simNetif = esp_netif_new(&config);
  static esp_netif_driver_ifconfig_t driver = {};
  driver.handle = &driver;
  driver.transmit = simNetSend;
  driver.driver_free_rx_buffer = simNetFree;
  esp_netif_set_driver_config(simNetif, &driver);
  esp_netif_set_mac(simNetif, mac);
  esp_netif_action_start(simNetif, nullptr, 0, nullptr);
  esp_netif_action_connected(simNetif, nullptr, 0, nullptr);                    // asks the emulator's own router for an address
  SIMNET_REG(0x00) = 1 << 15 | 1 << 13 | 1 << 5 | 1 << 1 | 1;                   // pad, check sums, everything, send, receive
  xTaskCreate(simNetTask, "simnet", 4096, nullptr, 5, nullptr);
}
/* A crash three calls deep, for the crash record. */
static __attribute__((noinline)) void simCrashInner(volatile int *at) { *at = 7; }
static __attribute__((noinline)) void simCrashOuter(volatile int *at) { simCrashInner(at + 1); delay(1); }
static void simCrash() { simCrashOuter((volatile int *)0); delay(1); }
/* How long the two sums that make up most of a secure connection take here. On the real chip a P-256 one is some tens of
   milliseconds; the emulator's are far slower, and a server that will not wait that long hangs up. */
#include <mbedtls/ecp.h>
static int simRandom(void *, unsigned char *out, size_t n) { esp_fill_random(out, n); return 0; }
static String simTls() {
  String out;
  for (mbedtls_ecp_group_id id : {MBEDTLS_ECP_DP_SECP256R1, MBEDTLS_ECP_DP_SECP384R1}) {
    mbedtls_ecp_group g; mbedtls_mpi d; mbedtls_ecp_point q, r;
    mbedtls_ecp_group_init(&g); mbedtls_mpi_init(&d); mbedtls_ecp_point_init(&q); mbedtls_ecp_point_init(&r);
    mbedtls_ecp_group_load(&g, id);
    const uint32_t from = millis();
    mbedtls_ecp_gen_keypair(&g, &d, &q, simRandom, nullptr);
    const uint32_t mid = millis();
    const int bad = mbedtls_ecp_mul(&g, &r, &d, &q, simRandom, nullptr);
    out += String(id == MBEDTLS_ECP_DP_SECP256R1 ? "P-256" : "P-384") + ": key " + (mid - from) + " ms, product " + (millis() - mid) + " ms, result " + bad + "\n";
    mbedtls_ecp_point_free(&r); mbedtls_ecp_point_free(&q); mbedtls_mpi_free(&d); mbedtls_ecp_group_free(&g);
  }
  return out;
}
/* The radio: there is none. What asks for it is told so. */
extern "C" {
esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t *) { return ESP_ERR_NOT_SUPPORTED; }
esp_err_t __wrap_esp_wifi_start() { return ESP_ERR_NOT_SUPPORTED; }
/* To the rest of the firmware the port is the Wi-Fi: WiFi.status() and WiFi.localIP(). */
static esp_netif_ip_info_t simNetIp() { esp_netif_ip_info_t ip = {}; if (simNetif) esp_netif_get_ip_info(simNetif, &ip); return ip; }
wl_status_t __wrap__ZN12WiFiSTAClass6statusEv() { return simNetIp().ip.addr ? WL_CONNECTED : WL_DISCONNECTED; }
IPAddress __wrap__ZN12WiFiSTAClass7localIPEv(void *) { return IPAddress(simNetIp().ip.addr); }
}
