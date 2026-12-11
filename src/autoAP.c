/*
	Copyright 2014 by DLINK
*/

/**************************************************************************
* File Name  : AutoAP.c
*
* Description: This program will automatic change to next STATION
			   which we have config before. When we are using
			   "OpenWrt" ROUTER in repeat mode and the network
			   getting breakdown, program start to work.
*
* Created	 : 
* Updates	 : 07/14/2015.
***************************************************************************/


#include "autoAP.h"
#include <time.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>

#include <uci.h>

#define SETBIT(x,b)  ((x) |=  (1ULL << (b)))
#define CLRBIT(x,b)  ((x) &= ~(1ULL << (b)))
#define GETBIT(x,b)  (((x) >> (b)) & 1ULL)


/* PING diagnose parameter */
static char g_DiagnosisHost1[MAX_HOST_STR_LEN]={0};
static char g_DiagnosisHost2[MAX_HOST_STR_LEN]={0};

static unsigned int g_DiagnosisBlockSize = DEFAULT_PING_BLK_SZ;
static unsigned int g_PkgSendCount = DEFAULT_PING_COUNT;

/* Add diagnose using interface in some cases */
static char g_IfName[MAX_NAME_STR_LEN]={0};
static char g_IfSpecify=0;
/* Initialize flag */
static char g_Initialize =0;
/* radio0 or radio1 */
static char g_RepeaterDevice[MAX_NAME_STR_LEN]={0};
static char g_APDevice[MAX_NAME_STR_LEN]={0};
/* Extended index of AP & STATION */
static char g_APCfgIdx = -1;
static char g_RepeaterCfgIdx = -1;

#ifdef MAX_TRY_RESTORE
static unsigned char g_MaxFailCycle=0;
#endif

/* wwan IP Mode */
#ifdef _SUPPORT_WWAN_IP_TYPE_
static unsigned char g_PreviousIPProtocol=NETWORK_MODE_UNKNOW;
static unsigned char g_IPProtocol = NETWORK_MODE_IP_DHCP;
static char g_WwanIP[MAX_IP_STR_LEN]={0};
static char g_WwanNetMask[MAX_IP_STR_LEN]={0};
static char g_WwanGateway[MAX_IP_STR_LEN]={0};
static char g_WwanDNS[MAX_IP_STR_LEN]={0};
#endif

/* IP SUB NET */
static char g_LanIPAddr[MAX_IP_STR_LEN]={0};
static char g_DhcpHostName[MAX_HOST_STR_LEN]={0};
/* AP setting */
static char g_SSID[MAX_SSID_LEN]={0};
static char g_Encrypt[MAX_ENCRYPT_LEN]={0};
static char g_KEY[MAX_KEY_LEN]={0};


/* Default time */
static unsigned int g_StartUpWaitTime = SEC_STARTUP_WAIT;
static unsigned int g_GoodAfterNextCheck = SEC_GOOD_NEXT_WAIT;
#ifndef _PRIORITY_RELAY_
static unsigned int g_FailAgainNextCheck = SEC_AGAIN_WAIT;
#endif
static unsigned int g_FailAfterNextCheck = SEC_FAIL_WAIT;
static unsigned int g_TimeoutThreshold = THRESHOLD_PING_TIMEOUT;
static unsigned int g_PkgLossThreshold = THRESHOLD_PING_PKG_LOSS_PERCENT;

/* Debug flag */
static int g_LogLevel=1;
/* Cfg BIT */
//static unsigned long g_ulCfgBit=0x0;
/* station idx & station count */
static unsigned int g_RepeaterIndex;
static unsigned int g_RepeaterCount;

static unsigned int g_WIFISectionCount;
static unsigned int g_NextFlag;
#ifdef _PRIORITY_RELAY_
static long long	g_WIFIPresentBit=0;
unsigned int		g_WifiPriorityStep=0;
unsigned int		g_WIFIPrior[MAX_STATIONS_CNT];
unsigned int		g_WIFIPriInit[MAX_STATIONS_CNT];
#endif
//static struct uci_context *uci_ctx=NULL;

/* Safe string copy */
static void aapStrlcpy(char *dst, const char *src, size_t n)
{
	if (!dst || n == 0) return;
	if (!src) { dst[0] = '\0'; return; }
	strncpy(dst, src, n - 1);
	dst[n - 1] = '\0';
}

/***
|------|type|----|name|------|
config 'example' 'test'
		option	 'string'	   'some value'
		option	 'boolean'	   '1'
		list	 'collection'  'first item'
		list	 'collection'  'second item'
***/

static void DbgPrt(AAPLogLevel level, const char *func, unsigned int lineNum, const char *fmt, ... )
{
	FILE *fpLog;
	char *logLevelStr=NULL;
	char timeStr[32]={0};
	va_list list, copy;
	time_t t;

	time(&t);
	struct tm tm_buf;
	if (localtime_r(&t, &tm_buf) == NULL)
		strncpy(timeStr, "unknown", sizeof(timeStr) - 1);
	else
		strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &tm_buf);

	if(level>g_LogLevel) {
		return;
	}

	va_start(list, fmt);

	va_copy(copy,list);

	switch(level)
	{
		case LOG_LEVEL_ERR:
			logLevelStr = "ERROR";
			break;
		case LOG_LEVEL_DEBUG:
			logLevelStr = "DEBUG";
			break;
		case LOG_LEVEL_NOTICE:
			logLevelStr = "NOTICE";
			break;
		default:
			logLevelStr = "INVALID";
			break;
	}
	/* Colourful ERROR message */
	if(level == LOG_LEVEL_ERR) {
		/* Red colour */
		printf("\033[41;30m%s|%s %s:%u:", timeStr, logLevelStr, func, lineNum);
		vfprintf(stdout, fmt, list);
		printf("\033[0m");
	}
	else if(level == LOG_LEVEL_NOTICE) {
		/* Yellow colour */
		printf("\033[43;30m%s|%s %s:%u:", timeStr, logLevelStr, func, lineNum);
		vfprintf(stdout, fmt, list);
		printf("\033[0m");
	}
	else {
		printf("%s|%s %s:%u: ", timeStr, logLevelStr, func, lineNum);
		vfprintf(stdout, fmt, list);
	}
	printf("\n\n");

	/* Log in file */
	if (g_LogLevel == LOG_LEVEL_FILE) 
	{
		long fz = get_file_size(AAP_FILE_DEBUG_PATH);
		if(AAP_FAILED == fz || MAX_FILE_SIZE< fz)
			fpLog = fopen(AAP_FILE_DEBUG_PATH, "wb+");
		else
			fpLog = fopen(AAP_FILE_DEBUG_PATH, "ab+");

		if (fpLog != NULL) {
			fprintf(fpLog,"%s|%s %s:%u: ", timeStr, logLevelStr, func, lineNum);
			vfprintf(fpLog, fmt, copy);
			fprintf(fpLog,"\n");
			//fflush(fpLog);
			fclose(fpLog);
		}
	}
	
	va_end(list);
	va_end(copy);
	return;
}

static int aapChkCfgFile()
{
	struct uci_context *ctx;
	struct uci_package *p =NULL;

	ctx = uci_alloc_context();
	if(!ctx) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}

	if (UCI_OK!=uci_load(ctx, UCI_CONFIG_FILE_AAP, &p)){

		uci_free_context(ctx);
		return AAP_CONFIG_LOAD_ERR;
	}

	uci_unload(ctx, p);
	uci_free_context(ctx);
	return AAP_SUCESS;
}

static long get_file_size(const char *path)
{
	long filesize = -1;
	struct stat statbuff;

	if(!stat(path, &statbuff)){
		filesize = statbuff.st_size;
	}
	return filesize;
}

static inline bool uci_validate_type(const char *str)
{
	if (!*str)
		return false;

	for (; *str; str++) {
		unsigned char c = *str;

		if (isalnum(c) || c == '_')
			continue;

		if ((c < 33) || (c > 126))
			return false;
	}
	return true;
}

