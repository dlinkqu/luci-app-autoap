#ifndef AUTOAP_H
#define AUTOAP_H

#include <stdio.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdlib.h>

#include <fcntl.h>
#include <string.h>
#include <ctype.h>

#define CONFIG_BSSID
#define _SUPPORT_WWAN_IP_TYPE_
#define MAX_TRY_RESTORE
#define _PRIORITY_RELAY_

/* BSSID is not necessary */
#ifdef CONFIG_BSSID
#undef CONFIG_BSSID
#endif


#define AAP_FILE_DIAG_PATH          "/tmp/autoap.diag"
#define AAP_FILE_DEBUG_PATH         "/tmp/autoap.log"
#define AAP_FILE_SCAN_RESULT        "/tmp/autoap.scan"
#define AAP_FILE_WIFI_SCAN          "/usr/bin/scanwifi.lua"

#define UCI_CONFIG_FILE_BASE        "/etc/config/"

#define UCI_CONFIG_FILE_NET         "network"
#define UCI_CONFIG_FILE_DHCP        "dhcp"
#define UCI_CONFIG_FILE_FRW         "firewall"
#define UCI_CONFIG_FILE_WIFI        "wireless"
#define UCI_CONFIG_FILE_AAP         "autoAP"
#define UCI_CONFIG_FILE_SMB         "samba"
#define UCI_CONFIG_FILE_QOS         "qos"
#define UCI_CONFIG_FILE_LUCI        "luci"
#define UCI_CONFIG_FILE_SYS         "system"
#define UCI_CONFIG_FILE_MWAN        "multiwan"

#define MAX_FILE_SIZE                   1024*1024    //log 1M
#define MAX_LINE_LEN                    256
#define MAX_IP_STR_LEN                  16
#define MAX_HOST_STR_LEN                64
#define MAX_NAME_STR_LEN                16
#define MAX_SSID_LEN                    32
#define MAX_ENCRYPT_LEN                 16
#define MAX_KEY_LEN                     64
#define MAX_WIFI_CFG                    64       //enough, usually only 1 or 2;
#define MAX_STATIONS_CNT                64

#define MIN_WPA_WPA2_KEY_LEN			8

#define SEC_STARTUP_WAIT         40
#define SEC_GOOD_NEXT_WAIT       150
#define SEC_AGAIN_WAIT           60
#define SEC_FAIL_WAIT            40

#define THRESHOLD_PING_TIMEOUT                      500
#define THRESHOLD_PING_PKG_LOSS_PERCENT             50
#define DEFAULT_PING_COUNT                          8
#define DEFAULT_PING_BLK_SZ                         56

#define AAP_SUCESS  0
#define AAP_FAILED  -1
#define AAP_PING_TIMEOUT_ERR    -2
#define AAP_PING_PKG_LOSS_ERR   -3
#define AAP_OUT_OF_MEMORY       -4
#define AAP_CONFIG_LOAD_ERR     -5
#define AAP_SCAN_NO_SIGNAL_IN_TABLE -6
#define AAP_STATION_DISABLE     -7

#ifdef _SUPPORT_WWAN_IP_TYPE_
#define NETWORK_MODE_IP_STATIC        0
#define NETWORK_MODE_IP_DHCP          1
#define NETWORK_MODE_UNKNOW         2
#endif

#define DEFAULT_HOST        "www.baidu.com"
#define DEFAULT_HOST2       "www.qq.com"
#define DEFAULT_LAN_IP       "192.168.12.1"
#define DEFAULT_DHCP_HOSTNAME   "OpenWrt"
#define DEFAULT_AP_SSID     "AutoAP"
#define DEFAULT_AP_ENCRYPT  "psk2+ccmp"
#define DEFAULT_AP_KEY      "helloworld"

static const char *ipproto[]={"static", "dhcp", "unknow", 0};

typedef enum
{
   LOG_LEVEL_ERR    = 1, /**< Message at error level. */
   LOG_LEVEL_NOTICE = 2,
   LOG_LEVEL_DEBUG  = 3,  /**< Message at debug level. */
   LOG_LEVEL_FILE   = 4   /* All debug will write in file */
} AAPLogLevel;

typedef enum
{
   AAP_UCI_SET    = 0,
   AAP_UCI_DEL    = 1,
   AAP_UCI_LIST_ADD  = 2,
   AAP_UCI_LIST_DEL  = 3,
   AAP_UCI_COMMIT   = 4,
} AAPaction;


typedef struct uci_t
{
    char *config;
    char *section;
    char *option;
    char *value;
}   uci_s;

#define LOG_ERR(args...)  DbgPrt(LOG_LEVEL_ERR, __FUNCTION__, __LINE__, args)
#define LOG_NOTICE(args...)  DbgPrt(LOG_LEVEL_NOTICE, __FUNCTION__, __LINE__, args)
#define LOG_DEBUG(args...) DbgPrt(LOG_LEVEL_DEBUG, __FUNCTION__, __LINE__, args)

/* Obsolete
static char *delCRLF(char *str, int len);
*/
static long get_file_size(const char *path);
static void aapDiagnose(const char *host, int times);

#endif /* AUTOAP_H */