static struct uci_section *
uci_lookup_ext_section(struct uci_context *ctx, struct uci_package *p, const char *section)
{
	char *idxstr, *t, *name, *bsection;
	struct uci_element *e = NULL;
	struct uci_section *s;
	int idx, c;

	bsection = strdup(section);
	
	name = idxstr = bsection + 1;

	if (bsection[0] != '@')
		goto done;

	/* parse the section index part */
	idxstr = strchr(idxstr, '[');
	if (!idxstr)
		goto done;
	*idxstr = 0;
	idxstr++;

	t = strchr(idxstr, ']');
	if (!t)
		goto done;
	if (t[1] != 0)
		goto done;
	*t = 0;

	t = NULL;
	idx = strtol(idxstr, &t, 10);
	if (t && *t)
		goto done;

	if (!*name)
		name = NULL;
	else if (!uci_validate_type(name))
		goto done;

	/* if the given index is negative, it specifies the section number from
	 * the end of the list */
	if (idx < 0) {
		c = 0;
		uci_foreach_element(&p->sections, e) {
			s = uci_to_section(e);
			if (name && (strcmp(s->type, name) != 0))
				continue;

			c++;
		}
		idx += c;
	}

	c = 0;
	uci_foreach_element(&p->sections, e) {
		s = uci_to_section(e);
		if (name && (strcmp(s->type, name) != 0))
			continue;

		if (idx == c)
			goto done;
		c++;
	}
	e = NULL;
	goto done;

done:
	free(bsection);
	if (e) {
		return uci_to_section(e);
	}
	else
		return NULL;
}

static int
uci_api(struct uci_context *ctx, struct uci_ptr *pptr, AAPaction action)
{	 
	switch(action)
	{
		case AAP_UCI_SET:
			if (UCI_OK != uci_set(ctx,pptr)) {
				uci_perror(ctx, "uci_set");
				LOG_NOTICE("Package %s section %s set option %s value %s error", 
					pptr->package, pptr->section, pptr->option, pptr->value);
				return AAP_FAILED;
			}
			break;
		case AAP_UCI_DEL:
			if (UCI_OK != uci_delete(ctx,pptr)) {
				uci_perror(ctx, "uci_delete");
				
				LOG_NOTICE("Package %s section %s delete option %s value %s error", 
					pptr->package, pptr->section, pptr->option, pptr->value);
				return AAP_FAILED;
			}
			break;
		case AAP_UCI_LIST_ADD:
			if (UCI_OK != uci_add_list(ctx,pptr)) {
				uci_perror(ctx, "uci_add_list");
				LOG_NOTICE("Package %s section %s add option %s value %s error", 
					pptr->package, pptr->section, pptr->option, pptr->value);
				return AAP_FAILED;
			}
			break;
		case AAP_UCI_LIST_DEL:
			if (UCI_OK != uci_del_list(ctx,pptr)) {
				uci_perror(ctx, "uci_del_list");
				LOG_NOTICE("Package %s section %s delete option %s value %s error",
					pptr->package, pptr->section, pptr->option, pptr->value);
				return AAP_FAILED;
			}
			break;
		case AAP_UCI_COMMIT:
			if (UCI_OK != uci_commit(ctx, &(pptr->p), false)) {
				uci_perror(ctx, "uci_commit");
				LOG_NOTICE("%s commit error", pptr->package);
				return AAP_FAILED;
			}
			break;
		default:
			break;
	}
	return AAP_SUCESS;
}

/********************
  @ctx: uci_context;
  @package: package name;
  @section: section name;
  @option: option name;
  @extended: 0: option, 1: list
*********************/
static const char* uci_api_lookup_ptr(struct uci_context *ctx, const char* package, const char* section, const char* option, bool extended)
{
	char str[MAX_LINE_LEN];
	struct uci_ptr ptr;

	bzero(str, sizeof(str));

	if(option!= NULL)
		sprintf(str, "%s.%s.%s", package, section, option);
	else
		sprintf(str, "%s.%s", package, section); 

	if (UCI_OK==uci_lookup_ptr(ctx,&ptr,str,extended)) {
		
		if((ptr.flags&UCI_LOOKUP_COMPLETE)&&(ptr.o )&&
			( ptr.o->type == UCI_TYPE_STRING))
		{
			return ptr.o->v.string;
		}
		else if((option== NULL)&& (ptr.flags&UCI_LOOKUP_COMPLETE))
		{
			return section;
		}
		else
			return NULL;
	}

	return NULL;
}

static char* uci_api_lookup_list_value(struct uci_context *ctx, const char* package, const char* section, char* option, int extended)
{
	struct uci_package *p;
	struct uci_section *s;
	struct uci_option *o;

	p = uci_lookup_package(ctx, package);
	if(extended)
		s = uci_lookup_ext_section(ctx, p, section);
	else
		s = uci_lookup_section(ctx, p, section);

	o = uci_lookup_option(ctx, s, option);
	if ((NULL != o) && (UCI_TYPE_LIST == o->type)) {
		
		struct uci_element *e;	
		uci_foreach_element(&o->v.list, e)	
		{
			//LOG_DEBUG("%s", e->name);
			return e->name;
		}
	}
	return NULL;
}

#ifdef _PRIORITY_RELAY_
static void printPriority()
{
	int i,j;
	FILE *fpLog;
	struct uci_context *ctx;
	char section[MAX_LINE_LEN/8];

	const char *value;
	ctx=uci_alloc_context();
	if(!ctx) {
		LOG_ERR("Out of memory!");
		return;
	}

	fpLog = fopen(AAP_FILE_DEBUG_PATH, "ab+");
	if (fpLog == NULL) {
		uci_free_context(ctx);
		return;
	}

	for(i=0;i<g_RepeaterCount;i++)
	{
		if(i%16==0) {
			fprintf(fpLog,"\n=======");
			for(j=0;j<g_RepeaterCount;j++) {
				fprintf(fpLog,"===============");
			}
			fprintf(fpLog,"\nSSID:\t");
		}

		bzero(section, sizeof(section));
		sprintf(section, "@relay[%d]", i);

		value = uci_api_lookup_ptr(ctx, UCI_CONFIG_FILE_AAP, section, "ssid", true);
		if(value){					
			fprintf(fpLog, "%-10s\t", value);
		}
		else{
			value = uci_api_lookup_list_value(ctx, UCI_CONFIG_FILE_AAP, section, "ssid", true);
			if (value) {
			   fprintf(fpLog,"%-10s\t", value);
			}
			else {
				fprintf(fpLog,"<UNKNOW>\t");
			}
		}
	}

	for(i=0;i<g_RepeaterCount;i++)
	{
		if(i%16==0)
			fprintf(fpLog,"\nPri:\t");

		fprintf(fpLog,"%-10d\t", g_WIFIPrior[i]);
	}
	for(i=0;i<g_RepeaterCount;i++)
	{
		if(i%16==0)
		{
			fprintf(fpLog,"\nOnline:\t");
		}
		fprintf(fpLog,"%-10s\t", GETBIT(g_WIFIPresentBit, i)?"on":"off");
	}

	fprintf(fpLog,"\n=======");
	for(j=0;j<g_RepeaterCount;j++) {
		fprintf(fpLog,"===============");
	}
	fprintf(fpLog,"\n\n");

	fclose(fpLog);
	uci_free_context(ctx);
	return;
}

static void aapScanWifi()
{
	char cmd[MAX_LINE_LEN]={0};
	
	/* Scan... */
	bzero(cmd, sizeof(cmd));
	sprintf(cmd, "%s %s", AAP_FILE_WIFI_SCAN, g_RepeaterDevice);
	LOG_DEBUG("Scan cmd:%s", cmd);
#ifndef _RUN_IN_PC_
	system(cmd);
#endif
}

static int aapSetWifiPresentBit()
{
	FILE *fp;
	struct uci_context *ctx;
	char section[MAX_LINE_LEN/8];
	char ssid[MAX_SSID_LEN];

	const char *value;
	unsigned int uIdx;

	int ret;

	ret = -1;

	ctx=uci_alloc_context();
	if(!ctx) {
		LOG_ERR("Out of memory!");
		return ret;
	}

	/* Reset last result. */
	g_WIFIPresentBit=0;

	/* Analysis... */	 
	fp=fopen(AAP_FILE_SCAN_RESULT, "rb");
	if(fp) {
		while(!feof(fp))
		{
			bzero(ssid, sizeof(ssid));
			fgets((char *)ssid, sizeof(ssid), fp);
			
			for(uIdx=0;uIdx<g_RepeaterCount;uIdx++)
			{
				bzero(section, sizeof(section));
				sprintf(section, "@relay[%d]", uIdx);
				
				value = uci_api_lookup_ptr(ctx, UCI_CONFIG_FILE_AAP, section, "ssid", true);
				if(value){					
					if(!strncmp(ssid, value, strlen(value)))
						SETBIT(g_WIFIPresentBit, uIdx);
				}
				else{
					value = uci_api_lookup_list_value(ctx, UCI_CONFIG_FILE_AAP, section, "ssid", true);
					if (value) {
					   if(!strncmp(ssid, value, strlen(value)))
						  SETBIT(g_WIFIPresentBit, uIdx);
					}
				}
			}
		}
		
		fclose(fp);
		ret = 0;
	}
	LOG_DEBUG("g_WIFIPresentBit:%#x", g_WIFIPresentBit);

	/* Clean up */
	uci_free_context(ctx);
	return ret;
}

static int aapSetBestRepeater()
{
	int ret;
	unsigned int uIdx, minPrior;

	minPrior = (unsigned int)(0-1);
	ret = AAP_SCAN_NO_SIGNAL_IN_TABLE;

	for(uIdx=0;uIdx<sizeof(g_WIFIPresentBit)*8;uIdx++) {
		if(GETBIT(g_WIFIPresentBit,uIdx) && g_WIFIPrior[uIdx]<minPrior) {
			g_RepeaterIndex = uIdx;
			minPrior = g_WIFIPrior[uIdx];

			ret = 0;
		}
	}

	printPriority();
	LOG_ERR("g_RepeaterIndex:%d, prior:%d", g_RepeaterIndex, g_WIFIPrior[g_RepeaterIndex]);
	return ret;
}

static int aapRestoreBestRepeaterSignal()
{
	aapScanWifi();
	if(-1==aapSetWifiPresentBit()) {
		return -1;
	}

	return aapSetBestRepeater();
}
#endif

static void aapStopRepeater()
{
	struct uci_context *ctx_wifi;
	struct uci_ptr	ptr;

	char section[MAX_LINE_LEN/8];
	
	ctx_wifi=uci_alloc_context();
	if(!ctx_wifi) {
		LOG_ERR("Out of memory!");
		return;
	}

	/* disable */
	bzero(section, sizeof(section));
	sprintf(section, "@wifi-iface[%d]", g_RepeaterCfgIdx);

	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_WIFI;
	ptr.section = section;
	ptr.option = "disabled";
	ptr.value = "1";
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
	
	uci_api(ctx_wifi, &ptr, AAP_UCI_COMMIT);
	
	uci_free_context(ctx_wifi);

	return;
}

static int aapGetRepeaterDisabled()
{
	const char *value;
	char section[MAX_LINE_LEN/8];

	struct uci_context *ctx_wifi;
	
	ctx_wifi = uci_alloc_context();
	if(!ctx_wifi) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}

	bzero(section, sizeof(section));
	sprintf(section, "@wifi-iface[%d]", g_RepeaterCfgIdx);

	value = uci_api_lookup_ptr(ctx_wifi, UCI_CONFIG_FILE_WIFI, section, "disabled", true);
	if(value && atoi(value)) {

		uci_free_context(ctx_wifi);
		return AAP_STATION_DISABLE;
	}
	uci_free_context(ctx_wifi);
	return 0;
}

static int aapWifiIfaceInit()
{
	unsigned char ucIdx;
	char section[MAX_LINE_LEN/8];
	struct uci_context *ctx;
	const char *package, *mode, *device;

	package = UCI_CONFIG_FILE_WIFI;

	ctx = uci_alloc_context();
	if(!ctx) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}

	for(ucIdx=0;ucIdx<MAX_WIFI_CFG;ucIdx++) {

		bzero(section, sizeof(section));
		sprintf(section, "@wifi-iface[%d]", ucIdx);

		/* Find out how many 'wifi-iface' */
		if(!uci_api_lookup_ptr(ctx, package, section, NULL, true)) {
			LOG_DEBUG("AP config in 'wifi-iface[%d]'", g_APCfgIdx);
			LOG_DEBUG("Repeater config in 'wifi-iface[%d]'", g_RepeaterCfgIdx);
			
			g_WIFISectionCount=ucIdx;

			uci_free_context(ctx);
			return g_WIFISectionCount;
		}

		mode = uci_api_lookup_ptr(ctx, package, section, "mode", true);
		device = uci_api_lookup_ptr(ctx, package, section, "device", true);

		if((mode)&& (!strcmp(mode, "ap")) &&
		(device)&&(!strcmp(device, g_APDevice)))
		{
			g_APCfgIdx= ucIdx;
		}
		if((mode)&& (!strcmp(mode, "sta")) &&
		(device)&&(!strcmp(device, g_RepeaterDevice)))
		{
			g_RepeaterCfgIdx = ucIdx;
		}
	}

	/* clean up */
	uci_free_context(ctx);
	return AAP_FAILED;
}
/* Change relay station */
static int aapChangeRepeater( unsigned char force)
{
	struct uci_context *ctx=NULL;
	struct uci_ptr ptr;
	
	int iRet, iRet2;
	const char *package, *value;
	char section[MAX_LINE_LEN/8];

	package  = UCI_CONFIG_FILE_AAP;
	iRet = AAP_SUCESS;
	iRet2 = UCI_OK;
	
	ctx = uci_alloc_context();
	if(!ctx) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}

	LOG_DEBUG("Ready to change station[%d]", g_RepeaterIndex);
	bzero(section, sizeof(section));
	sprintf(section, "@relay[%d]", g_RepeaterIndex);

	value = uci_api_lookup_ptr(ctx, package, section, "enabled", true);
	if(value && !atoi(value) && (force == 0)){
		LOG_NOTICE("This STATION[%d] has been set to disable.\n", g_RepeaterIndex);
		iRet = AAP_FAILED;
		goto err;
	}

	value = uci_api_lookup_ptr(ctx, package, section, "ssid", true);
	if(value){
		bzero(g_SSID, sizeof(g_SSID));
		aap_strlcpy(g_SSID, value, sizeof(g_SSID));
	}
	else{
		value = uci_api_lookup_list_value(ctx, package, section, "ssid", true);
		if (value) {

			bzero(g_SSID, sizeof(g_SSID));
			strncpy(g_SSID, value, sizeof(g_SSID));
		}
		else {
			LOG_ERR("Station[%d] ssid not found!", g_RepeaterIndex);
			iRet = AAP_FAILED;
		}
	}

	value = uci_api_lookup_ptr(ctx, package, section, "encryption", true);
	if(value){

		bzero(g_Encrypt, sizeof(g_Encrypt));
		strncpy(g_Encrypt, value, sizeof(g_Encrypt));
	}
	else {
		LOG_ERR("Station[%d] encryption not found!", g_RepeaterIndex);
		iRet = AAP_FAILED;
	}

	if(strncmp(g_Encrypt, "none", strlen("none")))
	{
		value = uci_api_lookup_ptr(ctx, package, section, "key", true);
		if(value){
			bzero(g_KEY, sizeof(g_KEY));
			strncpy(g_KEY, value, sizeof(g_KEY));
		}
		else {
			LOG_ERR("Station[%d] key not found!", g_RepeaterIndex);
			iRet = AAP_FAILED;
		}
	}
#ifdef _SUPPORT_WWAN_IP_TYPE_
	value = uci_api_lookup_ptr(ctx, package, section, "ip_proto", true);
	if(value){
		/* '0' means STATIC mode;
			'1' means DHCP mode.  */
		if(!atoi(value)) {
						
			/* IP address */
			value = uci_api_lookup_ptr(ctx, package, section, "ipaddr", true);
			if(value){
			
				bzero(g_WwanIP, sizeof(g_WwanIP));
				strncpy(g_WwanIP, value, sizeof(g_WwanIP));
			}
			else
				iRet2 = UCI_ERR_NOTFOUND;

			/* Netmask */
			value = uci_api_lookup_ptr(ctx, package, section, "netmask", true);
			if(value){
				bzero(g_WwanNetMask, sizeof(g_WwanNetMask));
				strncpy(g_WwanNetMask, value, sizeof(g_WwanNetMask));
			}
			else
			  iRet2 = UCI_ERR_NOTFOUND;

			/* Gateway */
			value = uci_api_lookup_ptr(ctx, package, section, "gateway", true);
			if(value){
				bzero(g_WwanGateway, sizeof(g_WwanGateway));
				strncpy(g_WwanGateway, value, sizeof(g_WwanGateway));
			}
			else
				iRet2 = UCI_ERR_NOTFOUND;

			/* DNS */
			value = uci_api_lookup_ptr(ctx, package, section, "dns", true);
			if(value){

				bzero(g_WwanDNS, sizeof(g_WwanDNS));
				strncpy(g_WwanDNS, value, sizeof(g_WwanDNS));
			}
			else
				iRet2 = UCI_ERR_NOTFOUND; 

			if(UCI_OK==iRet2){
				
				g_IPProtocol=NETWORK_MODE_IP_STATIC;
				LOG_DEBUG("'WWAN' is set to 'STATIC' mode:");
				LOG_DEBUG("IP\t\t%s", g_WwanIP);
				LOG_DEBUG("MASK\t\t%s", g_WwanNetMask);
				LOG_DEBUG("GW\t\t%s", g_WwanGateway);
				LOG_DEBUG("DNS\t\t%s", g_WwanDNS);
			}
			else {/* Get STATIC IP configure error. */
				g_IPProtocol = NETWORK_MODE_IP_DHCP;
				LOG_NOTICE("Miss one of then:'IP' 'netmask' 'gateway' or 'dns', change to use 'DHCP' mode");
			}
		}
		else {/* 'ip_proto' is set to 0(STATIC) */
			g_IPProtocol=NETWORK_MODE_IP_DHCP;
			LOG_DEBUG("'WWAN' is set to 'DHCP' mode");
		}
	}
	else {/* 'ip_proto' can not read */
		g_IPProtocol=NETWORK_MODE_IP_DHCP;
		LOG_NOTICE("'Can not get IP protocol in STATION[%d]:%s, we will set to 'DHCP' mode", g_RepeaterIndex, g_SSID);
	}
#endif
	/**** Get error, change repeater failed. ****/
	if(iRet) {
		LOG_NOTICE("Can not get a full station.");
		iRet = AAP_FAILED;
		goto err;
	}
	
	LOG_DEBUG("Succeed to get STATION[%d]:%s", g_RepeaterIndex, g_SSID);
	
	/*****'wireless' part *****/
	package = UCI_CONFIG_FILE_WIFI;
	bzero(section, sizeof(section));
	sprintf(section, "@wifi-iface[%d]", g_RepeaterCfgIdx);
	
	/* ssid */
	bzero(&ptr, sizeof(ptr));
	ptr.package = package;
	ptr.section = section;
	ptr.option = "ssid";
	ptr.value = g_SSID;
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx, &ptr, AAP_UCI_SET);

	/* encryption */
	ptr.option = "encryption";
	ptr.value = g_Encrypt;
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx, &ptr, AAP_UCI_SET);

	/* key */
	if(strncmp(g_Encrypt, "none", strlen("none"))) {
		ptr.option = "key";
		ptr.value = g_KEY;
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx, &ptr, AAP_UCI_SET);
	}
	else {
		value = uci_api_lookup_ptr(ctx, package, section, "key", true);
		if(value){
			ptr.option = "key";
			ptr.value = NULL;
			ptr.flags = UCI_LOOKUP_EXTENDED;
			uci_api(ctx, &ptr, AAP_UCI_DEL);
		}
	}
	/* Delete bssid if found, because bssid not need. */
	value = uci_api_lookup_ptr(ctx, package, section, "bssid", true);
	if(value){
		ptr.option = "bssid";
		ptr.value = NULL;
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx, &ptr, AAP_UCI_DEL);
	}
	uci_api(ctx, &ptr, AAP_UCI_COMMIT);

#ifdef _SUPPORT_WWAN_IP_TYPE_
	/*****'network' part *****/
	package = UCI_CONFIG_FILE_NET;
	/* Find out previous repeater IP protocol */
	value = uci_api_lookup_ptr(ctx, package, "wwan", "proto", true);
	if(value){
		if(!strncmp(value , "static", strlen("static")))
			g_PreviousIPProtocol = NETWORK_MODE_IP_STATIC;
		else if(!strncmp(value , "dhcp", strlen("dhcp")))
			g_PreviousIPProtocol = NETWORK_MODE_IP_DHCP;
		else
			g_PreviousIPProtocol = NETWORK_MODE_UNKNOW;
	}
	else
		g_PreviousIPProtocol = NETWORK_MODE_UNKNOW;

	LOG_DEBUG("Previous 'wwan' IP protocol is %s", ipproto[g_PreviousIPProtocol]);

	/*** Change 'wwan' to 'static' ip mode ***/
	if(g_IPProtocol==NETWORK_MODE_IP_STATIC){
		
		/* set wwan to static protocol */
		bzero(&ptr, sizeof(ptr));
		ptr.package = package;
		ptr.section = "wwan";
		ptr.option = "proto";
		ptr.value = "static";
		uci_api(ctx, &ptr, AAP_UCI_SET);

		/* set wwan static ip address */
		ptr.option = "ipaddr";
		ptr.value = g_WwanIP;
		uci_api(ctx, &ptr, AAP_UCI_SET);

		/* set wwan static ip netmask */
		ptr.option = "netmask";
		ptr.value = g_WwanNetMask;
		uci_api(ctx, &ptr, AAP_UCI_SET);

		/* set wwan static ip gateway */
		ptr.option = "gateway";
		ptr.value = g_WwanGateway;
		uci_api(ctx, &ptr, AAP_UCI_SET);

		/* set wwan static dns */
		ptr.option = "dns";
		ptr.value = g_WwanDNS;
		uci_api(ctx, &ptr, AAP_UCI_SET);

		uci_api(ctx, &ptr, AAP_UCI_COMMIT);
	}
	else if((g_IPProtocol==NETWORK_MODE_IP_DHCP)&&
		(g_PreviousIPProtocol != g_IPProtocol))
	{
		/* Delete wwan static ip */
		bzero(&ptr, sizeof(ptr));
		ptr.package = package;
		ptr.section = "wwan";
		ptr.option = NULL;
		ptr.value = NULL;
		uci_api(ctx, &ptr, AAP_UCI_DEL);
		uci_api(ctx, &ptr, AAP_UCI_COMMIT);

		/* Add wwan section */
		bzero(&ptr, sizeof(ptr));
		ptr.package = package;
		ptr.section = "wwan";
		ptr.option = NULL;
		ptr.value = "interface";
		uci_api(ctx, &ptr, AAP_UCI_SET);
		
		/* set wwan to DHCP protocol */
		ptr.option = "proto";
		ptr.value = "dhcp";
		uci_api(ctx, &ptr, AAP_UCI_SET);

		/* set wwan DHCP hostname */
		ptr.option = "hostname";
		ptr.value = g_DhcpHostName;
		uci_api(ctx, &ptr, AAP_UCI_SET);

		uci_api(ctx, &ptr, AAP_UCI_COMMIT);
	}
		
	/* Take effect */
	if(g_PreviousIPProtocol != g_IPProtocol ||
		 g_IPProtocol != NETWORK_MODE_IP_DHCP) 
	{
		LOG_DEBUG("Restart Network Now...");
#ifndef _RUN_IN_PC_
		system("/etc/init.d/network restart");
#endif		  
	}
	else {
#endif/* End of _SUPPORT_WWAN_IP_TYPE_ */
	 LOG_DEBUG("Restart WIFI");
#ifndef _RUN_IN_PC_
	 system("wifi");
#endif
	}
	iRet = AAP_SUCESS;
	
err:
	uci_free_context(ctx);

	return iRet;
}

/* Diagnosis */
static void aapDiagnose(const char *host, int times)
{
	char cmd[MAX_LINE_LEN]={0};

	bzero(cmd, sizeof(cmd));
	if(g_IfSpecify)
		sprintf(cmd, "ping -I %s -s%d -c%d %s > %s", g_IfName, g_DiagnosisBlockSize, times, host, AAP_FILE_DIAG_PATH);
	else
		sprintf(cmd, "ping -s%d -c%d %s > %s", g_DiagnosisBlockSize, times, host, AAP_FILE_DIAG_PATH);
	LOG_DEBUG("cmd=%s\n", cmd);
	system(cmd);
}

/* Check PING result in temporary file */
static int aapCheckDiagnoseResult()
{
	FILE *fp;
	unsigned int  transmitted, received, loss;
	float	min, avgTime, max;
	int ret;
	char rdBuf[MAX_LINE_LEN]={0};

	ret = AAP_FAILED;
	
	fp = fopen(AAP_FILE_DIAG_PATH, "r");
	if (fp)
	{
		while(!feof(fp))
		{
			/* Analysis !!! */
			bzero(rdBuf, sizeof(rdBuf));
			fgets((char *)rdBuf, sizeof(rdBuf), fp);

			if(strstr(rdBuf, "time=") != NULL) {
				/* PING result OK */
				ret = AAP_SUCESS;
			}

			/* Get ping average timeout */
			if(strstr(rdBuf, "packet loss") !=NULL) {
				
				char buf[MAX_LINE_LEN]={0};
				int i=0;
				
				while ( rdBuf[i] != '\0' )
				{
					if (isdigit(rdBuf[i]))
						buf[i] = rdBuf[i];
					else buf[i] = ' ';
					++i;
				}
				buf[i] = '\0';
				
				sscanf(buf, "%u %u %u", &transmitted, &received, &loss);
				LOG_DEBUG("%d Pkg transmitted, %d pkg received, %d%% loss", transmitted, received, loss);

				if(loss>g_PkgLossThreshold) {
					
				  ret = AAP_PING_PKG_LOSS_ERR;
				  fclose(fp);
				  LOG_ERR("Package loss(%d)%% larger than threshold(%d)%%", loss, g_PkgLossThreshold);
				  return ret;
				}
			}
			/* Get average time */
			if(strstr(rdBuf, "min/avg") !=NULL) {

				char buf[MAX_LINE_LEN]={0};
				int i=0;
				
				while ( rdBuf[i] != '\0' )
				{
					if (isdigit(rdBuf[i]) || (rdBuf[i] == '.'))
						buf[i] = rdBuf[i];
					else buf[i] = ' ';
					++i;
				}
				buf[i] = '\0';
				
				sscanf(buf, "%f %f %f", &min, &avgTime, &max);
				LOG_DEBUG("min:%f, average:%f, max:%f", min, avgTime, max);

				if(avgTime > g_TimeoutThreshold) {
					
				  ret = AAP_PING_TIMEOUT_ERR;
				  fclose(fp);
				  LOG_ERR("Package average timeout(%f)ms larger than threshold(%f)ms", avgTime, (float)g_TimeoutThreshold);
				  return ret;
				}
			}

		}
		fclose(fp);
		return ret;
	}
	return ret;
}

/* Setup DHCP init config */
static int aapDhcpInit()
{
	struct uci_context *ctx_dhcp;
	struct uci_ptr ptr;
		
	ctx_dhcp = uci_alloc_context();
	if(!ctx_dhcp) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}

	/* Force DHCP on LAN device */
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_DHCP;
	ptr.section = "lan";
	ptr.option = "force";
	ptr.value = "1";
	uci_api(ctx_dhcp, &ptr, AAP_UCI_SET);

	/* Add wwan section in DHCP config */
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_DHCP;
	ptr.section = "wwan";
	ptr.option = NULL;
	ptr.value = "dhcp";
	uci_api(ctx_dhcp, &ptr, AAP_UCI_SET);

	/* wwan section configure in DHCP config */
	ptr.option = "interface";
	ptr.value = "wwan";
	uci_api(ctx_dhcp, &ptr, AAP_UCI_SET);

	ptr.option = "start";
	ptr.value = "100";
	uci_api(ctx_dhcp, &ptr, AAP_UCI_SET);

	ptr.option = "leasetime";
	ptr.value = "12h";
	uci_api(ctx_dhcp, &ptr, AAP_UCI_SET);

	ptr.option = "limit";
	ptr.value = "150";
	uci_api(ctx_dhcp, &ptr, AAP_UCI_SET);

	uci_api(ctx_dhcp, &ptr, AAP_UCI_COMMIT);
	
	/* clean up */
	uci_free_context(ctx_dhcp);
	
	return AAP_SUCESS;
}

/* Setup network init config */
static int aapNetworkInit()
{
	struct uci_context *ctx_net;
	struct uci_ptr ptr;
	
	ctx_net = uci_alloc_context();
	if(!ctx_net) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}

	/* LAN IP address */
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_NET;
	ptr.section = "lan";
	ptr.option = "ipaddr";
	ptr.value = g_LanIPAddr;
	uci_api(ctx_net, &ptr, AAP_UCI_SET);
	
	/* Add wwan section in network config */
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_NET;
	ptr.section = "wwan";
	ptr.option = NULL;
	ptr.value = "interface";
	uci_api(ctx_net, &ptr, AAP_UCI_SET);

	/* set wwan to DHCP protocol */
	ptr.option = "proto";
	ptr.value = "dhcp";
	uci_api(ctx_net, &ptr, AAP_UCI_SET);
	
	/* Commit */
	uci_api(ctx_net, &ptr, AAP_UCI_COMMIT);
	
	/* clean up */
	uci_free_context(ctx_net);

	return AAP_SUCESS;
}

/* Setup firewall init config */
static int aapFireWallInit()
{
	struct uci_context *ctx_fw;
	struct uci_ptr ptr;
	
	const char *package, *option, *value;
	unsigned char ucIdx;
	char section[MAX_LINE_LEN/8];
	
	package = UCI_CONFIG_FILE_FRW;
	
	ctx_fw = uci_alloc_context();
	if(!ctx_fw) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}
	
	for(ucIdx=0;ucIdx<MAX_WIFI_CFG;ucIdx++) {

	  bzero(section, sizeof(section));
	  
	  sprintf(section, "@zone[%d]", ucIdx);

	  option = "name";
	  if(NULL != (value = uci_api_lookup_ptr(ctx_fw, package, section, option, true))) { 
				  
		  if(!strncmp(value, "wan", strlen("wan")))
		  {
			  bzero(&section, sizeof(section));
			  sprintf(section, "@zone[%d]", ucIdx);

			  /* Delete wwan first */
			  bzero(&ptr, sizeof(ptr));
			  ptr.package = package;
			  ptr.section = section;
			  ptr.option = "network";
			  ptr.value = "wwan";
			  ptr.flags = UCI_LOOKUP_EXTENDED;
			  uci_api(ctx_fw, &ptr, AAP_UCI_LIST_DEL);
			  
			  /* Add again */
			  bzero(&ptr, sizeof(ptr));
			  ptr.package = package;
			  ptr.section = section;
			  ptr.option = "network";
			  ptr.value = "wwan";
			  ptr.flags = UCI_LOOKUP_EXTENDED;
			  uci_api(ctx_fw, &ptr, AAP_UCI_LIST_ADD);
			  
			  /* Commit */
			  uci_api(ctx_fw, &ptr, AAP_UCI_COMMIT);

			  /* clean up */
			  uci_free_context(ctx_fw);
			  
			  return AAP_SUCESS;
		  }
	  }
	}
	
	LOG_NOTICE("FIREWALL lookup section type 'name' error");
	
	/* clean up */
		
	uci_free_context(ctx_fw);
	
	return AAP_FAILED;
}

/* Setup wifi init config */
static int aapWifiInit()
{
	int iRet;
	unsigned char ucRepeaterCfgNeedReplace;

	char section[MAX_LINE_LEN/8];
	const char *package;
	
	struct uci_context *ctx_wifi;
	struct uci_section *s=NULL;
	
	struct uci_ptr ptr;

	ctx_wifi = uci_alloc_context();
	if(!ctx_wifi) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}

	package = UCI_CONFIG_FILE_WIFI;
	iRet = AAP_SUCESS;
	ucRepeaterCfgNeedReplace=0;
	
	if (UCI_OK != uci_load(ctx_wifi, package, &ptr.p))
	{
		LOG_NOTICE("%s load failed\n", UCI_CONFIG_FILE_WIFI);
		uci_free_context(ctx_wifi);  
		ctx_wifi = NULL;
		return AAP_FAILED;
	}

	/* Add! */
	if(g_APCfgIdx <0){
	  
	  uci_add_section (ctx_wifi, ptr.p, "wifi-iface", &s);
	  
	  g_APCfgIdx=g_WIFISectionCount++;
	}

	if(g_RepeaterCfgIdx <0){
	  
	  uci_add_section (ctx_wifi, ptr.p, "wifi-iface", &s);
	  
	  g_RepeaterCfgIdx=g_WIFISectionCount++;

	  ucRepeaterCfgNeedReplace=1;
	}
	
	LOG_DEBUG("AP config final in wifi-iface list %d", g_APCfgIdx);
	LOG_DEBUG("STATION config final in wifi-iface list %d", g_RepeaterCfgIdx);

	
	/****** radioX general config ******/
	/* channel */
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_WIFI;
	ptr.section = g_RepeaterDevice;
	ptr.option = "channel";
	ptr.value = "auto";
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);

	/* disable */
	ptr.option = "disabled";
	ptr.value = "0";
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);

	/* country */
	ptr.option = "country";
	ptr.value = "CN";
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
	
/* BUG: Delete, when some device config 20 txpower is not the biggest power */	  
#if 0
	/* txpower */
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_WIFI;
	ptr.section = g_ap_dev;
	ptr.option = "txpower";
	ptr.value = "20";
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
#endif

	/********** AP config ************/
	bzero(section, sizeof(section));
	sprintf(section, "@wifi-iface[%d]", g_APCfgIdx);
	
	/* mode */
	bzero(&ptr, sizeof(ptr));
	ptr.package = package;
	ptr.section = section;
	ptr.option = "mode";
	ptr.value = "ap";
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
	
	/* device */
	ptr.option = "device";
	ptr.value = g_APDevice;
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
	
	/* network */
	ptr.option = "network";
	ptr.value = "lan";
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
	
	/* ssid */
	ptr.option = "ssid";
	ptr.value = g_SSID;
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);

	/* encryption */
	ptr.option = "encryption";
	ptr.value = g_Encrypt;
	ptr.flags = UCI_LOOKUP_EXTENDED;
	uci_api(ctx_wifi, &ptr, AAP_UCI_SET);

	/* key */
	if(strncmp(g_Encrypt, "none", strlen("none"))) {

		ptr.option = "key";
		ptr.value = g_KEY;
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
	}
	else  {

		ptr.option = "key";
		ptr.value = NULL;
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_DEL);
	}
	
	/********** Station config ************/
	if(ucRepeaterCfgNeedReplace) {
		
		bzero(section, sizeof(section));
		sprintf(section, "@wifi-iface[%d]", g_RepeaterCfgIdx);
		
		/* device */
		bzero(&ptr, sizeof(ptr));
		ptr.package = package;
		ptr.section = section;
		ptr.option = "device";
		ptr.value = g_RepeaterDevice;
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
		
		/* mode */
		ptr.option = "mode";
		ptr.value = "sta";
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
		
		/* network */
		ptr.option = "network";
		ptr.value = "wwan";
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_SET);
		
		/* ssid */
		ptr.option = "ssid";
		ptr.value = "WOSHILEIFENG";
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_SET);

		/* encryption */
		ptr.option = "encryption";
		ptr.value = "none";
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_SET);

		/* key */
		/* Initialization we need to delete it	because encryption is 'none' */
		if(NULL != uci_api_lookup_ptr(ctx_wifi, package, section, "key", true)) { 
		
			ptr.option = "key";
			ptr.value = NULL;
			ptr.flags = UCI_LOOKUP_EXTENDED;
			uci_api(ctx_wifi, &ptr, AAP_UCI_DEL);
		}
		
#ifdef CONFIG_BSSID
		ptr.option = "bssid";
		ptr.value = "00:11:22:33:44:55";
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx_wifi, &ptr, AAP_UCI_DEL);
#endif
	}

	/* Commit */
	uci_api(ctx_wifi, &ptr, AAP_UCI_COMMIT);

	/* clean up */
	uci_unload(ctx_wifi, ptr.p);
	uci_free_context(ctx_wifi);
	return iRet;
}

/* We will perform once either setup or configure restore. */
static int aapFirstRunInit()
{	
	int iRet;		 
	
	LOG_DEBUG("DHCP init...");
	iRet=aapDhcpInit();
	if(!iRet)
		LOG_DEBUG("...finish.");
	else
		LOG_NOTICE("...in trouble.");
	
	LOG_DEBUG("Firewall init...");
	iRet=aapFireWallInit();
	if(!iRet)
		LOG_DEBUG("...finish");
	else
		LOG_NOTICE("...in trouble.");
	
	LOG_DEBUG("Network init...");
	iRet=aapNetworkInit();
	if(!iRet)
		LOG_DEBUG("...finish");
	else
		LOG_NOTICE("...in trouble.");
	
	LOG_DEBUG("Wifi init...");
	iRet=aapWifiInit();
	if(!iRet) {
		LOG_DEBUG("...finish");
	}
	else
		LOG_NOTICE("...in trouble.");
	
	return iRet;
}

/* General parameter init */
static int aapGlobalParameterInit()
{	 
	struct uci_context *ctx;
	
	unsigned int uIdx;
	int iRet=AAP_FAILED;
	const char *package, *section, *option, *value;
	char section2[MAX_LINE_LEN/8];
	
	package = UCI_CONFIG_FILE_AAP;
	section = "general";
	
	ctx = uci_alloc_context();
	if(!ctx) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}
	
	/* Debug Level */
	option = "logLevel";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		
		printf("'logLevel' read error, use default(%d)\n", LOG_LEVEL_ERR);
		g_LogLevel=LOG_LEVEL_ERR;
	}
	else {
		g_LogLevel=atoi(value);
		if(g_LogLevel > LOG_LEVEL_FILE ||
			g_LogLevel < LOG_LEVEL_ERR)
		{
			LOG_NOTICE("'logLevel' illegal(%d), use default(L_ERR).\n", g_LogLevel );
			g_LogLevel = LOG_LEVEL_ERR;
		}
		LOG_DEBUG("'logLevel': %d.", g_LogLevel);
	}
	
	/* Program Staff */
	option = "enabled";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_ERR("'enabled' read error, program exit...");
		iRet = AAP_FAILED;
		goto err;
	}
	else {
		if(!atoi(value)) {
			LOG_ERR("'enabled' have been set '0'(disable), program exit...");
			iRet = AAP_FAILED;
			goto err;
		}
		LOG_DEBUG("'enabled': '1'(enable)");
	}
	
	/* whether use interface to diagnosis */
	option = "interfaceSpecify";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'interfaceSpecify' read error, disabled 'interfaceSpecify'.");
	}
	else {
		g_IfSpecify = atoi(value);		  
		LOG_DEBUG("'interfaceSpecify':%d", g_IfSpecify);
		
		if(g_IfSpecify) {
			/* Interface which diagnosis use */
			value = uci_api_lookup_ptr(ctx, package, section, "interface", false);
			if(!value) {
				LOG_NOTICE("'interface' read error, disabled 'interfaceSpecify'.");
				g_IfSpecify=0;
			}
			else {
				strncpy(g_IfName, value, sizeof(g_IfName));
				LOG_DEBUG("'interface':%s", g_IfName);
			}
		}
	}

	/* AP WIFI Device */
	option = "apRadio";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_ERR("'apRadio' read error, program exit...");
		iRet = AAP_FAILED;
		goto err;
	}
	else {
		strncpy(g_APDevice, value, sizeof(g_APDevice));
		LOG_DEBUG("'apRadio':%s", g_APDevice);
	}

	/* Station WIFI Device */
	option = "repeaterRadio";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_ERR("'repeaterRadio' read error, program exit...");
		iRet = AAP_FAILED;
		goto err;
	}
	else {
		strncpy(g_RepeaterDevice, value, sizeof(g_RepeaterDevice));
		LOG_DEBUG("'repeaterRadio':%s", g_RepeaterDevice);
	}

	/* DHCP Hostname */
	option = "hostName";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'hostName' read error, use default:%s", DEFAULT_DHCP_HOSTNAME);
		strncpy(g_DhcpHostName, DEFAULT_DHCP_HOSTNAME, sizeof(g_DhcpHostName));
	}
	else {
		strncpy(g_DhcpHostName, value, sizeof(g_DhcpHostName));
		LOG_DEBUG("DHCP 'hostName':%s", g_DhcpHostName);
	}
	
	/* Host */
	option = "Host1";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'Host1' read error, use default:%s", DEFAULT_HOST);
		strncpy(g_DiagnosisHost1, DEFAULT_HOST, sizeof(g_DiagnosisHost1));
	}
	else {
		strncpy(g_DiagnosisHost1, value, sizeof(g_DiagnosisHost1));
		LOG_DEBUG("'Host1':%s", g_DiagnosisHost1);
	}

	/* HOST2 */
	option = "Host2";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'Host2' read error, use default:%s", DEFAULT_HOST2);
		strncpy(g_DiagnosisHost2, DEFAULT_HOST2, sizeof(g_DiagnosisHost2));
	}
	else {
		strncpy(g_DiagnosisHost2, value, sizeof(g_DiagnosisHost2));
		LOG_DEBUG("'Host2':%s", g_DiagnosisHost2);
	}

#ifdef MAX_TRY_RESTORE
	/* MAX try restore */
	option = "maxFailCycle";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'maxFailCycle' read error, use default(0).");
		g_MaxFailCycle = 0;
	}
	else {
		g_MaxFailCycle=atoi(value);
		LOG_DEBUG("'maxFailCycle':%d", g_MaxFailCycle);
	}
#endif

#ifdef _PRIORITY_RELAY_
	/* Priority step */
	option = "priorityStep";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'priorityStep' read error, use default(0).");
		g_WifiPriorityStep = 0;
	}
	else {
		g_WifiPriorityStep=atoi(value);
		LOG_DEBUG("'priorityStep':%d", g_WifiPriorityStep);
	}
#endif

	/* Start Up Waitting Time */
	option="start";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'start' read error, use default(%d)", SEC_STARTUP_WAIT);
		g_StartUpWaitTime = SEC_STARTUP_WAIT;
	}
	else {
		g_StartUpWaitTime=atoi(value);
		LOG_DEBUG("'start':%d", g_StartUpWaitTime);
	}

	/* Good Check Waitting Time */
	option="good";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'good' read error, use default(%d)", SEC_GOOD_NEXT_WAIT);
		g_GoodAfterNextCheck = SEC_GOOD_NEXT_WAIT;
	}
	else {
		g_GoodAfterNextCheck=atoi(value);
		LOG_DEBUG("'good':%d", g_GoodAfterNextCheck);
	}

	/* Fail Check Waitting Time */
	option="fail";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'fail' read error, use default(%d)", SEC_FAIL_WAIT);
		g_FailAfterNextCheck = SEC_FAIL_WAIT;
	}
	else {
		g_FailAfterNextCheck=atoi(value);
		LOG_DEBUG("'fail':%d", g_FailAfterNextCheck);
	}
#ifndef _PRIORITY_RELAY_
	/* Check Again WaItting Time */
	option="again";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'again' read error, use default(%d).", SEC_AGAIN_WAIT);
		g_FailAgainNextCheck = SEC_AGAIN_WAIT;
	}
	else {
		g_FailAgainNextCheck=atoi(value);
		LOG_DEBUG("'again':%d", g_FailAgainNextCheck);
	}
#endif	  
	
	/* Threshold Time */
	option = "timeoutThreshold";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'timeoutThreshold' read error, use default(%d).", THRESHOLD_PING_TIMEOUT);
		g_TimeoutThreshold = THRESHOLD_PING_TIMEOUT;
	}
	else {
		g_TimeoutThreshold=atoi(value);
		LOG_DEBUG("'timeoutThreshold':%d", g_TimeoutThreshold);
	}

	/* Threshold percent loss pkg */
	option = "pkgLossThreshold";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'pkgLossThreshold' read error, use default(%d).", THRESHOLD_PING_PKG_LOSS_PERCENT);
		g_PkgLossThreshold = THRESHOLD_PING_PKG_LOSS_PERCENT;
	}
	else {
		g_PkgLossThreshold=atoi(value);
		LOG_DEBUG("'pkgLossThreshold':%d", g_PkgLossThreshold);
	}

	/* PING COUNT */
	option = "pkgSendCount";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'pkgSendCount' read error, use default(%d).", DEFAULT_PING_COUNT);
		g_PkgSendCount = DEFAULT_PING_COUNT;
	}
	else {
		g_PkgSendCount=atoi(value);
		LOG_DEBUG("'pkgSendCount':%d", g_PkgSendCount);
	}

	/* Next flag */
	option = "next";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'next' read error, skip...");
	}
	else {
		g_NextFlag=atoi(value);
		LOG_DEBUG("'next':%d", g_NextFlag);
	}
	
	/*** Other section part ***/
	section = "once";
	
	/* run flag */
	option ="init";
	value = uci_api_lookup_ptr(ctx, package, section, option, false);
	if(!value) {
		LOG_NOTICE("'init' read error, skip initialization...");
		g_Initialize=0;
	}
	else {
		g_Initialize = atoi(value);
		if(g_Initialize) {
			/* Sub Network IP Address */
			option = "lanIP";
			value = uci_api_lookup_ptr(ctx, package, section, option, false);
			if(!value) {
				LOG_NOTICE("'lanIP' read error, use default:%s", DEFAULT_LAN_IP);
				strncpy(g_LanIPAddr, DEFAULT_LAN_IP, sizeof(g_LanIPAddr));
			}
			else {
				strncpy(g_LanIPAddr, value, sizeof(g_LanIPAddr));
				LOG_DEBUG("'LanIP':%s", g_LanIPAddr);
			}

			/* AP SSID */
			option = "ssid";
			value = uci_api_lookup_ptr(ctx, package, section, option, false);
			if(!value) {
				LOG_NOTICE("'ssid' read error, use default:%s", DEFAULT_AP_SSID);
				strncpy(g_SSID, DEFAULT_AP_SSID, sizeof(g_SSID));
			}
			else {
				strncpy(g_SSID, value, sizeof(g_SSID));
				LOG_DEBUG("'ssid':%s", g_SSID);
			}

			/* AP Encryption */
			option = "encryption";
			value = uci_api_lookup_ptr(ctx, package, section, option, false);
			if(!value) {
				LOG_NOTICE("'encryption' read error, use default:%s", DEFAULT_AP_ENCRYPT);
				strncpy(g_Encrypt, DEFAULT_AP_ENCRYPT, sizeof(g_Encrypt));
			}
			else {
				strncpy(g_Encrypt, value, sizeof(g_Encrypt));
				LOG_DEBUG("'encryption':%s", g_Encrypt);
			}

			/* AP KEY */
			option = "key";
			value = uci_api_lookup_ptr(ctx, package, section, option, false);
			if(!value) {
				if(strncmp(g_Encrypt, "none", strlen("none")))
				{
					LOG_NOTICE("'key' read error, use default:%s", DEFAULT_AP_KEY);
					strncpy(g_KEY, DEFAULT_AP_KEY, sizeof(g_KEY));
				}
			}
			else {
				strncpy(g_KEY, value, sizeof(g_KEY));
				/* Check psk */
				if(strlen(g_KEY)<MIN_WPA_WPA2_KEY_LEN)
				{
					LOG_NOTICE("'KEY' illegal, use default:%s", DEFAULT_AP_KEY);

					bzero(g_KEY, sizeof(g_KEY));
					strncpy(g_KEY, DEFAULT_AP_KEY, sizeof(g_KEY));
				}
				LOG_DEBUG("'key':%s", g_KEY);
			}
			LOG_DEBUG("'init': '1'(enable), initializing....");
		}
		else {
			LOG_NOTICE("'init' have been set '0'(disable), skip initialization...");
		}
	}
	
	/* Find out how many stations */
	for(uIdx=0; uIdx<MAX_STATIONS_CNT; uIdx++){

		bzero(section2, sizeof(section2));
		sprintf(section2, "@relay[%d]", uIdx);

		value = uci_api_lookup_ptr(ctx, package, section2, NULL, true);
		if(!value){
			g_RepeaterCount = uIdx;
			break;
		}
#ifdef _PRIORITY_RELAY_
		else
		{
			value = uci_api_lookup_ptr(ctx, package, section2, "priority", true);
			if(!value) {
				LOG_NOTICE("Station %d 'priority' read error, use default(%d).",uIdx, uIdx*10);
				g_WIFIPrior[uIdx]= uIdx*10;
				g_WIFIPriInit[uIdx] = g_WIFIPrior[uIdx];
			}
			else {
				g_WIFIPrior[uIdx]=atoi(value);
				g_WIFIPriInit[uIdx] = g_WIFIPrior[uIdx];
				LOG_DEBUG("Station %d 'priority': (%d).", uIdx, g_WIFIPrior[uIdx]);
			}
		}
#endif
	}
	LOG_DEBUG("Total stations:%d\n", g_RepeaterCount);
	iRet = AAP_SUCESS;

err:
	/* clean up */
	uci_free_context(ctx);
	return iRet;
}

static	int aapInit()
{
	struct uci_ptr ptr;
	struct uci_context *ctx=NULL;
	char section[MAX_LINE_LEN/8];
	const char *option, *valueSta, *valueAP;
	int iRet;
	
	ctx = uci_alloc_context();
	if(!ctx) {
		LOG_ERR("Out of memory!");
		return AAP_OUT_OF_MEMORY;
	}
	
	iRet =aapWifiIfaceInit();
	if(iRet<0) {
		LOG_ERR("aapInit failed!(%d).", iRet);
		goto err;
	}
	
	/* Init once at first time you run */
	if(g_Initialize) {
		iRet = aapFirstRunInit();
		if(iRet) {
			LOG_ERR("First run initialization failed(%d).", iRet);
			goto err;
		}
	}
	else {
		//if(g_idx_ap <0 || g_idx_sta <0)	/* Fixed BUG, when we only have station config */
		if(g_RepeaterCfgIdx<0) {
			LOG_ERR("'wireless' lack of repeater configure!\n");
			iRet = AAP_FAILED;
			goto err;
		}
	}
#ifndef _RUN_IN_PC_
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_AAP;
	ptr.section = "once";
	ptr.option = "init";
	ptr.value = "0";
	uci_api(ctx, &ptr, AAP_UCI_SET);
#endif
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_AAP;
	ptr.section = "general";
	ptr.option = "next";
	ptr.value = "0";
	uci_api(ctx, &ptr, AAP_UCI_SET);
	uci_api(ctx, &ptr, AAP_UCI_COMMIT);

	/* set wwan DHCP hostname */
	bzero(&ptr, sizeof(ptr));
	ptr.package = UCI_CONFIG_FILE_NET;
	ptr.section = "wwan";
	ptr.option = "hostname";
	ptr.value = g_DhcpHostName;
	uci_api(ctx, &ptr, AAP_UCI_SET);
	uci_api(ctx, &ptr, AAP_UCI_COMMIT);

#ifdef MAX_TRY_RESTORE
	/* wifi-iface disabled */
	iRet = aapGetRepeaterDisabled();
	if(AAP_STATION_DISABLE==iRet)
	{
		bzero(section, sizeof(section));
		sprintf(section, "@wifi-iface[%d]", g_RepeaterCfgIdx);

		bzero(&ptr, sizeof(ptr));
		ptr.package = UCI_CONFIG_FILE_WIFI;
		ptr.section = section;
		ptr.option = "disabled";
		ptr.value = "0";
		ptr.flags = UCI_LOOKUP_EXTENDED;
		uci_api(ctx, &ptr, AAP_UCI_SET);
		uci_api(ctx, &ptr, AAP_UCI_COMMIT);
	}
#endif
	/* wifi-device disabled */
	option = "disabled";
	valueSta = uci_api_lookup_ptr(ctx, UCI_CONFIG_FILE_WIFI, g_RepeaterDevice, option, false);
	valueAP= uci_api_lookup_ptr(ctx, UCI_CONFIG_FILE_WIFI, g_APDevice, option, false);
	if(valueSta && atoi(valueSta) && 
		valueAP && atoi(valueAP)) 
	{
		bzero(&ptr, sizeof(ptr));
		ptr.package = UCI_CONFIG_FILE_WIFI;
		ptr.section = g_RepeaterDevice;
		ptr.option = "disabled";
		ptr.value = "0";
		uci_api(ctx, &ptr, AAP_UCI_SET);

		ptr.section = g_APDevice;
		ptr.option = "disabled";
		ptr.value = "0";
		uci_api(ctx, &ptr, AAP_UCI_SET);
		uci_api(ctx, &ptr, AAP_UCI_COMMIT);

		iRet = AAP_STATION_DISABLE;
	}

	if(iRet == AAP_STATION_DISABLE) {
		if(!g_Initialize && !g_NextFlag){
			LOG_DEBUG("Restart WIFI");
#ifndef _RUN_IN_PC_
			system("wifi");
#endif
			sleep(g_FailAfterNextCheck);
		}
	}

	iRet = AAP_SUCESS;

err:
	/* clean up */
	uci_free_context(ctx);
	return iRet;
}


void main_loop()
{	 
	/* AP previously status flag */
	/* 0: bad, 1:good */
	unsigned char ucPreviousStatus=0;
#ifdef MAX_TRY_RESTORE
	unsigned char ucFailCycle=0;
	unsigned char ucCount=0;
#endif

	/* Wait for system startup connection */
	/* If no need to init, we should not wait so long */
	if(!g_Initialize)
	{
		struct sysinfo s_info;
		long uptime = 0;

		if(0==sysinfo(&s_info))
		{
			uptime = s_info.uptime;
		}

		if(uptime<g_StartUpWaitTime)
		{
			sleep(g_StartUpWaitTime-uptime);
		}
	}
	else {
		/* Restart Network Service */
		LOG_DEBUG("Restart Network Service");
#ifndef _RUN_IN_PC_ 	   
		system("/etc/init.d/network restart");
#endif
		sleep(g_StartUpWaitTime);
	}
	
	/* Check if the nextSTA has set to enable */
	if (g_NextFlag!=0) {

		LOG_NOTICE("'next' has set to '%d'(enable)", g_NextFlag);

		if(g_NextFlag<=g_RepeaterCount) {

			/* Change to \"uNext\" STATION */
			LOG_DEBUG("Change to %d repeater station.", g_NextFlag);

			g_RepeaterIndex=g_NextFlag-1;
			aapChangeRepeater(1);
		}
		else {

			LOG_DEBUG("We will change to next station.");

			if(g_RepeaterCount<=g_RepeaterIndex) {
				g_RepeaterIndex=0;
			}

			aapChangeRepeater(1);
			g_RepeaterIndex++;
		}
		ucPreviousStatus = 0;
		sleep(g_FailAfterNextCheck);
	}

	/* main_loop here */
	while(1)
	{
		int ret;

		ret = aapGetRepeaterDisabled();
		if(ret==AAP_STATION_DISABLE)
		{
			sleep(g_FailAfterNextCheck);
			continue;
		}

		aapDiagnose(g_DiagnosisHost1, g_PkgSendCount);
		if(aapCheckDiagnoseResult())
		{
			LOG_NOTICE("HOST(%s) check failed, now we check with HOST(%s)", g_DiagnosisHost1, g_DiagnosisHost2);

			aapDiagnose(g_DiagnosisHost2, g_PkgSendCount);
			if(aapCheckDiagnoseResult()) {
#ifndef _PRIORITY_RELAY_
				/* Maybe owner is rebooting their router, so we wait for 'g_chAgWT' and try again */
				if(ucPreviousStatus) {
					LOG_ERR("Network seem being broken, but we will try again");
					ucPreviousStatus = 0;
					sleep(g_FailAgainNextCheck);
					continue;
				}
#endif
				/* Confirm network was broken */
				LOG_ERR("Detect connect broken, try next");

				/* Change next station */
#ifdef _PRIORITY_RELAY_
				g_WIFIPrior[g_RepeaterIndex]+=g_WifiPriorityStep;

				ret = aapRestoreBestRepeaterSignal();
				if(AAP_FAILED==ret)
#endif
				{
					g_RepeaterIndex++;
				}
#ifdef _PRIORITY_RELAY_
				else if(AAP_SCAN_NO_SIGNAL_IN_TABLE==ret)
				{
#ifdef MAX_TRY_RESTORE
					ucFailCycle++;
#endif
				}
#endif
				if(g_RepeaterCount<=g_RepeaterIndex) {
					g_RepeaterIndex=0;
				}
#ifdef MAX_TRY_RESTORE
				ucCount++;
				if(g_RepeaterCount <= ucCount) {
					ucCount=0;
					ucFailCycle++;
				}
				if(ucFailCycle>=g_MaxFailCycle) {
					/* We can not stand with no wifi anymore */
					LOG_NOTICE("Reach maximun count,  Disable repeater!\n");

					aapStopRepeater();
					return;
				}
#endif
				/* Get full station config */
				ret =aapChangeRepeater(0);
				if(AAP_SUCESS==ret)
					/* Failed check waitting time */
					sleep(g_FailAfterNextCheck);
				continue;
			}
		}

#ifdef MAX_TRY_RESTORE
		ucFailCycle=0;
#endif
		LOG_DEBUG("Network is OK");
		ucPreviousStatus = 1;
#ifdef _PRIORITY_RELAY_
		g_WIFIPrior[g_RepeaterIndex]=g_WIFIPriInit[g_RepeaterIndex];
#endif
		/* Next wait time after a good check result */
		sleep(g_GoodAfterNextCheck);
	}
}

int main(void)
{	
	int iRet;
	
	/* Try to load configure file */
	iRet = aapChkCfgFile();
	if(iRet) {
		LOG_ERR("Load configure file failed(%d).", iRet);
		return AAP_FAILED;
	}
	LOG_DEBUG("Load configure file success.");

	/* Global Parameter Init */
	iRet = aapGlobalParameterInit();
	if(iRet) {
		LOG_ERR("Goable parameter initialization failed(%d).", iRet);
		return AAP_FAILED;
	}
	
	iRet = aapInit();
	if(iRet){
		LOG_ERR("AutoAP genernal initialize error!");
		return AAP_FAILED;
	}
	
	/* main_loop here */
	main_loop();

	return AAP_SUCESS;
}

